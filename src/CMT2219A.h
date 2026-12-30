// Arduino driver for the CMOSTEK CMT2219A receiver (HopeRF RFM219S / RFM219SW).
// OOK, direct mode: the demodulated signal appears on DOUT and the library hands
// it over as a list of pulses. https://github.com/NiklasVoigt/CMT2219A
// SPDX-License-Identifier: MIT
#ifndef CMT2219A_H
#define CMT2219A_H

#include <Arduino.h>
#include <SPI.h>
#include "CMT2219A_Pll.h"

// Pulses waiting for read(). Power of two, 2 bytes each.
#ifndef CMT2219A_PULSE_BUFFER
#if defined(__AVR__)
#define CMT2219A_PULSE_BUFFER 128
#else
#define CMT2219A_PULSE_BUFFER 1024
#endif
#endif

#define CMT2219A_NO_PIN      255
#define CMT2219A_CONFIG_SIZE 62        // registers 0x00..0x3D

class CMT2219A {
public:
    enum State : uint8_t { POWER_UP = 0, SLEEP = 1, STANDBY = 2, TUNE = 3, RECEIVE = 4, EEPROM_ACCESS = 5 };

    struct Pulse {
        uint16_t us;                   // length, at most 32767
        bool     high;                 // level during the pulse
    };

    // Hardware SPI. The chip has one data pin: connect SDA to MISO directly and
    // to MOSI through a resistor (see README).
    CMT2219A(uint8_t csb, uint8_t dout, SPIClass &spi = SPI);
    // Any three pins, no resistor needed.
    CMT2219A(uint8_t csb, uint8_t dout, uint8_t scl, uint8_t sda);

    // Only if FCSB is wired to the board: keeps it high. Call before begin().
    void setFifoSelectPin(uint8_t fcsb) { fcsb_ = fcsb; }

    // Resets the chip, writes the configuration and starts to receive.
    // false: a value is out of range or the chip does not answer.
    bool begin(uint32_t hz, uint16_t bandwidthKhz = 200, uint8_t squelch = 40);
    void end();                        // stop listening, chip to sleep

    // Change settings while receiving. false: out of range, nothing changed.
    bool setFrequency(uint32_t hz);            // 500 to 960 MHz
    bool setBandwidth(uint16_t khz);           // 50, 100, 200 or 500
    void setSquelch(uint8_t level);            // 0 = everything passes, 255 = nothing
    uint32_t frequency() const { return hz_; }
    uint16_t bandwidth() const { return khz_; }
    uint8_t  squelch() const   { return squelch_; }

    uint8_t rssi();                    // 0..255, no unit; 0 while below the squelch
    State   state();
    bool    connected();               // does the chip answer with a sensible state?
    bool    standby();
    bool    receive();
    bool    sleep();

    // The receiver can hang: it still reports RECEIVE but DOUT stays silent.
    // Call this every few seconds while idle(...) is true.
    void rearm();

    // ---- pulses on DOUT ----
    bool     read(Pulse &p);           // false: nothing there
    bool     idle(uint32_t us) const;  // no edge for that long and nothing to read
    uint32_t lostPulses() const;       // buffer was full
    void     pause();                  // interrupt off, e.g. during an OTA update
    void     resume();

    // ---- for everything this library does not cover ----
    // A complete register bank 0x00..0x3D, exported from the vendor tool RFPDK.
    // Replaces frequency, bandwidth and squelch; the getters no longer apply.
    bool    loadConfig(const uint8_t *bank);
    uint8_t readRegister(uint8_t address);
    void    writeRegister(uint8_t address, uint8_t value);

private:
    void init();
    bool reset();
    bool change(State target, uint8_t command);
    void writeBank(const uint8_t *bank, bool progmem);
    void writeTuning();
    void select(bool on);
    void shiftOut(uint8_t v);
    uint8_t shiftIn();
    static void onEdge();

    SPIClass *spi_;
    uint8_t   csb_, dout_, scl_, sda_, fcsb_ = CMT2219A_NO_PIN;
    uint32_t  hz_ = 0;
    uint16_t  khz_ = 0;
    uint8_t   squelch_ = 0;
    bool      listening_ = false;

    static CMT2219A *active_;          // the interrupt belongs to one receiver
    static volatile uint16_t buffer_[CMT2219A_PULSE_BUFFER];   // bit 15: level, 14..0: us
    static volatile uint16_t head_, tail_;
    static volatile uint32_t lastEdge_, lost_;
};

#endif
