// Frequency arithmetic of the CMT2219A. Plain C++, so it can be tested on a PC.
#ifndef CMT2219A_PLL_H
#define CMT2219A_PLL_H

#include <stdint.h>

#define CMT2219A_XTAL_HZ 26000000UL   // the PLL reference is half of it
#define CMT2219A_IF_HZ   280000UL     // intermediate frequency

// Registers 0x01..0x04 for a receive frequency of 500 to 960 MHz.
inline void cmt2219aPll(uint32_t hz, uint8_t out[4]) {
    const uint32_t ref = CMT2219A_XTAL_HZ / 2, lo = hz + CMT2219A_IF_HZ;
    uint32_t n = lo / ref;
    uint32_t k = (uint32_t)((((uint64_t)(lo % ref) << 20) + ref / 2) / ref);
    if (k >> 20) { k = 0; n++; }      // rounded up to the next integer
    out[0] = (uint8_t)n;
    out[1] = (uint8_t)k;
    out[2] = (uint8_t)(k >> 8);
    out[3] = (uint8_t)(k >> 16);
}

// The way back: which frequency do the registers stand for?
inline uint32_t cmt2219aHz(const uint8_t in[4]) {
    const uint32_t ref = CMT2219A_XTAL_HZ / 2;
    const uint32_t k = in[1] | (uint32_t)in[2] << 8 | (uint32_t)(in[3] & 0x0F) << 16;
    return in[0] * ref + (uint32_t)(((uint64_t)k * ref + (1UL << 19)) >> 20) - CMT2219A_IF_HZ;
}

#endif
