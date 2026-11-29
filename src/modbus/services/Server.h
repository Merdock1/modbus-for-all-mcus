#pragma once
#include "../core/DeviceHooks.h"
#include "../core/RegisterBank.h"
#include "../transport/Port.h"
namespace modbus {
struct ServerStats {
    uint32_t requests = 0;
    uint32_t responses = 0;
    uint32_t exceptions = 0;
    uint32_t ignored = 0;
};
class Server {
  public:
    typedef void (*ErrorCallback)(void* context, Result result, const Frame& request);
    Server(Port& port, RegisterBank& bank, uint8_t unit = 0, DeviceHooks* hooks = nullptr);
    bool begin();
    void task();
    void setUnit(uint8_t unit) { unit_ = unit; }
    void setHooks(DeviceHooks* hooks) { hooks_ = hooks; }
    void onError(ErrorCallback callback, void* context = nullptr) {
        errorCallback_ = callback;
        errorContext_ = context;
    }
    const ServerStats& stats() const { return stats_; }
    const PortStats& portStats() const { return port_.stats(); }
    RegisterBank& bank() { return bank_; }
  private:
    Port& port_;
    RegisterBank& bank_;
    uint8_t unit_ = 0;
    DeviceHooks* hooks_ = nullptr;
    ErrorCallback errorCallback_ = nullptr;
    void* errorContext_ = nullptr;
    ServerStats stats_;
};
}
