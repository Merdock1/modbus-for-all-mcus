#pragma once
#include <stdint.h>
#include "../core/Frame.h"
#include "../core/Result.h"
#include "../transport/Port.h"
namespace modbus {
typedef unsigned long (*Clock)();
class Client {
  public:
    typedef void (*Callback)(void* context, Result result, const Frame& response);
    Client(Port& port, Clock clock, uint32_t timeoutMs = 1000);
    bool begin() { return port_.begin(); }
    uint16_t requestRaw(const Frame& request, Callback callback, void* context);
    bool readHolding(uint8_t unit, uint16_t address, uint16_t count, uint16_t* values,
                     Callback callback = nullptr, void* context = nullptr);
    bool readCoils(uint8_t unit, uint16_t address, uint16_t count, bool* values,
                   Callback callback = nullptr, void* context = nullptr);
    bool writeSingle(uint8_t unit, uint16_t address, uint16_t value,
                     Callback callback = nullptr, void* context = nullptr);
    bool sendOnly(const Frame& frame) { return port_.send(frame); }
    void task();
  private:
    enum class Op : uint8_t { Raw, ReadHolding, ReadCoils, WriteSingle };
    struct Pending {
        bool used = false;
        bool transactional = false;
        uint16_t transactionId = 0;
        uint8_t unit = 0;
        uint32_t peer = 0;
        uint32_t started = 0;
        Callback callback = nullptr;
        void* context = nullptr;
        Op op = Op::Raw;
        uint16_t* words = nullptr;
        bool* bits = nullptr;
        uint16_t count = 0;
    };
    uint16_t submit(const Frame& request, Op op, Callback callback, void* context,
                    uint16_t* words = nullptr, bool* bits = nullptr, uint16_t count = 0);
    Pending* match(const Frame& response);
    void complete(Pending& pending, Result result, const Frame& response);
    Port& port_;
    Clock clock_;
    uint32_t timeoutMs_;
    uint16_t nextTransactionId_ = 1;
    Pending pending_[MODBUS_MAX_PENDING];
};
}
