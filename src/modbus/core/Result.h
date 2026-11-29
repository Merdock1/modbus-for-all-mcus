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
    Busy = 0xE5
};
inline bool isException(Result r) {
    return r == Result::IllegalFunction || r == Result::IllegalAddress ||
           r == Result::IllegalValue || r == Result::ServerFailure;
}
}
