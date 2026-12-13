#pragma once
#include <stdint.h>
#include "../core/Frame.h"
namespace modbus {
/**
 * Polarity of the RS-485 driver-enable pin.  ActiveHigh is the MAX485 case
 * (DE driven high while transmitting); ActiveLow inverts both edges.
 */
enum class DePolarity : uint8_t { ActiveHigh, ActiveLow };

/**
 * Origin of one request, as much as the transport can prove.  For a TCP/TLS
 * server, address/port/connection identify the socket; for a TLS session the
 * application may set role after validating the peer certificate.  Serial
 * ports leave the structure zeroed and return false from peerInfo().
 */
struct PeerInfo {
    char address[16] = {0};  // dotted IPv4, empty when unknown
    uint16_t port = 0;
    uint8_t connection = 0;  // transport slot, stable for the life of a session
    bool secure = false;
    uint8_t role = 0;        // application-defined; 0 = unspecified
};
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
    /**
     * Return the next received frame, or nullptr.  The pointer is owned by the
     * port and stays unchanged until the next receive(); task() must not read
     * over a frame that has not been delivered (MF-31).  Services process it
     * in place, which avoids a 264-byte copy on AVR.
     */
    virtual Frame* receive() = 0;
    /**
     * Send one frame.  On a serial line, a broadcast (unit 0) must return only
     * after its last character has left the line, because the client's
     * turnaround delay starts then (Serial Line V1.02, 2.4.1).  Return false if
     * the frame did not go out complete.
     */
    virtual bool send(const Frame& frame) = 0;
    virtual bool usesTransactionIds() const { return false; }
    virtual bool connected() { return true; }
    virtual bool isSerialLine() const { return false; }
    virtual bool isAsciiLine() const { return false; }
    virtual void setAsciiDelimiter(uint8_t) {}
    /**
     * Configure the underlying UART (baud rate and frame format).  Returns
     * false when the port does not own a HardwareSerial, in which case the
     * sketch must call Serial.begin() itself.
     */
    virtual bool configureSerial(uint32_t, uint32_t) { return false; }
    /**
     * Fill PeerInfo for an opaque Frame::peer token.  Return false when the
     * transport cannot identify the origin (serial line, fake ports).
     */
    virtual bool peerInfo(uint32_t peer, PeerInfo& info) {
        (void)peer;
        (void)info;
        return false;
    }
    /** Drop bytes already buffered but not yet parsed; used before a new
     *  serial request so a late answer cannot satisfy the next one. */
    virtual void discardInput() {}
    virtual const PortStats& stats() const {
        static const PortStats empty;
        return empty;
    }
    virtual void resetStats() {}
};
}
