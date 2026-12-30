// Receives WH1080 compatible weather stations (sold under many names). They transmit
// every 48 s. Find the exact frequency with the example FrequencySearch.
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

WH1080 decoder;
WH1080Reading r;

void show() {
  Serial.print(F("id ")); Serial.print(r.id, HEX);
  Serial.print(F("  ")); Serial.print(r.temperature10 / 10.0, 1);
  Serial.print(F(" C  ")); Serial.print(r.humidity);
  Serial.print(F(" %  wind ")); Serial.print(r.wind * 0.34, 1);
  Serial.print(F(" m/s  gust ")); Serial.print(r.gust * 0.34, 1);
  Serial.print(F(" m/s  from ")); Serial.print(r.direction * 22.5, 1);
  Serial.print(F(" deg  rain ")); Serial.print(r.rain * 0.3, 1);
  Serial.print(F(" mm")); Serial.println(r.batteryLow ? F("  BATTERY LOW") : F(""));
}

void setup() {
  Serial.begin(115200);
  // A low squelch keeps the end of weak packets; noise is rejected by the CRC.
  while (!radio.begin(868350000, 100, 16)) { Serial.println(F("CMT2219A does not answer")); delay(2000); }
}

void loop() {
  static uint32_t rearmed = 0;
  CMT2219A::Pulse p;
  while (radio.read(p)) if (decoder.add(p.us, p.high, r)) show();
  if (radio.idle(20000) && decoder.finish(r)) show();
  if (radio.idle(500000) && millis() - rearmed > 5000) { radio.rearm(); rearmed = millis(); }
}
