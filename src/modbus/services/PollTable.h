#pragma once
#include <stdint.h>
#include "../Config.h"
#include "../core/Result.h"
#include "Client.h"
namespace modbus {
#if defined(ARDUINO)
/** Default scheduling clock of a PollTable: millis(). */
inline unsigned long pollClockMillis() { return millis(); }
#endif
/**
 * Periodic request table for a master: describe once what to read or write and
 * how often, then call task() from loop().  One transaction is in flight at a
 * time, lines are served round-robin, and every line keeps its own status, so
 * the sketch knows which data is fresh.  task() never waits for a reply; on
 * a serial line it returns once the frame has left the wire (see the timing
 * note in docs/API.md).
 *
 *   uint16_t sensors[9];
 *   table.readHolding(2, 0, 9, sensors, 200);   // every 200 ms
 *   ...
 *   table.task();
 *
 * The value arrays belong to the sketch and must outlive the table (globals or
 * statics), like every other Client buffer.
 */
// PollTable changes size with MODBUS_EASY_POLLS: see MODBUS_ABI in Config.h.
inline namespace MODBUS_ABI {
class PollTable {
  public:
    /**
     * `clock` schedules the lines; it is normally the same function the Client
     * uses.  On Arduino it defaults to millis(), so a table always has a clock
     * and no global state is shared between tables.  Host builds default to
     * "no clock" (only the first pass runs) and pass their own.
     */
#if defined(ARDUINO)
    explicit PollTable(Client& client, Clock clock = pollClockMillis);
#else
    explicit PollTable(Client& client, Clock clock = nullptr);
#endif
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
    /**
     * The application asks for this line now: it runs as soon as the bus is
     * free.  On an on-demand line that is its only turn; on a periodic line it
     * is one extra turn, and the period goes on from there.  Every request
     * gets an answer in ok() / lastResult(), as the client model of the
     * MODBUS Messaging Implementation Guide (V1.0b, 4.4.1, figure 11) asks:
     * each demand of the application becomes a request and a confirmation.
     * false only for a line that does not exist.
     */
    bool request(int8_t entry);
    /**
     * One pass: completes the pending exchange, then starts at most one new
     * one.  No waiting for replies; a serial frame is written inside the call.
     */
    void task();
    /**
     * True while this line has been requested or is on the wire, that is,
     * while its confirmation has not arrived yet.  After it goes false,
     * ok() and lastResult() describe that exchange.
     */
    bool pending(int8_t entry) const;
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
    // Line state flags, packed in one byte to keep each line small on AVR.
    enum : uint8_t { kDone = 0x01, kOnDemand = 0x02, kQueued = 0x04, kBroadcast = 0x08 };
    struct Line {
        uint32_t due = 0;
        void* values = nullptr;      // uint16_t* or bool*
        uint16_t everyMs = 0;        // period; the argument is 16 bits already
        uint16_t address = 0;
        uint16_t count = 0;
        uint8_t id = 0;
        uint8_t fails = 0;
        Result last = Result::Ok;
        Op op = Op::ReadHolding;
        uint8_t flags = 0;
        bool done() const { return (flags & kDone) != 0; }
        bool onDemand() const { return (flags & kOnDemand) != 0; }
        bool queued() const { return (flags & kQueued) != 0; }
        bool broadcast() const { return (flags & kBroadcast) != 0; }
    };
#if defined(__AVR__)
    // The easy polling layer must stay within 20 B per line on a 2 KB board.
    static_assert(sizeof(Line) <= 20, "PollTable::Line exceeds the 20-byte AVR budget");
#endif
    int8_t add(Op op, uint8_t id, uint16_t address, uint16_t count, void* values,
               uint16_t everyMs);
    bool start(Line& line);
    bool startBroadcast(Line& line);
    void complete(Result result);
    uint32_t now() const;
    static void onDone(void* context, Result result, const Frame& response);
    Client& client_;
    Clock clock_;
    Line lines_[MODBUS_EASY_POLLS];
    uint8_t used_ = 0;
    uint8_t next_ = 0;
    int8_t current_ = -1;
    bool busy_ = false;
};
}  // inline namespace MODBUS_ABI
}
