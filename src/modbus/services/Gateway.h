#pragma once
#include <stdint.h>
#if defined(ARDUINO)
  #include <Arduino.h>  // millis() for the convenience constructor
#endif
#include "../core/Frame.h"
#include "../transport/Port.h"
#include "Client.h"
namespace modbus {
/**
 * Forwards raw PDUs between a server-side Port and a client-side Port.
 * Route mapping is per downstream unit id.  No register table is involved.
 */
// Gateway changes size with MODBUS_MAX_ROUTES: see MODBUS_ABI in Config.h.
inline namespace MODBUS_ABI {
class Gateway {
  public:
    /** Explicit clock for both directions. */
    Gateway(Port& downstream, Port& upstream, Clock clock, uint32_t timeoutMs = 1000);
#if defined(ARDUINO)
    /** Arduino build: uses millis() and a 1000 ms upstream timeout. */
    Gateway(Port& downstream, Port& upstream) : Gateway(downstream, upstream, millis, 1000) {}
#endif
    bool begin();
    bool addRoute(uint8_t downstreamUnit, uint8_t upstreamUnit);
    void task();
  private:
    struct Route { bool used; uint8_t downstream; uint8_t upstream; };
    struct Context {
        bool used = false;
        Gateway* owner = nullptr;
        uint8_t unit = 0;
        uint8_t function = 0;
        uint16_t transactionId = 0;
        uint32_t peer = 0;
    };
    struct QueueItem {
        Frame frame;
        uint8_t upstreamUnit = 0;
        bool broadcast = false;
        bool used = false;
    };
    static void onUpstream(void* context, Result result, const Frame& response);
    void sendException(const Frame& request, uint8_t code);
    int8_t routeFor(uint8_t unit) const;
    Context* freeContext();
    bool enqueue(const Frame& request, uint8_t upstreamUnit, bool broadcast = false);
    void pump();
    Port& downstream_;
    Client upstreamClient_;
    Route routes_[MODBUS_MAX_ROUTES] = {};
    Context contexts_[MODBUS_GATEWAY_PENDING] = {};
    QueueItem queue_[kGatewayQueue];
    uint8_t queueHead_ = 0;
    uint8_t queueCount_ = 0;
};
}  // inline namespace MODBUS_ABI
}
