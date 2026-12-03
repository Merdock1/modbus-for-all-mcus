#pragma once
#include <stdint.h>
#include "../core/Frame.h"
#include "../core/Result.h"
#include "../transport/Port.h"
namespace modbus {
typedef unsigned long (*Clock)();
struct FileRecord {
    uint16_t file;
    uint16_t record;
    uint16_t count;
};
struct ClientStats {
    uint32_t requests = 0;
    uint32_t responses = 0;
    uint32_t timeouts = 0;
    uint32_t exceptions = 0;
    uint32_t badFrames = 0;
    uint32_t transportErrors = 0;
};
class Client {
  public:
    typedef void (*Callback)(void* context, Result result, const Frame& response);
    Client(Port& port, Clock clock, uint32_t timeoutMs = 1000);
    bool begin() { return port_.begin(); }
    /** Configure the UART (baud + SERIAL_xEy) and then begin(). */
    bool begin(uint32_t baud, uint8_t config) {
        return port_.configureSerial(baud, config) && port_.begin();
    }
    bool isSerialLine() const { return port_.isSerialLine(); }
    /** Default timeout for subsequent requests. */
    void setTimeout(uint32_t timeoutMs) { timeoutMs_ = timeoutMs; }
    /**
     * Timeout for the next request only (0 restores the default).  Useful for
     * a slow device behind a gateway without keeping a per-unit table.
     */
    void setNextTimeout(uint32_t timeoutMs) { nextTimeoutMs_ = timeoutMs; }
    uint16_t requestRaw(const Frame& request, Callback callback, void* context);
    bool readHolding(uint8_t unit, uint16_t address, uint16_t count, uint16_t* values,
                     Callback callback = nullptr, void* context = nullptr);
    bool readInputRegisters(uint8_t unit, uint16_t address, uint16_t count, uint16_t* values,
                            Callback callback = nullptr, void* context = nullptr);
    bool readDiscreteInputs(uint8_t unit, uint16_t address, uint16_t count, bool* values,
                            Callback callback = nullptr, void* context = nullptr);
    bool readCoils(uint8_t unit, uint16_t address, uint16_t count, bool* values,
                   Callback callback = nullptr, void* context = nullptr);
    bool writeCoil(uint8_t unit, uint16_t address, bool value,
                   Callback callback = nullptr, void* context = nullptr);
    bool writeCoils(uint8_t unit, uint16_t address, const bool* values, uint16_t count,
                    Callback callback = nullptr, void* context = nullptr);
    bool writeHolding(uint8_t unit, uint16_t address, const uint16_t* values, uint16_t count,
                      Callback callback = nullptr, void* context = nullptr);
    bool writeSingle(uint8_t unit, uint16_t address, uint16_t value,
                     Callback callback = nullptr, void* context = nullptr);
    bool maskWrite(uint8_t unit, uint16_t address, uint16_t andMask, uint16_t orMask,
                   Callback callback = nullptr, void* context = nullptr);
    bool readWriteHolding(uint8_t unit, uint16_t readAddress, uint16_t readCount,
                          uint16_t writeAddress, const uint16_t* writeValues, uint16_t writeCount,
                          uint16_t* readValues, Callback callback = nullptr, void* context = nullptr);
    bool readFileRecord(uint8_t unit, uint16_t file, uint16_t record, uint16_t count,
                        uint16_t* values, Callback callback = nullptr, void* context = nullptr);
    bool writeFileRecord(uint8_t unit, uint16_t file, uint16_t record, uint16_t count,
                         const uint16_t* values, Callback callback = nullptr, void* context = nullptr);
    bool readFileRecords(uint8_t unit, const FileRecord* records, uint8_t recordCount,
                         uint16_t* values, uint16_t totalWords,
                         Callback callback = nullptr, void* context = nullptr);
    bool writeFileRecords(uint8_t unit, const FileRecord* records, uint8_t recordCount,
                          const uint16_t* values, uint16_t totalWords,
                          Callback callback = nullptr, void* context = nullptr);
    bool readExceptionStatus(uint8_t unit, uint8_t* status,
                             Callback callback = nullptr, void* context = nullptr);
    bool diagnostics(uint8_t unit, uint16_t subfunction, uint16_t data, uint16_t* result,
                     Callback callback = nullptr, void* context = nullptr);
    bool readCommEventCounter(uint8_t unit, uint16_t* status, uint16_t* eventCount,
                              Callback callback = nullptr, void* context = nullptr);
    bool readCommEventLog(uint8_t unit, uint8_t* buffer, uint16_t capacity, uint16_t* length,
                          Callback callback = nullptr, void* context = nullptr);
    bool reportServerId(uint8_t unit, uint8_t* buffer, uint16_t capacity, uint16_t* length,
                        Callback callback = nullptr, void* context = nullptr);
    bool readFifo(uint8_t unit, uint16_t address, uint16_t* values, uint16_t capacity,
                  uint16_t* count, Callback callback = nullptr, void* context = nullptr);
    bool readDeviceId(uint8_t unit, uint8_t readCode, uint8_t objectId,
                      uint8_t* buffer, uint16_t capacity, uint16_t* length,
                      Callback callback = nullptr, void* context = nullptr);
    bool readDeviceIdAll(uint8_t unit, uint8_t readCode, uint8_t* buffer, uint16_t capacity,
                         uint16_t* length, Callback callback = nullptr, void* context = nullptr);
    bool sendOnly(const Frame& frame) { return port_.send(frame); }
    void task();
    const ClientStats& stats() const { return stats_; }
    Result lastError() const { return lastError_; }
    uint8_t lastException() const { return lastException_; }
    Exception lastExceptionCode() const { return toException(lastException_); }
    void resetStats() { stats_ = ClientStats(); lastError_ = Result::Ok; }
  private:
    enum class Op : uint8_t { Raw, ReadHolding, ReadInputRegs, ReadCoils, ReadDiscrete, WriteSingle, WriteCoil, WriteCoils, WriteRegs, MaskWrite, ReadWrite, ReadFile, WriteFile, ReadFileMulti, WriteFileMulti, ReadExceptionStatus, Diagnostics, CommEventCounter, CommEventLog, ReportServerId, ReadFifo, ReadDeviceId, ReadDeviceIdAll };
    struct Pending {
        // These are borrowed pointers owned by the application.  They must
        // remain valid until the callback runs or the request times out.
        bool used = false;
        bool transactional = false;
        uint16_t transactionId = 0;
        uint8_t unit = 0;
        uint32_t peer = 0;
        uint32_t started = 0;
        uint32_t timeoutMs = 0;
        Callback callback = nullptr;
        void* context = nullptr;
        Op op = Op::Raw;
        uint8_t function = 0;
        uint8_t echo[8] = {0};
        uint8_t echoLength = 0;
        uint16_t* words = nullptr;
        bool* bits = nullptr;
        uint8_t* bytes = nullptr;
        uint16_t bytesCapacity = 0;
        uint16_t* aux = nullptr;
        uint16_t* countOut = nullptr;
        const FileRecord* records = nullptr;
        uint8_t recordCount = 0;
        uint16_t deviceLength = 0;
        uint8_t deviceNext = 0;
        uint8_t deviceReadCode = 0;
        uint16_t count = 0;
    };
    uint16_t submit(Op op, Callback callback, void* context,
                    uint16_t* words = nullptr, bool* bits = nullptr, uint16_t count = 0,
                    uint8_t* bytes = nullptr, uint16_t bytesCapacity = 0,
                    uint16_t* aux = nullptr, uint16_t* countOut = nullptr,
                    const FileRecord* records = nullptr, uint8_t recordCount = 0);
    bool invalidArgument() {
        lastError_ = Result::InvalidArgument;
        return false;
    }
    Pending* match(const Frame& response);
    void complete(Pending& pending, Result result, const Frame& response);
    bool restartDevicePage(Pending& pending);
    Port& port_;
    Clock clock_;
    uint32_t timeoutMs_;
    uint32_t nextTimeoutMs_ = 0;
    uint16_t nextTransactionId_ = 1;
    Frame request_;
    Pending pending_[MODBUS_MAX_PENDING];
    ClientStats stats_;
    Result lastError_ = Result::Ok;
    uint8_t lastException_ = 0;
    uint32_t turnaroundUntil_ = 0;
};
}
