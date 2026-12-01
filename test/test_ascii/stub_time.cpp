#include <Arduino.h>
unsigned long g_modbusMicros = 1000;
unsigned long micros() { return g_modbusMicros; }
unsigned long millis() { return g_modbusMicros / 1000UL; }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}
void delayMicroseconds(uint32_t value) { g_modbusMicros += value; }
