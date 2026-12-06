#include <Arduino.h>
unsigned long g_modbusMicros = 1000;
// Captured pin writes, used by the DE-polarity tests.
unsigned long g_rtuPinWrites = 0;
int g_rtuLastPinValue = -1;
int g_rtuLastPinNumber = -1;
unsigned long micros() { return g_modbusMicros; }
unsigned long millis() { return g_modbusMicros / 1000UL; }
// Captured pin modes, used by the RX pull-up test.
unsigned long g_rtuPinModes = 0;
int g_rtuLastModePin = -1;
int g_rtuLastModeValue = -1;
void pinMode(uint8_t pin, uint8_t mode) {
    ++g_rtuPinModes;
    g_rtuLastModePin = pin;
    g_rtuLastModeValue = mode;
}
void digitalWrite(uint8_t pin, uint8_t value) {
    ++g_rtuPinWrites;
    g_rtuLastPinNumber = pin;
    g_rtuLastPinValue = value;
}
void delayMicroseconds(uint32_t value) { g_modbusMicros += value; }
