#pragma once
#include <stdint.h>
#include "../core/Frame.h"
namespace modbus {
struct PortStats {
    uint32_t rxFrames = 0;
    uint32_t txFrames = 0;
    uint32_t rxBytes = 0;
    uint32_t txBytes = 0;
    uint32_t crcErrors = 0;
    uint32_t framingErrors = 0;
    uint32_t protocolErrors = 0;
    uint32_t overrunErrors = 0;
    uint32_t timeouts = 0;
};
class Port {
  public:
    virtual ~Port() = default;
    virtual bool begin() = 0;
    virtual void task() = 0;
    virtual bool receive(Frame& frame) = 0;
    virtual bool send(const Frame& frame) = 0;
    virtual bool usesTransactionIds() const { return false; }
    virtual bool connected() { return true; }
    virtual bool isSerialLine() const { return false; }
    virtual bool isAsciiLine() const { return false; }
    virtual void setAsciiDelimiter(uint8_t) {}
    virtual const PortStats& stats() const {
        static const PortStats empty;
        return empty;
    }
    virtual void resetStats() {}
};
}
