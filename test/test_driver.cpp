// The driver against a simulated chip, over three pins and over SPI.
// g++ -std=c++11 -Wall -Wextra -Isrc -Itest/stub -o /tmp/t test/test_driver.cpp src/CMT2219A.cpp && /tmp/t
#include <CMT2219A.h>
#include <cstdio>
#include <cstdlib>

static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("line %d failed: %s\n", __LINE__, #c); bad++; } } while (0)
enum { CSB = 1, DOUT = 2, SCL_ = 3, SDA_ = 4 };

// ---- simulated chip: samples SDA on the rising edge, drives it after the falling edge ----
static uint8_t reg[128], stateNow = 1, level[8], mode[8], shift, bits, address;
static bool present = true, reading = false, chipDrives = false, chipBit = true, clash = false;
static uint32_t now = 0;
static void (*isr)() = nullptr;

static void store(uint8_t a, uint8_t v) {
    if (a == 0x47) stateNow = v & 0x10 ? 1 : v & 0x02 ? 2 : v & 0x08 ? 4 : stateNow;
    else if (a == 0x4F) stateNow = 1;
    else if (a <= 0x3D) { CHECK(stateNow == 1 || stateNow == 2); reg[a] = v; }   // bank only in SLEEP/STANDBY
    else reg[a] = v;
}
static uint8_t load(uint8_t a) { return a == 0x47 ? stateNow << 5 : reg[a]; }
static void rising() {
    shift = shift << 1 | (level[SDA_] ? 1 : 0); bits++;
    if (bits == 8) { address = shift & 0x7F; reading = shift & 0x80; }
    if (bits == 16 && !reading) store(address, shift);
}
static void falling() {
    if (reading && bits >= 8 && bits < 16) { chipDrives = true; chipBit = load(address) >> (15 - bits) & 1; if (mode[SDA_] == OUTPUT) clash = true; }
}
void pinMode(uint8_t p, uint8_t m) { mode[p] = m; if (p == SDA_ && m == OUTPUT && chipDrives) clash = true; }
void digitalWrite(uint8_t p, uint8_t v) {
    uint8_t old = level[p]; level[p] = v;
    if (!present) return;
    if (p == CSB) { bits = 0; reading = chipDrives = false; }
    if (p == SCL_ && !level[CSB] && old != v) { if (v) rising(); else falling(); }
}
int digitalRead(uint8_t p) { return p == SDA_ ? (present && chipDrives ? chipBit : 1) : level[p]; }
uint8_t SPIClass::transfer(uint8_t v) {
    if (!present || level[CSB]) return 0xFF;
    if (!bits) { address = v & 0x7F; reading = v & 0x80; bits = 8; return 0; }
    if (reading) return load(address);
    store(address, v); return 0;
}
SPIClass SPI;
void attachInterrupt(uint8_t, void (*f)(), int) { isr = f; }
void detachInterrupt(uint8_t) { isr = nullptr; }
void delay(uint32_t ms) { now += ms * 1000; }
void delayMicroseconds(uint32_t us) { now += us; }
uint32_t micros() { return now; }
uint32_t millis() { return now / 1000; }
static void edge(uint32_t after) { now += after; level[DOUT] = !level[DOUT]; if (isr) isr(); }

static uint32_t tuned() { return cmt2219aHz(reg + 1); }

static void run(CMT2219A &r) {
    present = true; level[DOUT] = 0;
    CHECK(!r.begin(433920000) && !r.begin(868000000, 150));
    CHECK(r.begin(868325000, 100, 16) && r.connected() && r.state() == CMT2219A::RECEIVE);
    CHECK(labs((long)tuned() - 868325000L) <= 7 && reg[0x0D] == 0x18 && reg[0x13] == 16 && reg[0x00] == 0x01 && reg[0x2F] == 0x2C && reg[0x3B] == 0xCA);
    CHECK(r.setFrequency(915000000) && labs((long)tuned() - 915000000L) <= 7 && r.frequency() == 915000000 && stateNow == 4);
    CHECK(!r.setFrequency(1) && r.frequency() == 915000000 && !r.setBandwidth(3) && r.setBandwidth(500) && reg[0x0D] == 0x38);
    r.setSquelch(40); CHECK(reg[0x13] == 40 && stateNow == 4);
    reg[0x45] = 0xA5; CHECK(r.rssi() == 0xA5);
    r.rearm(); CHECK(stateNow == 4);

    CMT2219A::Pulse p;
    CHECK(!r.read(p));
    edge(9000); edge(430); edge(1000); edge(1415); edge(100000);
    CHECK(!r.idle(50));
    CHECK(r.read(p) && !p.high && p.us >= 9000);
    CHECK(r.read(p) && p.high && p.us == 430);
    CHECK(r.read(p) && !p.high && p.us == 1000);
    CHECK(r.read(p) && p.high && p.us == 1415);
    CHECK(r.read(p) && !p.high && p.us == 32767 && !r.read(p));
    now += 60; CHECK(r.idle(50) && !r.idle(70));
    now = 0xFFFFFF00u; edge(0); edge(0x200);                     // micros() wraps
    r.read(p); CHECK(r.read(p) && p.us == 0x200);
    for (int i = 0; i < CMT2219A_PULSE_BUFFER + 9; i++) edge(500);
    CHECK(r.lostPulses() == 10);
    int n = 0; bool last = false; while (r.read(p)) { CHECK(!n || p.high != last); last = p.high; n++; }
    CHECK(n == CMT2219A_PULSE_BUFFER - 1);

    uint8_t bank[CMT2219A_CONFIG_SIZE]; for (int i = 0; i < CMT2219A_CONFIG_SIZE; i++) bank[i] = i * 3;
    CHECK(r.loadConfig(bank) && reg[0x3D] == (uint8_t)(0x3D * 3) && r.frequency() == 0 && !r.setFrequency(868000000));
    r.end(); CHECK(stateNow == 1 && !isr);
    present = false; CHECK(!r.connected() && !r.begin(868325000));
}

int main() {
    CMT2219A wires(CSB, DOUT, SCL_, SDA_), spi(CSB, DOUT);
    run(wires); CHECK(!clash); run(spi);
    printf(bad ? "%d checks failed\n" : "driver: all checks passed\n", bad);
    return bad != 0;
}
