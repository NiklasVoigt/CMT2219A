// Prints every transmission as a list of pulse lengths: the first step to an unknown
// protocol. +430 = 430 us high, -1000 = 1000 us low.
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

const uint32_t FREQUENCY = 868350000;
const uint16_t MIN_US = 100, GAP_US = 8000;   // shorter = noise, longer = end of a transmission
const uint16_t MIN_PULSES = 30;

#if defined(__AVR__)
int16_t list[200];
#else
int16_t list[600];
#endif
uint16_t n = 0;

void show() {
  if (n >= MIN_PULSES) {
    Serial.print(n); Serial.print(F(" pulses, rssi ")); Serial.print(radio.rssi()); Serial.print(F(":"));
    for (uint16_t i = 0; i < n; i++) { Serial.print(list[i] > 0 ? F(" +") : F(" ")); Serial.print(list[i]); }
    Serial.println();
  }
  n = 0;
}

void setup() {
  Serial.begin(115200);
  while (!radio.begin(FREQUENCY, 200, 40)) { Serial.println(F("CMT2219A does not answer")); delay(2000); }
}

void loop() {
  static uint32_t rearmed = 0;
  CMT2219A::Pulse p;
  while (radio.read(p)) {
    if (p.us > GAP_US) show();
    else if (p.us < MIN_US) n = 0;                     // noise
    else if (n < sizeof list / sizeof list[0]) list[n++] = p.high ? p.us : -(int16_t)p.us;
  }
  if (radio.idle(GAP_US)) show();
  if (radio.idle(500000) && millis() - rearmed > 5000) { radio.rearm(); rearmed = millis(); }
}
