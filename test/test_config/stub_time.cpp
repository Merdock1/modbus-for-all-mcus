// The transport sources are built in one of the two environments and need this
// tiny Arduino surface.  The other environment does not compile them and does not
// put the stubs on the include path, so the body is conditional.
#if defined(__has_include)
  #if __has_include(<Arduino.h>)
    #define TEST_CONFIG_HAS_STUBS 1
  #endif
#endif

#ifdef TEST_CONFIG_HAS_STUBS
#include <Arduino.h>
unsigned long g_modbusMicros = 1000;
unsigned long g_rtuPinModes = 0;
unsigned long g_rtuPinWrites = 0;
int g_rtuLastPinValue = -1;
int g_rtuLastPinNumber = -1;
int g_rtuLastModePin = -1;
int g_rtuLastModeValue = -1;
unsigned long micros() { return g_modbusMicros; }
unsigned long millis() { return g_modbusMicros / 1000UL; }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}
void delayMicroseconds(uint32_t value) { g_modbusMicros += value; }
#endif
