#pragma once
#include "../core/Frame.h"
namespace modbus {
/**
 * A transport moves complete Modbus frames. It never parses function codes.
 * `receive` must be non-blocking and return false when no frame is ready.
 */
class Port {
  public:
    virtual ~Port() = default;
    virtual bool begin() = 0;
    virtual void task() = 0;
    virtual bool receive(Frame& frame) = 0;
    virtual bool send(const Frame& frame) = 0;
    /** TCP ports assign and match transaction ids; RTU ports do not. */
    virtual bool usesTransactionIds() const { return false; }
};
}
