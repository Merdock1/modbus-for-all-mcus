#pragma once
#include <Arduino.h>
#include <stdint.h>
#if defined(ESP32)
  #include <WiFiClientSecure.h>
#elif defined(ESP8266)
  #include <WiFiClientSecureBearSSL.h>
  #include <WiFiServerSecureBearSSL.h>
#endif
#include "../core/Frame.h"
#include "Port.h"
#include "TcpPort.h"
namespace modbus {
/**
 * MBAP over a TLS client stream.  The secure client type is supplied by the
 * platform alias (WiFiClientSecure on ESP32, BearSSL::WiFiClientSecure on
 * ESP8266).  Certificate configuration is deliberately exposed through
 * client() so the application owns CA/key provisioning; this class never calls
 * setInsecure().
 */
template <class CLIENT>
class TlsClientPort : public Port {
  public:
    explicit TlsClientPort(uint32_t frameTimeoutMs = 1000) : frameTimeoutMs_(frameTimeoutMs) {}
    bool begin() override { return true; }
    CLIENT& client() { return client_; }
    /** Application-defined role (for example parsed from the certificate). */
    void setRole(uint8_t role) { role_ = role; }
    bool connect(const char* host, uint16_t port = 802) {
        if (!client_.connect(host, port)) return false;
        setNoDelayIfSupported(client_, 0);   // same reason as TcpClientPort: small frames
        peer_ = 1;
        peerPort_ = port;
        resetConnection();
        return true;
    }
    bool connect(IPAddress ip, uint16_t port = 802) {
        if (!client_.connect(ip, port)) return false;
        setNoDelayIfSupported(client_, 0);   // same reason as TcpClientPort: small frames
        peer_ = 1;
        peerPort_ = port;
        resetConnection();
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
        info.secure = true;
        info.role = role_;
        info.port = peerPort_;
        IPAddress ip;
        if (!peerIpOf(client_, ip, 0)) return false;
        formatPeerAddress(ip, info.address);
        return info.address[0] != 0;
    }
    const PortStats& stats() const override { return stats_; }
    void resetStats() override { stats_ = PortStats(); }
  private:
    void resetConnection() {
        state_ = 0;
        need_ = 0;
        hasPending_ = false;
        stats_ = PortStats();
        lastActivity_ = millis();
    }
    CLIENT client_;
    uint32_t peer_ = 1;
    uint16_t peerPort_ = 802;
    uint8_t role_ = 0;
    uint8_t header_[7] = {};
    uint8_t state_ = 0;
    uint16_t need_ = 0;
    uint32_t lastActivity_ = 0;
    uint32_t frameTimeoutMs_;
    Frame pending_;
    bool hasPending_ = false;
    PortStats stats_;
};
#if defined(ESP32)
using TlsClient = TlsClientPort<WiFiClientSecure>;
#elif defined(ESP8266)
using TlsClient = TlsClientPort<BearSSL::WiFiClientSecure>;
using TlsServer = TcpServerPort<BearSSL::WiFiServerSecure, BearSSL::WiFiClientSecure, true>;
#endif
}
