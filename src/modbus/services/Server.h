#pragma once
#include "../core/DeviceHooks.h"
#include "../core/ServerState.h"
#include "../core/RegisterBank.h"
#include "../transport/Port.h"
namespace modbus {
struct ServerStats {
    uint32_t requests = 0;
    uint32_t responses = 0;
    uint32_t exceptions = 0;
    uint32_t ignored = 0;
};
struct RequestInfo {
    uint8_t unit = 0;
    uint8_t function = 0;
    uint16_t address = 0;
};
/**
 * Full view of a request for authorization.  FC17 carries both ranges; the
 * legacy hooks are then called twice (read range, then write range).
 */
struct AuthRequest {
    uint8_t function = 0;
    bool isWrite = false;
    bool hasAddress = false;
    uint16_t readAddress = 0;
    uint16_t readCount = 0;
    uint16_t writeAddress = 0;
    uint16_t writeCount = 0;
};
// See MODBUS_ABI in Config.h: the namespace name carries the build switches.
inline namespace MODBUS_ABI {
class Server {
  public:
    typedef void (*ErrorCallback)(void* context, Result result, const RequestInfo& request);
    typedef bool (*AuthorizeCallback)(void* context, uint32_t peer, uint8_t function, uint16_t address);
    typedef bool (*AuthorizePeerCallback)(void* context, const PeerInfo& peer,
                                          uint8_t function, uint16_t address);
    typedef bool (*AuthorizeRequestCallback)(void* context, const PeerInfo& peer,
                                             const AuthRequest& request);
#if MODBUS_ENABLE_ON_WRITE
    typedef void (*WriteCallback)(void* context, Area area, uint16_t address,
                                  uint16_t count);
#endif
/**
     * @param port  transport that delivers requests.
     * @param bank  register table the server reads and writes.
     * @param unit  Modbus unit id 1..247 (0 or >247 makes begin() fail).
     * @param hooks optional device identity and diagnostics callbacks.
     */
    Server(Port& port, RegisterBank& bank, uint8_t unit = 1, DeviceHooks* hooks = nullptr);
/** Start the transport.  Until it succeeds the server ignores every request. */
    bool begin();
    /** Configure the UART (baud + SERIAL_xEy) and then begin(). */
    bool begin(uint32_t baud, uint32_t config);
/**
 * Serve at most one request.  Call it from loop().  It never waits for a
 * request or a reply, and uses no delay(); on a serial line the response is
 * written out inside the call, so it returns after the frame has left the
 * wire (see the timing note in docs/API.md).
 */
    void task();
/**
     * Change the unit id.  On a serial line only 1..247 is accepted, the same
     * range begin() requires; on TCP any value is (0 answers every unit).
     * Returns false and keeps the previous unit when the value is rejected.
     */
    bool setUnit(uint8_t unit);
/** Replace the device-identity/diagnostics callbacks (stored in flash). */
    void setHooks(DeviceHooks* hooks) { hooks_ = hooks; }
    void onError(ErrorCallback callback, void* context = nullptr) {
        errorCallback_ = callback;
        errorContext_ = context;
    }
    /** Optional policy hook (TLS role, IP allow-list, read-only mode). */
    void onAuthorize(AuthorizeCallback callback, void* context = nullptr) {
        authorizeCallback_ = callback;
        authorizeContext_ = context;
    }
    /**
     * Preferred authorization hook: receives the origin IP/port/connection,
     * TLS flag and application role when the transport can provide them.
     */
    void onAuthorizePeer(AuthorizePeerCallback callback, void* context = nullptr) {
        authorizePeerCallback_ = callback;
        authorizePeerContext_ = context;
    }
    /** Complete-range policy; takes precedence over the legacy hooks. */
    void onAuthorizeRequest(AuthorizeRequestCallback callback, void* context = nullptr) {
        authorizeRequestCallback_ = callback;
        authorizeRequestContext_ = context;
    }
#if MODBUS_ENABLE_ON_WRITE
    /**
     * Called after an accepted master write and after its response was sent.
     * Reports the first written address and the count.  It is not called for
     * application-side write()/update(), Aggregator, file records or rejected
     * requests.  Keep it short: it runs inside task().
     */
    void onWrite(WriteCallback callback, void* context = nullptr) {
        writeCallback_ = callback;
        writeContext_ = context;
    }
#endif
    const ServerStats& stats() const { return stats_; }
    const ServerState& state() const { return state_; }
    const PortStats& portStats() const { return port_.stats(); }
    RegisterBank& bank() { return bank_; }
  private:
    Port& port_;
    RegisterBank& bank_;
    uint8_t unit_ = 0;
    DeviceHooks* hooks_ = nullptr;
    ErrorCallback errorCallback_ = nullptr;
    void* errorContext_ = nullptr;
    AuthorizeCallback authorizeCallback_ = nullptr;
    void* authorizeContext_ = nullptr;
    AuthorizePeerCallback authorizePeerCallback_ = nullptr;
    void* authorizePeerContext_ = nullptr;
    AuthorizeRequestCallback authorizeRequestCallback_ = nullptr;
    void* authorizeRequestContext_ = nullptr;
#if MODBUS_ENABLE_ON_WRITE
    WriteCallback writeCallback_ = nullptr;
    void* writeContext_ = nullptr;
#endif
    ServerStats stats_;
    ServerState state_;
    uint32_t lastRxFrames_ = 0;
    uint32_t lastPortErrors_ = 0;
    uint32_t lastOverrunErrors_ = 0;
    // A Server must be started explicitly.  Until begin() succeeds, task()
    // must not answer requests (audit MF-04).
    bool blocked_ = true;
};
}  // inline namespace MODBUS_ABI
}
