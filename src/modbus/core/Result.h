#pragma once
#include <stdint.h>
namespace modbus {
enum class Result : uint8_t {
    Ok = 0,
    IllegalFunction = 1,
    IllegalAddress = 2,
    IllegalValue = 3,
    ServerFailure = 4,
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
inline bool isException(Result r) {
    return r == Result::IllegalFunction || r == Result::IllegalAddress ||
           r == Result::IllegalValue || r == Result::ServerFailure;
}
}
