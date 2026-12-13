#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <errno.h>
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ESP32)
  #include <WiFi.h>
#endif
#if defined(ESP32)
  #include <lwip/sockets.h>   // SO_KEEPALIVE, TCP_KEEPIDLE, TCP_KEEPINTVL, TCP_KEEPCNT
#endif
#include "../core/Frame.h"
#include "Port.h"
namespace modbus {
// Turn Nagle off when the client type offers it, and do nothing when it does not.
//
// Without this, a request/response pair can sit for tens of milliseconds: Nagle
// holds the small response until the previous segment is acknowledged, and the peer
// delays that ACK.  Measured on an ESP8266 serving Modbus TCP over WiFi, one
// connection, 100 requests: median latency 50.1 ms with Nagle on.  The audit left
// this as item B, "measure setNoDelay", so it is measured here rather than assumed.
//
// Detection is compile-time so the host tests and any client without the method
// keep compiling unchanged.
template <typename T>
inline auto setNoDelayIfSupported(T& client, int) -> decltype(client.setNoDelay(true), void()) {
    client.setNoDelay(true);
}
template <typename T>
inline void setNoDelayIfSupported(T&, long) {}

// Turn TCP keep-alive on when the client type offers it.
//
// MODBUS Messaging on TCP/IP Implementation Guide V1.0b, 4.3.2, SO-KEEPALIVE:
// "It is recommended to enable the KEEPALIVE option on both client and server
// connection in order to poll the other end to know if the distant has either
// crashed and is down or crashed and rebooted."  Without it a peer that loses
// power keeps its slot for ever: nothing is ever sent on an idle connection, so
// nothing fails.
//
// The same section gives the usual figures, used here as defaults: two hours
// idle before the first probe, a probe every 75 seconds, eight probes.  It also
// warns that a short timer wastes bandwidth and can drop good connections during
// a transient failure, so shorten them only on purpose (setKeepAlive()).
//
// Detection is compile-time, as for Nagle: a client type without the calls, and
// the host tests, compile unchanged and simply get no keep-alive.
struct TcpKeepAlive {
    uint16_t idleSeconds = 7200;      // 0 turns keep-alive off
    uint16_t intervalSeconds = 75;
    uint8_t probes = 8;
};
// ESP8266 core: WiFiClient::keepAlive(idle, interval, count).
template <typename T>
inline auto setKeepAliveIfSupported(T& client, const TcpKeepAlive& k, int)
    -> decltype(client.keepAlive(k.idleSeconds, k.intervalSeconds, k.probes), void()) {
    if (k.idleSeconds) client.keepAlive(k.idleSeconds, k.intervalSeconds, k.probes);
}
#if defined(ESP32)
// ESP32 core: the socket options themselves.
template <typename T>
inline auto setKeepAliveIfSupported(T& client, const TcpKeepAlive& k, long)
    -> decltype(client.setSocketOption(0, static_cast<char*>(nullptr), static_cast<size_t>(0)),
                client.setOption(0, static_cast<int*>(nullptr)), void()) {
    if (!k.idleSeconds) return;
    int on = 1;
    client.setSocketOption(SO_KEEPALIVE, reinterpret_cast<char*>(&on), sizeof(on));
    int value = k.idleSeconds;
    client.setOption(TCP_KEEPIDLE, &value);
    value = k.intervalSeconds;
    client.setOption(TCP_KEEPINTVL, &value);
    value = k.probes;
    client.setOption(TCP_KEEPCNT, &value);
}
#endif
template <typename T>
inline void setKeepAliveIfSupported(T&, const TcpKeepAlive&, ...) {}
inline void formatPeerAddress(IPAddress ip, char* out) {
    uint8_t pos = 0;
    for (uint8_t i = 0; i < 4; ++i) {
        if (i) out[pos++] = '.';
        // IPAddress stores octets in network order; operator[] is portable
        // across AVR/ESP32/ESP8266/STM32 (operator uint32_t() is little-endian
        // on the AVR union and would reverse the address).
        const uint8_t value = ip[i];
        if (value >= 100) out[pos++] = static_cast<char>('0' + value / 100);
        if (value >= 10) out[pos++] = static_cast<char>('0' + (value / 10) % 10);
        out[pos++] = static_cast<char>('0' + value % 10);
    }
    out[pos] = 0;
}
template <class CLIENT>
inline auto peerPortOf(const CLIENT& client, int) -> decltype(client.remotePort()) {
    return client.remotePort();
}
template <class CLIENT>
inline uint16_t peerPortOf(const CLIENT&, long) {
    return 0;
}
template <class CLIENT>
inline auto peerIpOf(const CLIENT& client, IPAddress& out, int)
    -> decltype(client.remoteIP(), bool()) {
    out = client.remoteIP();
    return true;
}
template <class CLIENT>
inline bool peerIpOf(const CLIENT&, IPAddress&, long) {
    return false;
}
// Asks a client whether its connection is still open, without inheriting an error
// that belongs to somebody else.
//
// On Arduino-ESP32, connected() does a zero-length recv() and then reads errno.
// When that recv() returns 0 it does not set errno, so the value read is whatever
// the last failed socket call left there: after another connection was reset,
// every healthy connection could be reported as closed.  Seen on an ESP32-S3:
// once a burst of connections ended in resets, new connections were accepted,
// their request was read, and the answer was never sent.  Clearing errno first
// makes the question about this socket only; a real close still sets it.
template <typename CLIENT>
inline bool stillConnected(CLIENT& client) {
    errno = 0;
    return client.connected();
}
// Writes one Modbus/TCP ADU: the 7-byte MBAP header and the PDU.
//
// Both go out in ONE write() so they travel in one TCP segment.  With Nagle off
// (see setNoDelayIfSupported) two writes are two segments, and a simple client
// that calls recv() once sees only the header and takes the answer for
// incomplete.  Measured on an ESP32-S3: the answer to FC03 arrived as 7 bytes
// and then the rest.  A stream is allowed to split data anywhere, so a correct
// client must loop until it has the length announced in the header; this just
// stops the library from splitting where it does not have to.
//
// The copy needs 7 + PDU bytes of stack (260 at most).  A board with 2 KB of RAM
// keeps the two writes: there the stack matters more than the segment count.
template <typename CLIENT>
inline bool writeTcpAdu(CLIENT& client, const Frame& frame) {
#if MODBUS_SMALL_RAM
    uint8_t header[7];
    writeU16(header, frame.transactionId);
    writeU16(header + 2, 0);
    writeU16(header + 4, static_cast<uint16_t>(frame.size + 1));
    header[6] = frame.unit;
    if (client.write(header, 7) != 7) return false;
    return client.write(frame.pdu, frame.size) == frame.size;
#else
    uint8_t adu[7 + kMaxPdu];
    writeU16(adu, frame.transactionId);
    writeU16(adu + 2, 0);
    writeU16(adu + 4, static_cast<uint16_t>(frame.size + 1));
    adu[6] = frame.unit;
    memcpy(adu + 7, frame.pdu, frame.size);
    const size_t total = static_cast<size_t>(frame.size) + 7U;
    return client.write(adu, total) == total;
#endif
}

template <class SERVER, class CLIENT, bool SECURE = false>
class TcpServerPort : public Port {
  public:
    explicit TcpServerPort(uint16_t port, uint32_t frameTimeoutMs = 1000,
                           uint32_t idleTimeoutMs = 0, uint32_t evictIdleMs = 0)
        : server_(port), frameTimeoutMs_(frameTimeoutMs), idleTimeoutMs_(idleTimeoutMs),
          evictIdleMs_(evictIdleMs) {}
    /**
     * What happens when every slot is taken and one more client connects.
     *
     * The MODBUS Messaging on TCP/IP Implementation Guide (V1.0b, section 4.2.1)
     * says: "If the number of client and server connections is greater than the
     * number of authorized connections the oldest unused connection is closed."
     * That is the default here: the connection that has been silent the longest
     * and is not in the middle of a request gives its slot to the new one.
     *
     * `ms` is how long a connection must have been silent to count as unused.
     * 0, the default, means any connection that is not mid-request.  A larger
     * value protects slow pollers: with 30000, a client that asked something in
     * the last 30 s keeps its slot and the new connection is refused instead.
     * kNeverEvict refuses every extra connection.
     */
    void setEvictIdleMs(uint32_t ms) { evictIdleMs_ = ms; }
    static constexpr uint32_t kNeverEvict = 0xFFFFFFFFUL;
    /**
     * TCP keep-alive for the connections accepted from now on.  The defaults are
     * the figures of the Messaging Implementation Guide (two hours, 75 s, eight
     * probes); idleSeconds = 0 turns it off.  See setKeepAliveIfSupported().
     */
    void setKeepAlive(uint16_t idleSeconds, uint16_t intervalSeconds = 75, uint8_t probes = 8) {
        keepAlive_.idleSeconds = idleSeconds;
        keepAlive_.intervalSeconds = intervalSeconds;
        keepAlive_.probes = probes;
    }
    /**
     * Connections this server saw closed without the library asking for it.  A
     * close arriving while bytes are still pending was the A9-2 defect; this
     * counter is how the next case is diagnosed instead of guessed.  It lives
     * here and not in PortStats because only a TCP server has connections, and
     * on an ATmega328P every byte of the serial servers counts (audit A10-1).
     */
    uint32_t disconnects() const { return disconnects_; }
    /** Connections closed by this server to make room for a new one. */
    uint32_t evictions() const { return evictions_; }
    SERVER& server() { return server_; }
    typedef void (*AcceptCallback)(void* context, uint8_t slot, CLIENT& client);
    /** Called after a connection occupies a slot, before any frame is served. */
    void onAccept(AcceptCallback callback, void* context = nullptr) {
        acceptCallback_ = callback;
        acceptContext_ = context;
    }
    /** Set the application role used by PeerInfo for one connection slot. */
    void setPeerRole(uint8_t slot, uint8_t role) {
        if (slot < kMaxTcpClients) roles_[slot] = role;
    }
    CLIENT* clientAt(uint8_t slot) {
        return (slot < kMaxTcpClients && used_[slot]) ? &clients_[slot] : nullptr;
    }
    ~TcpServerPort() override = default;
    bool begin() override {
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
            if (used_[i]) clients_[i].stop();
            used_[i] = false;
        }
        server_.begin();
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
            state_[i] = 0;
            need_[i] = 0;
            generation_[i] = 0;
            roles_[i] = 0;
        }
        hasPending_ = false;
        nextSlot_ = 0;
        stats_ = PortStats();
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) lastActivity_[i] = millis();
        return true;
    }
    void task() override {
        if (hasPending_) return;
        accept();
        for (uint8_t n = 0; n < kMaxTcpClients; ++n) {
            const uint8_t i = static_cast<uint8_t>((nextSlot_ + n) % kMaxTcpClients);
            if (!used_[i]) continue;
            // Ask connected() only when the next piece (header or PDU) is not
            // complete yet: data that already arrived is served first.  On
            // Arduino-ESP32 connected() consults errno after a zero-length
            // recv(), and a recv() that returns data does not clear errno, so a
            // socket with pending bytes can be reported as closed because of an
            // error that belongs to another connection.  Audit A9-2.
            const int wanted = (state_[i] != 1) ? 7 : static_cast<int>(need_[i]);
            if (clients_[i].available() < wanted && !stillConnected(clients_[i])) {
                ++disconnects_;   // a close nobody in the library asked for
                drop(i, false);
                continue;
            }
            if (idleTimeoutMs_ &&
                static_cast<int32_t>(millis() - lastActivity_[i]) > static_cast<int32_t>(idleTimeoutMs_)) {
                ++stats_.timeouts;
                drop(i, false);
                continue;
            }
            if (state_[i] != 1) {
                // state 0: nothing of the next request has arrived yet.
                // state 2: the MBAP header (7 bytes) has started and is not
                //          complete.  It gets the same deadline as a PDU: a
                //          client that sends 4 bytes and goes away must not
                //          keep one of the few slots forever.  On Arduino-ESP32
                //          connected() cannot see that close while unread bytes
                //          are pending, so only the clock can free the slot.
                const int have = clients_[i].available();
                if (have < 7) {
                    if (have > 0) {
                        if (state_[i] == 0) {
                            state_[i] = 2;
                            lastActivity_[i] = millis();
                        } else if (static_cast<uint32_t>(millis() - lastActivity_[i]) > frameTimeoutMs_) {
                            ++stats_.timeouts;
                            drop(i, false);
                        }
                    }
                    continue;
                }
                if (clients_[i].read(header_[i], 7) != 7) { drop(i, true); continue; }
                stats_.rxBytes += 7;
                const uint16_t protocol = readU16(header_[i] + 2);
                const uint16_t length = readU16(header_[i] + 4);
                if (length < 2 || length > (kMaxPdu + 1)) {
                    // The length cannot be trusted, so the next message cannot be
                    // found in the stream: the connection is closed.
                    ++stats_.protocolErrors;
                    drop(i, false);
                    continue;
                }
                // Protocol Identifier other than 0: "the indication is simply
                // discarded" (Messaging Implementation Guide V1.0b, 4.4.2.2,
                // MODBUS PDU Checking).  The length is valid, so the message is
                // read to its end and dropped, and the connection stays up.
                skip_[i] = (protocol != 0);
                if (skip_[i]) ++stats_.protocolErrors;
                need_[i] = static_cast<uint16_t>(length - 1);
                state_[i] = 1;
                lastActivity_[i] = millis();
            }
            if (state_[i] == 1) {
                if (clients_[i].available() < need_[i]) {
                    if (static_cast<uint32_t>(millis() - lastActivity_[i]) > frameTimeoutMs_) {
                        ++stats_.timeouts;
                        drop(i, false);
                    }
                    continue;
                }
                if (clients_[i].read(pending_.pdu, need_[i]) != need_[i]) { drop(i, true); continue; }
                stats_.rxBytes += need_[i];
                if (skip_[i]) {            // not MODBUS: read and forgotten
                    skip_[i] = false;
                    state_[i] = 0;
                    lastActivity_[i] = millis();
                    continue;
                }
                ++stats_.rxFrames;
                lastActivity_[i] = millis();
                pending_.unit = header_[i][6];
                pending_.transactionId = readU16(header_[i]);
                pending_.peer = (static_cast<uint32_t>(generation_[i]) << 8) | i;
                pending_.size = need_[i];
                pending_.broadcast = false;
                pending_.response = false;
                state_[i] = 0;
                hasPending_ = true;
                nextSlot_ = static_cast<uint8_t>((i + 1U) % kMaxTcpClients);
                return;
            }
        }
    }
    Frame* receive() override {
        if (!hasPending_) return nullptr;
        hasPending_ = false;
        return &pending_;
    }
    bool send(const Frame& frame) override {
        if (frame.size < 1 || frame.size > kMaxPdu) return false;
        CLIENT* client = find(frame.peer);
        if (!client) return false;
        const uint8_t slot = static_cast<uint8_t>(frame.peer & 0xFFU);
        const bool ok = writeTcpAdu(*client, frame);
        if (ok) {
            lastActivity_[slot] = millis();   // an answered client is a client in use
            ++stats_.txFrames;
            stats_.txBytes += static_cast<uint32_t>(frame.size) + 7U;
        } else {
            // A partial MBAP/PDU cannot be resumed: the stream is desynced.
            ++stats_.protocolErrors;
            drop(slot, false);
        }
        return ok;
    }
    bool usesTransactionIds() const override { return true; }
    bool connected() override { return true; }
    bool peerInfo(uint32_t peer, PeerInfo& info) override {
        if (peer == 0) return false;
        const uint8_t slot = static_cast<uint8_t>(peer & 0xFFU);
        const uint16_t generation = static_cast<uint16_t>(peer >> 8);
        if (slot >= kMaxTcpClients || !used_[slot] || generation_[slot] != generation) return false;
        info.connection = slot;
        info.secure = SECURE;
        info.role = roles_[slot];
        info.port = peerPortOf(clients_[slot], 0);
        formatPeerAddress(clients_[slot].remoteIP(), info.address);
        return info.address[0] != 0;
    }
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
  private:
    void accept() {
        // Bound the work per task(): a burst of connections must not keep the
        // sketch inside accept() (watchdog reset on ESP8266/ESP32).
        for (uint8_t accepted = 0; accepted < kMaxTcpClients; ++accepted) {
            CLIENT incoming = server_.accept();
            // Not "if (!incoming)": on ESP32 that is connected() again, and with
            // a stale errno a connection that has just been accepted looked
            // closed, was thrown away and its client received a reset.
            if (!stillConnected(incoming)) return;
            int8_t slot = -1;
            // A slot is free when the library says so (used_), never because the
            // client object looks closed: taking the slot of a connection that
            // only looked closed would cut a live client without counting it.
            for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
                if (!used_[i]) { slot = static_cast<int8_t>(i); break; }
            }
            if (slot < 0) {
                // No free slot: first collect one whose client already left and
                // has nothing more to say.  That is a close, not an eviction.
                for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
                    if (clients_[i].available() == 0 && !stillConnected(clients_[i])) {
                        ++disconnects_;
                        drop(i, false);
                        slot = static_cast<int8_t>(i);
                        break;
                    }
                }
            }
            if (slot < 0) {
                // Every slot is busy: close the oldest unused connection, as the
                // Messaging Implementation Guide recommends (see setEvictIdleMs).
                // "Unused" = not in the middle of a request (state 0) and silent
                // for at least evictIdleMs_.  When no connection qualifies, the
                // new one is refused and counted.
                int8_t oldest = -1;
                uint32_t oldestAge = 0;
                const uint32_t now = millis();
                for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
                    if (state_[i] != 0) continue;
                    const uint32_t age = static_cast<uint32_t>(now - lastActivity_[i]);
                    if (oldest < 0 || age > oldestAge) {
                        oldestAge = age;
                        oldest = static_cast<int8_t>(i);
                    }
                }
                if (oldest < 0 || evictIdleMs_ == kNeverEvict || oldestAge < evictIdleMs_) {
                    ++stats_.overrunErrors;  // nothing unused to give up: refused
                    incoming.stop();
                    return;
                }
                ++evictions_;
                drop(static_cast<uint8_t>(oldest), false);
                slot = oldest;
            }
            setNoDelayIfSupported(incoming, 0);
            setKeepAliveIfSupported(incoming, keepAlive_, 0);
            clients_[slot] = incoming;
            used_[slot] = true;
            state_[slot] = 0;
            need_[slot] = 0;
            ++generation_[slot];
            if (generation_[slot] == 0) generation_[slot] = 1;
            roles_[slot] = 0;
            lastActivity_[slot] = millis();
            if (acceptCallback_) acceptCallback_(acceptContext_, slot, clients_[slot]);
        }
    }
    CLIENT* find(uint32_t peer) {
        if (peer == 0) return nullptr;  // no implicit "first connected client"
        const uint8_t slot = static_cast<uint8_t>(peer & 0xFFU);
        const uint16_t generation = static_cast<uint16_t>(peer >> 8);
        if (slot < kMaxTcpClients && used_[slot] && stillConnected(clients_[slot]) &&
            generation_[slot] == generation) {
            return &clients_[slot];
        }
        return nullptr;
    }
    void drop(uint8_t slot, bool framingError) {
        if (!used_[slot]) return;
        if (framingError) ++stats_.framingErrors;
        clients_[slot].stop();
        used_[slot] = false;
        state_[slot] = 0;
        need_[slot] = 0;
    }
    SERVER server_;
    CLIENT clients_[kMaxTcpClients];
    bool used_[kMaxTcpClients] = {};
    uint8_t header_[kMaxTcpClients][7] = {};
    uint8_t state_[kMaxTcpClients] = {};
    bool skip_[kMaxTcpClients] = {};
    uint8_t nextSlot_ = 0;
    uint16_t need_[kMaxTcpClients] = {};
    uint32_t lastActivity_[kMaxTcpClients] = {};
    uint16_t generation_[kMaxTcpClients] = {};
    uint8_t roles_[kMaxTcpClients] = {};
    AcceptCallback acceptCallback_ = nullptr;
    void* acceptContext_ = nullptr;
    uint32_t frameTimeoutMs_;
    uint32_t idleTimeoutMs_;
    uint32_t evictIdleMs_;
    uint32_t disconnects_ = 0;
    uint32_t evictions_ = 0;
    TcpKeepAlive keepAlive_;
    Frame pending_;
    bool hasPending_ = false;
    PortStats stats_;
};
template <class CLIENT>
class TcpClientPort : public Port {
  public:
    explicit TcpClientPort(uint32_t frameTimeoutMs = 1000) : frameTimeoutMs_(frameTimeoutMs) {}
    /** TCP keep-alive for the next connect(); same meaning as in TcpServerPort. */
    void setKeepAlive(uint16_t idleSeconds, uint16_t intervalSeconds = 75, uint8_t probes = 8) {
        keepAlive_.idleSeconds = idleSeconds;
        keepAlive_.intervalSeconds = intervalSeconds;
        keepAlive_.probes = probes;
    }
    bool begin() override { return true; }
    bool connect(IPAddress ip, uint16_t port) {
        if (!client_.connect(ip, port)) return false;
        // The client sends small requests too: with Nagle on, a request can sit until
        // the previous segment is acknowledged.  The server side had this already;
        // leaving it out here measured about 300 ms per transaction on an ESP32-S3
        // talking to a gateway, against 36 ms from a PC on the same link.
        setNoDelayIfSupported(client_, 0);
        setKeepAliveIfSupported(client_, keepAlive_, 0);
        peer_ = static_cast<uint32_t>(ip);
        peerIp_ = ip;
        peerPort_ = port;
        state_ = 0;
        need_ = 0;
        hasPending_ = false;
        stats_ = PortStats();
        lastActivity_ = millis();
        return true;
    }
    bool connected() override { return stillConnected(client_); }
    void disconnect() { client_.stop(); }
    void task() override {
        if (hasPending_) return;
        if (client_.available() == 0 && !stillConnected(client_)) return;
        if (state_ == 0) {
            if (client_.available() < 7) return;
            if (client_.read(header_, 7) != 7) { client_.stop(); ++stats_.framingErrors; return; }
            stats_.rxBytes += 7;
            const uint16_t protocol = readU16(header_ + 2);
            const uint16_t length = readU16(header_ + 4);
            if (protocol != 0 || length < 2 || length > (kMaxPdu + 1)) {
                ++stats_.protocolErrors;
                client_.stop();
                return;
            }
            need_ = static_cast<uint16_t>(length - 1);
            state_ = 1;
            lastActivity_ = millis();
        }
        if (state_ == 1) {
            if (client_.available() < need_) {
                if (static_cast<uint32_t>(millis() - lastActivity_) > frameTimeoutMs_) {
                    ++stats_.timeouts;
                    client_.stop();
                }
                return;
            }
            if (client_.read(pending_.pdu, need_) != need_) {
                ++stats_.framingErrors;
                client_.stop();
                return;
            }
            stats_.rxBytes += need_;
            ++stats_.rxFrames;
            lastActivity_ = millis();
            pending_.unit = header_[6];
            pending_.transactionId = readU16(header_);
            pending_.peer = peer_;
            pending_.size = need_;
            pending_.broadcast = false;
            pending_.response = true;
            state_ = 0;
            hasPending_ = true;
        }
    }
    Frame* receive() override {
        if (!hasPending_) return nullptr;
        hasPending_ = false;
        return &pending_;
    }
    bool send(const Frame& frame) override {
        if (!stillConnected(client_) || frame.size < 1 || frame.size > kMaxPdu) return false;
        const bool ok = writeTcpAdu(client_, frame);
        if (ok) {
            ++stats_.txFrames;
            stats_.txBytes += static_cast<uint32_t>(frame.size) + 7U;
        } else {
            ++stats_.protocolErrors;
            client_.stop();
        }
        return ok;
    }
    bool usesTransactionIds() const override { return true; }
    bool peerInfo(uint32_t, PeerInfo& info) override {
        if (!client_.connected()) return false;
        info.connection = 0;
        info.secure = false;
        info.role = 0;
        info.port = peerPort_;
        formatPeerAddress(peerIp_, info.address);
        return info.address[0] != 0;
    }
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
  private:
    CLIENT client_;
    uint32_t peer_ = 0;
    IPAddress peerIp_;
    uint16_t peerPort_ = 0;
    uint8_t header_[7] = {};
    uint8_t state_ = 0;
    uint16_t need_ = 0;
    uint32_t lastActivity_ = 0;
    uint32_t frameTimeoutMs_;
    TcpKeepAlive keepAlive_;
    Frame pending_;
    bool hasPending_ = false;
    PortStats stats_;
};
#if defined(ESP8266) || defined(ESP32)
#if defined(ESP8266) && !(defined(ARDUINO_ESP8266_MAJOR) && ARDUINO_ESP8266_MAJOR >= 3)
// ESP8266 core 2.x has no WiFiServer::accept(); core 3.x has it and marks
// available() deprecated, so the wrapper is only for the old core.
class TcpServerSocket : public WiFiServer {
  public:
    explicit TcpServerSocket(uint16_t port) : WiFiServer(port) {}
    WiFiClient accept() { return available(); }
};
using TcpServer = TcpServerPort<TcpServerSocket, WiFiClient>;
#else
using TcpServer = TcpServerPort<WiFiServer, WiFiClient>;
#endif
using TcpClient = TcpClientPort<WiFiClient>;
#endif
}
