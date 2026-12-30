// Finds the real frequency of a WH1080 weather station. Cheap transmitters are often off
// by some 10 kHz. Listens 52 s per step, because the station transmits every 48 s.
// Put the receiver a few metres from the station. Takes about 13 minutes.
#include <CMT2219A.h>
#include <WH1080.h>

// Wiring for a WEMOS D1 mini. Other boards: change the pins, DOUT needs an interrupt.
//   CSB = D1, DOUT = D2, SCL = D5, SDA = D7
#if defined(ESP8266)
CMT2219A radio(D1, D2, D5, D7);          // csb, dout, scl, sda
#elif defined(ESP32)
CMT2219A radio(5, 4, 18, 23);
#else
CMT2219A radio(10, 2, 7, 8);
#endif

const uint32_t FROM = 868200000, TO = 868550000, STEP = 25000;

WH1080 decoder;
WH1080Reading r;
uint32_t bestHz = 0;
uint8_t bestRssi = 0;

void setup() {
  Serial.begin(115200);
  while (!radio.begin(FROM, 50, 16)) { Serial.println(F("CMT2219A does not answer")); delay(2000); }

  for (uint32_t hz = FROM; hz <= TO; hz += STEP) {
    radio.setFrequency(hz);
    uint8_t packets = 0, peak = 0, level = 0;
    uint32_t start = millis(), sampled = 0, faded = 0;
    while (millis() - start < 52000UL) {
      if (millis() - sampled >= 5) {                 // peak of the last 200 ms or so
        sampled = millis();
        uint8_t v = radio.rssi();
        if (v > level) level = v;
        else if (millis() - faded >= 200) { faded = millis(); level = v; }
      }
      CMT2219A::Pulse p;
      bool hit = false;
      while (radio.read(p)) hit |= decoder.add(p.us, p.high, r);
      if (radio.idle(20000)) hit |= decoder.finish(r);
      if (hit) { packets++; if (level > peak) peak = level; }
      yield();
    }
    Serial.print(hz / 1000); Serial.print(F(" kHz: ")); Serial.print(packets);
    Serial.print(F(" packets, signal ")); Serial.println(peak);
    if (packets && peak > bestRssi) { bestRssi = peak; bestHz = hz; }
  }
  if (bestHz) { Serial.print(F("Best: ")); Serial.print(bestHz / 1000); Serial.println(F(" kHz")); }
  else Serial.println(F("Nothing received. Closer to the station? Fresh batteries?"));
}

void loop() {}
