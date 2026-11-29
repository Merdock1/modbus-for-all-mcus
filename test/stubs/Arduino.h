#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#ifndef F
  #define F(x) (x)
#endif

class IPAddress {
  public:
    IPAddress(uint32_t value = 0) : value_(value) {}
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
        : value_((static_cast<uint32_t>(a) << 24) | (static_cast<uint32_t>(b) << 16) |
                 (static_cast<uint32_t>(c) << 8) | d) {}
    operator uint32_t() const { return value_; }
    bool operator==(const IPAddress& other) const { return value_ == other.value_; }
    explicit operator bool() const { return value_ != 0; }
  private:
    uint32_t value_;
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

extern unsigned long g_modbusMicros;
unsigned long micros();
unsigned long millis();
void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t value);
void delayMicroseconds(uint32_t value);
