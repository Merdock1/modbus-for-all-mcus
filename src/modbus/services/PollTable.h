#pragma once
#include <stdint.h>
#include "../Config.h"
#include "../core/Result.h"
#include "Client.h"
namespace modbus {
/**
 * Periodic request table for a master: describe once what to read or write and
 * how often, then call task() from loop().  One transaction is in flight at a
 * time, lines are served round-robin, and every line keeps its own status, so
 * the sketch knows which data is fresh.  Nothing here blocks.
 *
 *   uint16_t sensors[9];
 *   table.readHolding(2, 0, 9, sensors, 200);   // every 200 ms
 *   ...
 *   table.task();
 *
 * The value arrays belong to the sketch and must outlive the table (globals or
 * statics), like every other Client buffer.
 */
class PollTable {
  public:
    explicit PollTable(Client& client);
    /**
     * Clock used to schedule the lines, normally the same function the Client
     * uses (millis on Arduino).  Host tests set it explicitly; when it is not
     * set the table treats "now" as 0 and only runs the first pass.
     */
    static void setClock(Clock clock);
    /**
     * Add one line.  `everyMs` 0 makes it on-demand: it runs only after
     * request(entry).  Writes to unit 0 (broadcast) are allowed and never wait
     * for an answer.  Returns the line index, or -1 when the table is full or
     * the arguments are invalid.
     */
    int8_t readHolding(uint8_t id, uint16_t address, uint16_t count,
                       uint16_t* values, uint16_t everyMs);
    int8_t readInputs(uint8_t id, uint16_t address, uint16_t count,
                      uint16_t* values, uint16_t everyMs);
    int8_t readCoils(uint8_t id, uint16_t address, uint16_t count,
                     bool* values, uint16_t everyMs);
    int8_t readDiscretes(uint8_t id, uint16_t address, uint16_t count,
                         bool* values, uint16_t everyMs);
    int8_t writeHolding(uint8_t id, uint16_t address, uint16_t count,
                        const uint16_t* values, uint16_t everyMs);
    int8_t writeCoils(uint8_t id, uint16_t address, uint16_t count,
                      const bool* values, uint16_t everyMs);
    /** Run this line as soon as the bus is free (on-demand lines). */
    bool request(int8_t entry);
    /** One non-blocking pass: completes the pending exchange, then starts one. */
    void task();
    /** True when the last exchange of this line succeeded. */
    bool ok(int8_t entry) const;
    /** Consecutive failures of this line (0 = healthy). */
    uint8_t fails(int8_t entry) const;
    /** Result of the last exchange of this line. */
    Result lastResult(int8_t entry) const;
    uint8_t lineCount() const { return used_; }
  private:
    enum class Op : uint8_t { ReadHolding, ReadInputs, ReadCoils, ReadDiscretes,
                              WriteHolding, WriteCoils };
    struct Line {
        uint32_t due = 0;
        void* values = nullptr;      // uint16_t* or bool*
        uint32_t everyMs = 0;
        uint16_t address = 0;
        uint16_t count = 0;
        uint8_t id = 0;
        uint8_t fails = 0;
        Result last = Result::Ok;
        Op op = Op::ReadHolding;
        bool done = false;
        bool onDemand = false;
        bool queued = false;
        bool broadcast = false;
    };
    int8_t add(Op op, uint8_t id, uint16_t address, uint16_t count, void* values,
               uint16_t everyMs);
    bool start(Line& line);
    bool startBroadcast(Line& line);
    void complete(Result result);
    static uint32_t now();
    static void onDone(void* context, Result result, const Frame& response);
    Client& client_;
    Line lines_[MODBUS_EASY_POLLS];
    uint8_t used_ = 0;
    uint8_t next_ = 0;
    int8_t current_ = -1;
    bool busy_ = false;
};
}
