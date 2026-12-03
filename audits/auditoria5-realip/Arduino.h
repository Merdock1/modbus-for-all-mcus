// Stub de Arduino con la semantica REAL de IPAddress (copiada de
// ArduinoCore-avr cores/arduino/IPAddress.h: union bytes[4]/dword; el primer
// octeto queda en el byte bajo en una CPU little-endian).  Solo para la sonda
// 1 de audits/auditoria5-probes.cpp.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
class IPAddress {
  public:
    IPAddress() { _address.dword = 0; }
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
        _address.bytes[0] = a; _address.bytes[1] = b; _address.bytes[2] = c; _address.bytes[3] = d;
    }
    IPAddress(uint32_t v) { _address.dword = v; }
    operator uint32_t() const { return _address.dword; }
    uint8_t operator[](int i) const { return _address.bytes[i]; }
  private:
    union { uint8_t bytes[4]; uint32_t dword; } _address;
};
class Stream {
  public:
    virtual ~Stream() = default;
    virtual int available() = 0;
    virtual int read() = 0;
    virtual size_t write(uint8_t value) = 0;
    virtual size_t write(const uint8_t* data, size_t size) = 0;
    virtual void flush() {}
};
unsigned long micros();
unsigned long millis();
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t value);
void delayMicroseconds(uint32_t value);
