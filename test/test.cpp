// Runs on a PC:  g++ -std=c++11 -Wall -Wextra -Isrc -o /tmp/t test/test.cpp && /tmp/t
#include "CMT2219A_Pll.h"
#include "WH1080.h"
#include <cstdio>
#include <cstdlib>

static int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("line %d failed: %s\n", __LINE__, #c); bad++; } } while (0)

// One packet as pulses: +us = high, -us = low
static int pulses(const uint8_t *m, int out[], int skipPreamble) {
    int n = 0;
    for (int i = skipPreamble; i < 88; i++) {
        bool one = m[i / 8] >> (7 - i % 8) & 1;
        out[n++] = (one ? 430 : 1415) + rand() % 80 - 40;
        out[n++] = -(1000 + rand() % 80 - 40);
    }
    return n - 1;                          // no edge after the last bit
}
static bool feed(WH1080 &d, const int p[], int n, WH1080Reading &r) {
    bool ok = false;
    for (int i = 0; i < n; i++) ok |= d.add((uint16_t)abs(p[i]), p[i] > 0, r);
    return ok | d.finish(r);
}

int main() {
    uint8_t p[4];
    cmt2219aPll(868377000, p);             // matches an export of the vendor tool
    CHECK(p[0] == 0x42 && p[1] == 0xC6 && p[2] == 0x1D && p[3] == 0x0D);
    for (uint32_t hz = 500000000; hz <= 960000000; hz += 1234567) {
        cmt2219aPll(hz, p);
        CHECK(labs((long)cmt2219aHz(p) - (long)hz) <= 7 && p[3] < 16);
    }
    cmt2219aPll(868 * 1000000UL + 720000 - 1, p);   // K rounds, N stays consistent
    CHECK(labs((long)cmt2219aHz(p) - 868719999L) <= 7);

    // recorded from a real Steinberg SBS-WS-100
    const uint8_t rec[][11] = {{0xFF, 0xAD, 0xB1, 0xD7, 0x0A, 0x09, 0x0E, 0x03, 0x19, 0x19, 0xF9},
                               {0xFF, 0xAD, 0xB1, 0xD6, 0x0A, 0x07, 0x09, 0x03, 0x19, 0x17, 0x2B}};
    int q[400];
    WH1080 d; WH1080Reading r;
    for (int skip = 0; skip <= 4; skip++) {
        CHECK(feed(d, q, pulses(rec[0], q, skip), r));
        CHECK(r.id == 0xDB && r.temperature10 == 71 && r.humidity == 10 && r.wind == 9 && r.gust == 14 && r.rain == 793 && r.direction == 9 && r.batteryLow);
    }
    CHECK(feed(d, q, pulses(rec[1], q, 0), r) && r.temperature10 == 70 && r.direction == 7);

    int n = pulses(rec[0], q, 0);          // a spike in the middle of a long pulse
    int s[400], k = 0;
    for (int i = 0; i < n; i++) { if (q[i] > 1300) { s[k++] = 700; s[k++] = -40; s[k++] = q[i] - 740; } else s[k++] = q[i]; if (k > 390) break; }
    CHECK(feed(d, s, k, r) && r.temperature10 == 71);

    int ok = 0;                            // noise directly before the packet
    for (int t = 0; t < 200; t++) {
        for (int i = 0; i < 300; i++) d.add((uint16_t)(50 + rand() % 3000), i & 1, r);
        ok += feed(d, q, pulses(rec[0], q, 0), r) && r.temperature10 == 71;
    }
    CHECK(ok >= 190);

    ok = 0;                                // after the packet a pause, then noise: no idle time for finish()
    for (int t = 0; t < 200; t++) {
        int m = pulses(rec[0], q, 0); bool hit = false;
        for (int i = 0; i < 300; i++) d.add((uint16_t)(50 + rand() % 3000), i & 1, r);
        for (int i = 0; i < m; i++) hit |= d.add((uint16_t)abs(q[i]), q[i] > 0, r);
        hit |= d.add(9000 + rand() % 9000, false, r);
        ok += hit && r.temperature10 == 71;
    }
    CHECK(ok >= 190);

    int wrong = 0;                         // every single flipped bit must be noticed
    for (int b = 8; b < 88; b++) {
        uint8_t m[11]; memcpy(m, rec[0], 11); m[b / 8] ^= 0x80 >> b % 8;
        wrong += feed(d, q, pulses(m, q, 0), r);
    }
    CHECK(wrong == 0);

    uint8_t frost[11] = {0xFF, 0xAD, 0xB1, 0x5B, 60, 0, 0, 0, 0, 0, 0};   // below zero: 347 - 400
    frost[10] = WH1080::crc(frost, 10);
    CHECK(feed(d, q, pulses(frost, q, 0), r) && r.temperature10 == -53);

    printf(bad ? "%d checks failed\n" : "all checks passed (noise test %d/200)\n", bad ? bad : ok);
    return bad != 0;
}
