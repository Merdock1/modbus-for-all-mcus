#pragma once
#include <stdint.h>
#if defined(ARDUINO)
  #include <Arduino.h>  // millis() for the convenience constructor
#endif
#include "../core/RegisterBank.h"
#include "Client.h"
#include "Server.h"
namespace modbus {
/**
 * Polls one or more upstream clients and mirrors holding registers into the
 * bank of a local Server.  One outstanding read per slave.
 */
// Aggregator changes size with MODBUS_MAX_SLAVES: see MODBUS_ABI in Config.h.
inline namespace MODBUS_ABI {
class Aggregator {
  public:
    /** Explicit clock (host tests, custom timers). */
    Aggregator(Server& local, Clock clock);
#if defined(ARDUINO)
    /** Arduino build: uses millis(). */
    explicit Aggregator(Server& local) : Aggregator(local, millis) {}
#endif
    bool begin();
    bool addHolding(Client& client, uint8_t unit, uint16_t from, uint16_t to,
                    uint16_t count, uint32_t intervalMs);
    void task();
  private:
    struct Slave {
        bool used = false;
        Aggregator* owner = nullptr;
        bool pending = false;
        Client* client = nullptr;
        uint8_t unit = 0;
        uint16_t from = 0;
        uint16_t to = 0;
        uint16_t count = 0;
        uint32_t interval = 0;
        uint32_t next = 0;
        uint16_t values[kMaxReadWords] = {0};
    };
    static void onRead(void* context, Result result, const Frame& response);
    Server& local_;
    Clock clock_;
    Slave slaves_[MODBUS_MAX_SLAVES];
};
}  // inline namespace MODBUS_ABI
}
