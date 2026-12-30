// Just enough Arduino to run the driver on a PC
#pragma once
#include <stdint.h>
#include <stddef.h>
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define CHANGE 3
#define PROGMEM
#define pgm_read_byte(p) (*(const uint8_t *)(p))
#define digitalPinToInterrupt(p) (p)
void pinMode(uint8_t, uint8_t); void digitalWrite(uint8_t, uint8_t); int digitalRead(uint8_t);
void attachInterrupt(uint8_t, void (*)(), int); void detachInterrupt(uint8_t);
void delay(uint32_t); void delayMicroseconds(uint32_t); uint32_t micros(); uint32_t millis();
inline void noInterrupts() {} inline void interrupts() {}
