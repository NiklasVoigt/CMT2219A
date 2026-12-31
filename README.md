# CMT2219A

Arduino driver for the CMOSTEK **CMT2219A** sub-GHz receiver, sold by HopeRF as the module **RFM219S / RFM219SW**.

It receives OOK in *direct mode*: the chip puts the demodulated signal on DOUT, and the library hands it to your sketch as a list of pulses. That is what you need for weather stations, remote controls and other devices with their own protocol.

- Set frequency, bandwidth and squelch at run time, no vendor tool needed
- Pulses are captured by interrupt into a buffer, `loop()` may be busy for a while
- Read the signal strength
- Recovers a receiver that has gone silent (`rearm()`)
- Hardware SPI, or any three pins without extra parts
- ESP8266, ESP32 and AVR

## Status

Tested on a WEMOS D1 mini (ESP8266) with an RFM219S at 868 MHz: register access, all settings, sleep and wake-up, and reception of a weather station. With hardware SPI and with three plain pins it received all 8 transmissions in 6.5 minutes. The library compiles for ESP32 and AVR but has not been run on them yet, nor at 915 MHz. Reports are welcome.

Not covered: FSK, packet and buffer mode, the FIFO, and frequencies below 500 MHz. For these you can load a register export from the vendor tool RFPDK with `loadConfig()`.

## Installation

**PlatformIO**, in `platformio.ini`:

```ini
[env:d1_mini]
platform = espressif8266
board = d1_mini
framework = arduino
monitor_speed = 115200
lib_deps = https://github.com/NiklasVoigt/CMT2219A.git#v0.1.1
```

**Arduino IDE**: download this repository as ZIP, then *Sketch > Include Library > Add .ZIP Library*.

## Wiring

The module runs on 3.3 V. **Its inputs do not tolerate 5 V: on a 5 V board use level shifters.**

| Module | Function | WEMOS D1 mini in the examples |
|---|---|---|
| CSB | register select | D1 |
| DOUT (GPO4) | received signal, needs an interrupt pin | D2 |
| SCL | clock | D5 |
| SDA | data, both directions | D7 |
| FCSB | FIFO select | leave open, or `setFifoSelectPin()` |

The chip has a single data pin. With three plain pins (the default in the examples) the library switches the direction itself. With hardware SPI connect SDA directly to MISO and through a resistor of a few kΩ to MOSI, so that board and chip never drive against each other:

```cpp
CMT2219A radio(CSB, DOUT, SCL, SDA);   // three pins
CMT2219A radio(CSB, DOUT);             // hardware SPI
```

Reading `rssi()` over three plain pins raised the measured noise level by 8 to 16 steps in our setup, reception did not suffer.

## Use

```cpp
#include <CMT2219A.h>

CMT2219A radio(D1, D2, D5, D7);

void setup() {
  Serial.begin(115200);
  if (!radio.begin(868350000, 200, 40)) Serial.println("no answer");
}

void loop() {
  CMT2219A::Pulse p;
  while (radio.read(p)) {
    // p.us microseconds long, p.high = level
  }
}
```

| Example | |
|---|---|
| `ReceivePulses` | prints every transmission as pulse lengths, the start for an unknown protocol |
| `SignalMeter` | signal strength, to find the noise level |
| `WH1080Weather` | decodes Fine Offset WH1080 weather stations and rebrands such as the Steinberg SBS-WS-100 |
| `FrequencySearch` | finds the real frequency of such a station |

## Choosing the settings

**Bandwidth** (50, 100, 200, 500 kHz): half the bandwidth means 3 dB less noise, but transmitter and receiver together may be off by less than half of it. Start with 200 kHz, find the exact frequency, then try 100 kHz.

**Squelch** (0 to 255): below this level DOUT stays silent and `rssi()` returns 0. The vendor tool uses 40. In our receiver that cut off the end of weak packets, 16 worked better. If your protocol has a checksum, prefer a low value.

**Data rate**: the built-in settings suit pulses of roughly 0.3 to 1.5 ms. Much faster signals need a different smoothing, see `loadConfig()`.

**`rearm()`**: our receiver sometimes reported RECEIVE but no longer delivered a signal. Switching it to standby and back every 5 s while nothing is being received cured it. The examples do this.

## Registers the library sets

| Register | Meaning | Values |
|---|---|---|
| `0x01`..`0x04` | frequency: (f + 280 kHz) / 13 MHz = N + K / 2^20, N in `0x01`, K in `0x02` (low), `0x03`, `0x04` bits 3:0 | 500 to 960 MHz |
| `0x0D` | bits 5:4 bandwidth, bit 3 = 1: intermediate frequency 280 kHz | 0 = 50, 1 = 100, 2 = 200, 3 = 500 kHz |
| `0x13` | squelch | 0 to 255 |
| `0x45` | signal strength, read only | 0 to 255 |
| `0x47` | write `0x02` standby, `0x08` receive, `0x10` sleep; bits 7:5 read: 1 sleep, 2 standby, 3 tune, 4 receive | |
| `0x4F` | write `0xFF`: reset | |

All other values are those of the vendor tool for OOK in direct mode.

## Tests

```sh
g++ -std=c++11 -Wall -Wextra -Isrc -o /tmp/t test/test.cpp && /tmp/t
g++ -std=c++11 -Wall -Wextra -Isrc -Itest/stub -o /tmp/t test/test_driver.cpp src/CMT2219A.cpp && /tmp/t   # against a simulated chip
```

## Credits and license

MIT license. The WH1080 format was documented by others long before, among them the authors of [rtl_433](https://github.com/merbanan/rtl_433/blob/master/src/devices/fineoffset_wh1080.c). Not affiliated with CMOSTEK or HopeRF.
