// Shows signal strength once a second: average and peak. Use the noise level to choose
// the squelch. Squelch 0, otherwise weak signals read as 0.
#include <CMT2219A.h>

// Wiring for a WEMOS D1 mini. Other boards: change the pins, DOUT needs an interrupt.
//   CSB = D1, DOUT = D2, SCL = D5, SDA = D7
#if defined(ESP8266)
CMT2219A radio(D1, D2, D5, D7);          // csb, dout, scl, sda
#elif defined(ESP32)
CMT2219A radio(5, 4, 18, 23);
#else
CMT2219A radio(10, 2, 7, 8);
#endif

void setup() {
  Serial.begin(115200);
  while (!radio.begin(868350000, 100, 0)) { Serial.println(F("CMT2219A does not answer")); delay(2000); }
  radio.pause();                             // pulses are not needed here
}

void loop() {
  uint32_t sum = 0, n = 0, start = millis();
  uint8_t peak = 0;
  while (millis() - start < 1000) {
    uint8_t v = radio.rssi();
    sum += v; n++;
    if (v > peak) peak = v;
    delay(5);
  }
  Serial.print(F("average ")); Serial.print(sum / n);
  Serial.print(F("  peak ")); Serial.println(peak);
}
