// Decoder for Fine Offset WH1080 weather stations and their many rebrands, among
// them the Steinberg SBS-WS-100. Plain C++, independent of the receiver.
//
// Every HIGH pulse is a bit: short (~0.5 ms) = 1, long (~1.5 ms) = 0.
//   0xFF | type 4 | id 8 | temperature 12 | humidity 8 | wind 8 | gust 8 | rain 16 | flags 4 | direction 4 | CRC 8
// The format was first documented by others, see fineoffset_wh1080.c in rtl_433.
// SPDX-License-Identifier: MIT
#ifndef WH1080_H
#define WH1080_H

#include <stdint.h>
#include <string.h>

struct WH1080Reading {
    uint8_t  id;               // may change when the batteries are replaced
    int16_t  temperature10;    // 0.1 degC
    uint8_t  humidity;         // %
    uint8_t  wind, gust;       // x 0.34 m/s
    uint16_t rain;             // running counter, x 0.3 mm
    uint8_t  direction;        // x 22.5 deg, 0 = north, clockwise
    bool     batteryLow;
};

class WH1080 {
public:
    // Feed pulses one by one. true: a packet with a valid CRC is complete.
    bool add(uint16_t us, bool high, WH1080Reading &out) {
        if (us > 7000) return finish(out);                 // silence: the pulse before it was the last bit
        if (us < 200) { glitch_ += us; return false; }
        if (glitch_ && high == lastHigh_) {               // a spike split one pulse in two
            lastUs_ += glitch_ + us;
            glitch_ = 0;
            return false;
        }
        glitch_ = 0;
        bool done = lastHigh_ && lastUs_ && push(lastUs_ < 950, out);
        lastUs_ = us; lastHigh_ = high;
        return done;
    }
    // Call when the signal has been idle for a few ms: the last bit has no edge after it.
    bool finish(WH1080Reading &out) {
        bool done = lastHigh_ && lastUs_ && push(lastUs_ < 950, out);
        reset();
        return done;
    }
    void reset() { memset(bits_, 0, sizeof bits_); n_ = 0; lastUs_ = 0; glitch_ = 0; lastHigh_ = false; }

    static uint8_t crc(const uint8_t *d, uint8_t n) {     // polynomial 0x31, start 0xFF
        uint8_t c = 0xFF;
        while (n--) {
            c ^= *d++;
            for (uint8_t i = 0; i < 8; i++) c = c & 0x80 ? (uint8_t)(c << 1 ^ 0x31) : (uint8_t)(c << 1);
        }
        return c;
    }

private:
    // The last 88 bits. Noise in front of a packet simply falls out at the other end.
    bool push(bool one, WH1080Reading &r) {
        for (uint8_t i = 0; i < 10; i++) bits_[i] = (uint8_t)(bits_[i] << 1 | bits_[i + 1] >> 7);
        bits_[10] = (uint8_t)(bits_[10] << 1 | (one ? 1 : 0));
        if (n_ < 84) n_++;
        // the first bits of the preamble may be missing, four are enough
        if (n_ < 84 || (bits_[0] & 0x0F) != 0x0F || bits_[1] >> 4 != 0xA) return false;
        uint8_t m[10];
        memcpy(m, bits_, 10); m[0] = 0xFF;
        if (crc(m, 10) != bits_[10]) return false;
        r.id = (uint8_t)(m[1] << 4 | m[2] >> 4);
        r.temperature10 = (int16_t)((m[2] & 0x03) << 8 | m[3]) - 400;
        r.humidity = m[4]; r.wind = m[5]; r.gust = m[6];
        r.rain = (uint16_t)(m[7] << 8 | m[8]);
        r.batteryLow = m[9] >> 4 == 1; r.direction = m[9] & 0x0F;
        n_ = 0;
        // An 8 bit CRC lets one in 256 random packets pass. Drop the impossible ones.
        return r.humidity >= 1 && r.humidity <= 100 && r.temperature10 <= 600 && r.gust >= r.wind;
    }
    uint8_t  bits_[11] = {0}, n_ = 0;
    uint16_t lastUs_ = 0, glitch_ = 0;
    bool     lastHigh_ = false;
};

#endif
