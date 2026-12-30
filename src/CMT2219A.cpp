// SPDX-License-Identifier: MIT
#include "CMT2219A.h"

#if defined(ESP8266) || defined(ESP32)
#define ISR_CODE IRAM_ATTR
#else
#define ISR_CODE
#endif

static_assert((CMT2219A_PULSE_BUFFER & (CMT2219A_PULSE_BUFFER - 1)) == 0, "CMT2219A_PULSE_BUFFER must be a power of two");

// Control registers (data sheet, chapter 5.11.2)
static const uint8_t REG_RSSI = 0x45, REG_OP_CTRL = 0x47, REG_SOFT_RESET = 0x4F;
static const uint8_t GO_STANDBY = 0x02, GO_RECEIVE = 0x08, GO_SLEEP = 0x10;
// Configuration registers this library changes
static const uint8_t REG_PLL = 0x01, REG_BANDWIDTH = 0x0D, REG_SQUELCH = 0x13;

// OOK, direct mode, peak threshold, about 2 to 3.4 ksps, AFC, sync word, CRC and
// all timers off. Frequency, bandwidth and squelch are filled in at run time. The
// analog settings are valid from 500 MHz upwards.
static const uint8_t OOK_BANK[CMT2219A_CONFIG_SIZE] PROGMEM = {
    0x01, 0x42, 0xC6, 0x1D, 0x0D, 0x00, 0x00, 0x00,   // 0x00
    0x00, 0xA5, 0x02, 0x00, 0x00, 0x28, 0x00, 0x00,   // 0x08
    0x00, 0x56, 0x2F, 0x28, 0x20, 0x9F, 0x01, 0x00,   // 0x10
    0x00, 0x00, 0x00, 0x20, 0x01, 0x01, 0x10, 0x21,   // 0x18
    0x00, 0x00, 0x00, 0x00, 0x19, 0x00, 0x30, 0x00,   // 0x20
    0xAC, 0xAE, 0x53, 0xD4, 0x40, 0x49, 0x05, 0x2C,   // 0x28
    0x18, 0x03, 0x10, 0xFA, 0x00, 0x00, 0x40, 0xC0,   // 0x30
    0x00, 0x00, 0x00, 0xCA, 0x00, 0x00                // 0x38
};

CMT2219A *CMT2219A::active_ = nullptr;
volatile uint16_t CMT2219A::buffer_[CMT2219A_PULSE_BUFFER];
volatile uint16_t CMT2219A::head_ = 0, CMT2219A::tail_ = 0;
volatile uint32_t CMT2219A::lastEdge_ = 0, CMT2219A::lost_ = 0;

static bool validHz(uint32_t hz) { return hz >= 500000000UL && hz <= 960000000UL; }
static int8_t bandwidthCode(uint16_t khz) { return khz == 50 ? 0 : khz == 100 ? 1 : khz == 200 ? 2 : khz == 500 ? 3 : -1; }

CMT2219A::CMT2219A(uint8_t csb, uint8_t dout, SPIClass &spi)
    : spi_(&spi), csb_(csb), dout_(dout), scl_(CMT2219A_NO_PIN), sda_(CMT2219A_NO_PIN) {}

CMT2219A::CMT2219A(uint8_t csb, uint8_t dout, uint8_t scl, uint8_t sda)
    : spi_(nullptr), csb_(csb), dout_(dout), scl_(scl), sda_(sda) {}

// ---- register access: MSB first, bit 7 of the address set = read, up to 1 MHz ----
void CMT2219A::select(bool on) {
    if (on && spi_) spi_->beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
    if (!on) delayMicroseconds(1);
    digitalWrite(csb_, on ? LOW : HIGH);
    if (on) delayMicroseconds(1);
    if (!on && spi_) spi_->endTransaction();
}

void CMT2219A::shiftOut(uint8_t v) {
    if (spi_) { spi_->transfer(v); return; }
    for (uint8_t i = 0; i < 8; i++, v <<= 1) {
        digitalWrite(scl_, LOW);
        digitalWrite(sda_, v & 0x80 ? HIGH : LOW);
        delayMicroseconds(1);
        digitalWrite(scl_, HIGH);          // the chip samples here
        delayMicroseconds(1);
    }
}

uint8_t CMT2219A::shiftIn() {
    if (spi_) return spi_->transfer(0);
    uint8_t v = 0;
    pinMode(sda_, INPUT);                  // let go before the falling edge, then the chip drives
    for (uint8_t i = 0; i < 8; i++) {
        digitalWrite(scl_, LOW);
        delayMicroseconds(1);
        digitalWrite(scl_, HIGH);
        v = v << 1 | (digitalRead(sda_) ? 1 : 0);
        delayMicroseconds(1);
    }
    return v;
}

uint8_t CMT2219A::readRegister(uint8_t address) {
    select(true);
    shiftOut(address | 0x80);
    uint8_t v = shiftIn();
    if (!spi_) digitalWrite(scl_, LOW);
    select(false);
    if (!spi_) pinMode(sda_, OUTPUT);      // the chip released the line with CSB
    return v;
}

void CMT2219A::writeRegister(uint8_t address, uint8_t value) {
    select(true);
    shiftOut(address & 0x7F);
    shiftOut(value);
    if (!spi_) digitalWrite(scl_, LOW);
    select(false);
}

// ---- states ----
CMT2219A::State CMT2219A::state() { return (State)(readRegister(REG_OP_CTRL) >> 5); }

bool CMT2219A::connected() {
    State s = state();                     // nothing connected reads as 0 or 7
    return s >= SLEEP && s <= RECEIVE;
}

