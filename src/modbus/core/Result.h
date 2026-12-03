#pragma once
#include <stdint.h>
#if defined(ARDUINO) && defined(__AVR__)
  #include <Arduino.h>
#endif
/**
 * Text of a diagnostic.  On AVR the literals live in flash and the type is
 * the one Serial.print() reads directly; elsewhere it is a plain C string.
 * Do not wrap it in String: that copies the text to RAM on AVR.
 */
#if defined(ARDUINO) && defined(__AVR__)
  #define MODBUS_TEXT(s) F(s)
namespace modbus { typedef const __FlashStringHelper* Text; }
#else
  #define MODBUS_TEXT(s) (s)
namespace modbus { typedef const char* Text; }
#endif
namespace modbus {
/**
 * Local status/error space.  It deliberately does not share numeric values
 * with the Modbus wire exceptions (Exception enum).  A server-generated
 * exception is a local status; a client receives ExceptionReceived plus
 * Client::lastExceptionCode().
 */
enum class Result : uint8_t {
    Ok = 0,
    IllegalFunction = 0x20,
    IllegalAddress = 0x21,
    IllegalValue = 0x22,
    ServerFailure = 0x23,
    Acknowledge = 0x24,
    ServerBusy = 0x25,
    MemoryParity = 0x26,
    GatewayPathUnavailable = 0x27,
    GatewayTargetFailed = 0x28,
    NoResponse = 0x10,
    BadFrame = 0x11,
    Timeout = 0xE4,
    Busy = 0xE5,
    CrcError = 0xE6,
    FrameError = 0xE7,
    ConnectionLost = 0xE8,
    ProtocolError = 0xE9,
    InvalidArgument = 0xEA,
    ExceptionReceived = 0xEB
};
inline Text toString(Result r) {
    switch (r) {
        case Result::Ok: return MODBUS_TEXT("ok");
        case Result::IllegalFunction: return MODBUS_TEXT("illegal function");
        case Result::IllegalAddress: return MODBUS_TEXT("illegal data address");
        case Result::IllegalValue: return MODBUS_TEXT("illegal data value");
        case Result::ServerFailure: return MODBUS_TEXT("server device failure");
        case Result::Acknowledge: return MODBUS_TEXT("acknowledge");
        case Result::ServerBusy: return MODBUS_TEXT("server device busy");
        case Result::MemoryParity: return MODBUS_TEXT("memory parity error");
        case Result::GatewayPathUnavailable: return MODBUS_TEXT("gateway path unavailable");
        case Result::GatewayTargetFailed: return MODBUS_TEXT("gateway target failed to respond");
        case Result::NoResponse: return MODBUS_TEXT("no response");
        case Result::BadFrame: return MODBUS_TEXT("bad frame");
        case Result::Timeout: return MODBUS_TEXT("timeout");
        case Result::Busy: return MODBUS_TEXT("transport busy");
        case Result::CrcError: return MODBUS_TEXT("crc error");
        case Result::FrameError: return MODBUS_TEXT("framing error");
        case Result::ConnectionLost: return MODBUS_TEXT("connection lost");
        case Result::ProtocolError: return MODBUS_TEXT("protocol error");
        case Result::InvalidArgument: return MODBUS_TEXT("invalid argument");
        case Result::ExceptionReceived: return MODBUS_TEXT("modbus exception");
        default: return MODBUS_TEXT("unknown");
    }
}
enum class Exception : uint8_t {
    None = 0x00,
    IllegalFunction = 0x01,
    IllegalAddress = 0x02,
    IllegalValue = 0x03,
    ServerFailure = 0x04,
    Acknowledge = 0x05,
    ServerBusy = 0x06,
    MemoryParity = 0x08,
    GatewayPathUnavailable = 0x0A,
    GatewayTargetFailed = 0x0B
};
inline Exception toException(uint8_t code) {
    switch (code) {
        case 0x01: return Exception::IllegalFunction;
        case 0x02: return Exception::IllegalAddress;
        case 0x03: return Exception::IllegalValue;
        case 0x04: return Exception::ServerFailure;
        case 0x05: return Exception::Acknowledge;
        case 0x06: return Exception::ServerBusy;
        case 0x08: return Exception::MemoryParity;
        case 0x0A: return Exception::GatewayPathUnavailable;
        case 0x0B: return Exception::GatewayTargetFailed;
        default: return Exception::None;
    }
}
inline Text toString(Exception e) {
    switch (e) {
        case Exception::None: return MODBUS_TEXT("none");
        case Exception::IllegalFunction: return MODBUS_TEXT("illegal function");
        case Exception::IllegalAddress: return MODBUS_TEXT("illegal data address");
        case Exception::IllegalValue: return MODBUS_TEXT("illegal data value");
        case Exception::ServerFailure: return MODBUS_TEXT("server device failure");
        case Exception::Acknowledge: return MODBUS_TEXT("acknowledge");
        case Exception::ServerBusy: return MODBUS_TEXT("server device busy");
        case Exception::MemoryParity: return MODBUS_TEXT("memory parity error");
        case Exception::GatewayPathUnavailable: return MODBUS_TEXT("gateway path unavailable");
        case Exception::GatewayTargetFailed: return MODBUS_TEXT("gateway target failed to respond");
        default: return MODBUS_TEXT("unknown exception");
    }
}
inline bool isException(Result r) {
    return r == Result::IllegalFunction || r == Result::IllegalAddress ||
           r == Result::IllegalValue || r == Result::ServerFailure ||
           r == Result::Acknowledge || r == Result::ServerBusy ||
           r == Result::MemoryParity || r == Result::GatewayPathUnavailable ||
           r == Result::GatewayTargetFailed;
}
}
