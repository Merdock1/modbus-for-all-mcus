#pragma once
#include <Arduino.h>
#include <stdint.h>
#if defined(ESP8266)
  #include <ESP8266WiFi.h>
#elif defined(ESP32)
  #include <WiFi.h>
#endif
#include "../core/Frame.h"
#include "Port.h"
namespace modbus {
template <class SERVER, class CLIENT>
class TcpServerPort : public Port {
  public:
    explicit TcpServerPort(uint16_t port, uint32_t frameTimeoutMs = 1000,
                           uint32_t idleTimeoutMs = 0)
        : server_(port), frameTimeoutMs_(frameTimeoutMs), idleTimeoutMs_(idleTimeoutMs) {}
    SERVER& server() { return server_; }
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
        }
        hasPending_ = false;
        stats_ = PortStats();
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) lastActivity_[i] = millis();
        return true;
    }
    void task() override {
        if (hasPending_) return;
        accept();
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
            if (!used_[i]) continue;
            if (!clients_[i].connected()) {
                drop(i, false);
                continue;
            }
            if (idleTimeoutMs_ && static_cast<uint32_t>(millis() - lastActivity_[i]) > idleTimeoutMs_) {
                ++stats_.timeouts;
                drop(i, false);
                continue;
            }
            if (state_[i] == 0) {
                if (clients_[i].available() < 7) continue;
                if (clients_[i].read(header_[i], 7) != 7) { drop(i, true); continue; }
                stats_.rxBytes += 7;
                const uint16_t protocol = readU16(header_[i] + 2);
                const uint16_t length = readU16(header_[i] + 4);
                if (protocol != 0 || length < 2 || length > (kMaxPdu + 1)) {
                    ++stats_.protocolErrors;
                    drop(i, false);
                    continue;
                }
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
                return;
            }
        }
    }
    bool receive(Frame& frame) override {
        if (!hasPending_) return false;
        frame = pending_;
        hasPending_ = false;
        return true;
    }
    bool send(const Frame& frame) override {
        if (frame.size < 1 || frame.size > kMaxPdu) return false;
        CLIENT* client = find(frame.peer);
        if (!client) return false;
        uint8_t header[7];
        writeU16(header, frame.transactionId);
        writeU16(header + 2, 0);
        writeU16(header + 4, static_cast<uint16_t>(frame.size + 1));
        header[6] = frame.unit;
        bool ok = client->write(header, 7) == 7;
        if (ok) ok = client->write(frame.pdu, frame.size) == frame.size;
        if (ok) {
            ++stats_.txFrames;
            stats_.txBytes += static_cast<uint32_t>(frame.size) + 7U;
        }
        return ok;
    }
    bool usesTransactionIds() const override { return true; }
    bool connected() override { return true; }
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
  private:
    void accept() {
        for (;;) {
            CLIENT incoming = server_.accept();
            if (!incoming) return;
            int8_t slot = -1;
            for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
                if (!clients_[i]) { slot = static_cast<int8_t>(i); break; }
            }
            if (slot < 0) {
                // close the oldest idle connection and reuse its slot
                uint8_t oldest = 0;
                uint32_t oldestActivity = lastActivity_[0];
                for (uint8_t i = 1; i < kMaxTcpClients; ++i) {
                    if (lastActivity_[i] < oldestActivity) {
                        oldestActivity = lastActivity_[i];
                        oldest = i;
                    }
                }
                drop(oldest, false);
                slot = static_cast<int8_t>(oldest);
            }
            clients_[slot] = incoming;
            used_[slot] = true;
            state_[slot] = 0;
            need_[slot] = 0;
            ++generation_[slot];
            if (generation_[slot] == 0) generation_[slot] = 1;
            lastActivity_[slot] = millis();
        }
    }
    CLIENT* find(uint32_t peer) {
        if (peer != 0) {
            const uint8_t slot = static_cast<uint8_t>(peer & 0xFFU);
            const uint16_t generation = static_cast<uint16_t>(peer >> 8);
            if (slot < kMaxTcpClients && used_[slot] && clients_[slot].connected() &&
                generation_[slot] == generation) {
                return &clients_[slot];
            }
            return nullptr;
        }
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
            if (used_[i] && clients_[i].connected()) return &clients_[i];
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
    uint16_t need_[kMaxTcpClients] = {};
    uint32_t lastActivity_[kMaxTcpClients] = {};
    uint16_t generation_[kMaxTcpClients] = {};
    uint32_t frameTimeoutMs_;
    uint32_t idleTimeoutMs_;
    Frame pending_;
    bool hasPending_ = false;
    PortStats stats_;
};
template <class CLIENT>
class TcpClientPort : public Port {
  public:
    explicit TcpClientPort(uint32_t frameTimeoutMs = 1000) : frameTimeoutMs_(frameTimeoutMs) {}
    bool begin() override { return true; }
    bool connect(IPAddress ip, uint16_t port) {
        if (!client_.connect(ip, port)) return false;
        peer_ = static_cast<uint32_t>(ip);
        state_ = 0;
        need_ = 0;
        hasPending_ = false;
        stats_ = PortStats();
        lastActivity_ = millis();
        return true;
    }
    bool connected() override { return client_.connected(); }
    void disconnect() { client_.stop(); }
    void task() override {
        if (!client_.connected() || hasPending_) return;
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
    bool receive(Frame& frame) override {
        if (!hasPending_) return false;
        frame = pending_;
        hasPending_ = false;
        return true;
    }
    bool send(const Frame& frame) override {
        if (!client_.connected() || frame.size < 1 || frame.size > kMaxPdu) return false;
        uint8_t header[7];
        writeU16(header, frame.transactionId);
        writeU16(header + 2, 0);
        writeU16(header + 4, static_cast<uint16_t>(frame.size + 1));
        header[6] = frame.unit;
        bool ok = client_.write(header, 7) == 7;
        if (ok) ok = client_.write(frame.pdu, frame.size) == frame.size;
        if (ok) {
            ++stats_.txFrames;
            stats_.txBytes += static_cast<uint32_t>(frame.size) + 7U;
        }
        return ok;
    }
    bool usesTransactionIds() const override { return true; }
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
  private:
    CLIENT client_;
    uint32_t peer_ = 0;
    uint8_t header_[7] = {};
    uint8_t state_ = 0;
    uint16_t need_ = 0;
    uint32_t lastActivity_ = 0;
    uint32_t frameTimeoutMs_;
    uint32_t idleTimeoutMs_;
    Frame pending_;
    bool hasPending_ = false;
    PortStats stats_;
};
#if defined(ESP8266) || defined(ESP32)
#if defined(ESP8266)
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