bool CMT2219A::change(State target, uint8_t command) {
    writeRegister(REG_OP_CTRL, command);
    for (uint8_t i = 0; i < 50; i++) {     // tuning takes well below 1 ms
        if (state() == target) return true;
        delayMicroseconds(100);
    }
    return false;
}

bool CMT2219A::standby() { return change(STANDBY, GO_STANDBY); }
bool CMT2219A::receive() { return change(RECEIVE, GO_RECEIVE); }
bool CMT2219A::sleep()   { return change(SLEEP, GO_SLEEP); }

void CMT2219A::rearm() {
    writeRegister(REG_OP_CTRL, GO_STANDBY);
    delayMicroseconds(200);
    writeRegister(REG_OP_CTRL, GO_RECEIVE);
}

uint8_t CMT2219A::rssi() { return readRegister(REG_RSSI); }

// ---- setup ----
void CMT2219A::init() {
    digitalWrite(csb_, HIGH);
    pinMode(csb_, OUTPUT);
    if (fcsb_ != CMT2219A_NO_PIN) { digitalWrite(fcsb_, HIGH); pinMode(fcsb_, OUTPUT); }
    pinMode(dout_, INPUT);
    if (spi_) spi_->begin();
    else { digitalWrite(scl_, LOW); pinMode(scl_, OUTPUT); pinMode(sda_, OUTPUT); }
}

bool CMT2219A::reset() {
    for (uint8_t i = 0; i < 5; i++) {
        writeRegister(REG_SOFT_RESET, 0xFF);
        delay(20);                         // data sheet: at least 10 ms
        if (standby()) return true;
    }
    return false;
}

void CMT2219A::writeBank(const uint8_t *bank, bool progmem) {
    for (uint8_t i = 0; i < CMT2219A_CONFIG_SIZE; i++) writeRegister(i, progmem ? pgm_read_byte(bank + i) : bank[i]);
}

void CMT2219A::writeTuning() {             // only in STANDBY
    uint8_t pll[4];
    cmt2219aPll(hz_, pll);
    for (uint8_t i = 0; i < 4; i++) writeRegister(REG_PLL + i, pll[i]);
    writeRegister(REG_BANDWIDTH, 0x08 | bandwidthCode(khz_) << 4);
    writeRegister(REG_SQUELCH, squelch_);
}

bool CMT2219A::begin(uint32_t hz, uint16_t khz, uint8_t squelch) {
    if (!validHz(hz) || bandwidthCode(khz) < 0) return false;
    init();
    pause();
    if (!reset()) return false;
    writeBank(OOK_BANK, true);
    hz_ = hz; khz_ = khz; squelch_ = squelch;
    writeTuning();
    if (!receive()) return false;
    resume();
    return true;
}

bool CMT2219A::loadConfig(const uint8_t *bank) {
    init();
    pause();
    if (!reset()) return false;
    writeBank(bank, false);
    hz_ = 0; khz_ = 0; squelch_ = bank[REG_SQUELCH];
    if (!receive()) return false;
    resume();
    return true;
}

void CMT2219A::end() { pause(); sleep(); }

bool CMT2219A::setFrequency(uint32_t hz) {
    if (!validHz(hz) || !khz_) return false;
    hz_ = hz;
    standby(); writeTuning();
    return receive();
}

bool CMT2219A::setBandwidth(uint16_t khz) {
    if (bandwidthCode(khz) < 0 || !khz_) return false;
    khz_ = khz;
    standby(); writeTuning();
    return receive();
}

void CMT2219A::setSquelch(uint8_t level) {
    squelch_ = level;
    standby(); writeRegister(REG_SQUELCH, level);
    receive();
}

// ---- pulses ----
void ISR_CODE CMT2219A::onEdge() {
    uint32_t now = micros(), us = now - lastEdge_;
    lastEdge_ = now;
    uint16_t next = (head_ + 1) & (CMT2219A_PULSE_BUFFER - 1);
    if (next == tail_) { lost_ = lost_ + 1; return; }
    uint16_t v = us > 0x7FFF ? 0x7FFF : (uint16_t)us;
    if (!digitalRead(active_->dout_)) v |= 0x8000;   // low now, so the pulse was high
    buffer_[head_] = v;
    head_ = next;
}

void CMT2219A::pause() {
    if (listening_) detachInterrupt(digitalPinToInterrupt(dout_));
    listening_ = false;
}

void CMT2219A::resume() {
    if (listening_) return;
    if (active_ && active_ != this) active_->pause();
    active_ = this;
    head_ = tail_ = 0; lost_ = 0; lastEdge_ = micros();
    listening_ = true;
    attachInterrupt(digitalPinToInterrupt(dout_), onEdge, CHANGE);
}

bool CMT2219A::read(Pulse &p) {
    noInterrupts();
    bool any = head_ != tail_;
    uint16_t v = any ? buffer_[tail_] : 0;
    if (any) tail_ = (tail_ + 1) & (CMT2219A_PULSE_BUFFER - 1);
    interrupts();
    if (!any) return false;
    p.us = v & 0x7FFF; p.high = v & 0x8000;
    return true;
}

bool CMT2219A::idle(uint32_t us) const {
    noInterrupts();
    uint32_t last = lastEdge_;             // read before micros(), otherwise the difference can wrap
    bool empty = head_ == tail_;
    interrupts();
    return empty && micros() - last > us;
}

uint32_t CMT2219A::lostPulses() const {
    noInterrupts();
    uint32_t n = lost_;
    interrupts();
    return n;
}
