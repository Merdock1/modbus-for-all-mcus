#pragma once
#include <stdint.h>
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
    ServerNak = 0x29,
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
inline const char* toString(Result r) {
    switch (r) {
        case Result::Ok: return "ok";
        case Result::IllegalFunction: return "illegal function";
        case Result::IllegalAddress: return "illegal data address";
        case Result::IllegalValue: return "illegal data value";
        case Result::ServerFailure: return "server device failure";
        case Result::Acknowledge: return "acknowledge";
        case Result::ServerBusy: return "server device busy";
        case Result::MemoryParity: return "memory parity error";
        case Result::GatewayPathUnavailable: return "gateway path unavailable";
        case Result::GatewayTargetFailed: return "gateway target failed to respond";
        case Result::ServerNak: return "server program NAK";
        case Result::NoResponse: return "no response";
        case Result::BadFrame: return "bad frame";
        case Result::Timeout: return "timeout";
        case Result::Busy: return "transport busy";
        case Result::CrcError: return "crc error";
        case Result::FrameError: return "framing error";
        case Result::ConnectionLost: return "connection lost";
        case Result::ProtocolError: return "protocol error";
        case Result::InvalidArgument: return "invalid argument";
        case Result::ExceptionReceived: return "modbus exception";
        default: return "unknown";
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
inline const char* toString(Exception e) {
    switch (e) {
        case Exception::None: return "none";
        case Exception::IllegalFunction: return "illegal function";
        case Exception::IllegalAddress: return "illegal data address";
        case Exception::IllegalValue: return "illegal data value";
        case Exception::ServerFailure: return "server device failure";
        case Exception::Acknowledge: return "acknowledge";
        case Exception::ServerBusy: return "server device busy";
        case Exception::MemoryParity: return "memory parity error";
        case Exception::GatewayPathUnavailable: return "gateway path unavailable";
        case Exception::GatewayTargetFailed: return "gateway target failed to respond";
        default: return "unknown exception";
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
