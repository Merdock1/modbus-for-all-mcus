#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 2
#ifndef F
  #define F(x) (x)
#endif

class IPAddress {
  public:
    IPAddress() { address_.dword = 0; }
    IPAddress(uint32_t value) { address_.dword = value; }
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
        address_.bytes[0] = a;
        address_.bytes[1] = b;
        address_.bytes[2] = c;
        address_.bytes[3] = d;
    }
    operator uint32_t() const { return address_.dword; }
    uint8_t operator[](int index) const { return address_.bytes[index]; }
    bool operator==(const IPAddress& other) const {
        return address_.dword == other.address_.dword;
    }
    explicit operator bool() const { return address_.dword != 0; }
  private:
    union {
        uint8_t bytes[4];
        uint32_t dword;
    } address_;
};

class Stream {
  public:
    virtual ~Stream() = default;
    virtual int available() = 0;
    virtual int read() = 0;
    virtual size_t write(uint8_t value) = 0;
    virtual size_t write(const uint8_t* data, size_t size) = 0;
    virtual void flush() {}
    // Print::availableForWrite() on the Arduino cores: 0 when the port cannot tell.
    virtual int availableForWrite() { return 0; }
};

extern unsigned long g_modbusMicros;
extern unsigned long g_rtuPinWrites;
extern int g_rtuLastPinValue;
extern int g_rtuLastPinNumber;
unsigned long micros();
unsigned long millis();
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t value);
void delayMicroseconds(uint32_t value);
