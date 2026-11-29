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
    explicit TcpServerPort(uint16_t port) : server_(port) {}
    ~TcpServerPort() override {
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) delete clients_[i];
    }
    bool begin() override {
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
            delete clients_[i];
            clients_[i] = nullptr;
        }
        server_.begin();
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
            state_[i] = 0;
            need_[i] = 0;
        }
        hasPending_ = false;
        return true;
    }
    void task() override {
        if (hasPending_) return;
        accept();
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
            if (!clients_[i]) continue;
            if (!clients_[i]->connected()) {
                clients_[i]->stop();
                delete clients_[i];
                clients_[i] = nullptr;
                continue;
            }
            if (state_[i] == 0) {
                if (clients_[i]->available() < 7) continue;
                if (clients_[i]->read(header_[i], 7) != 7) { drop(i); continue; }
                const uint16_t protocol = readU16(header_[i] + 2);
                const uint16_t length = readU16(header_[i] + 4);
                if (protocol != 0 || length < 2 || length > (kMaxPdu + 1)) { drop(i); continue; }
                need_[i] = static_cast<uint16_t>(length - 1);
                state_[i] = 1;
            }
            if (state_[i] == 1) {
                if (clients_[i]->available() < need_[i]) continue;
                if (clients_[i]->read(pending_.pdu, need_[i]) != need_[i]) { drop(i); continue; }
                pending_.unit = header_[i][6];
                pending_.transactionId = readU16(header_[i]);
                pending_.peer = static_cast<uint32_t>(clients_[i]->remoteIP());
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
        return ok;
    }
    bool usesTransactionIds() const override { return true; }
  private:
    void accept() {
        for (;;) {
            CLIENT incoming = server_.accept();
            if (!incoming) return;
            int8_t slot = -1;
            for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
                if (!clients_[i]) { slot = static_cast<int8_t>(i); break; }
            }
            if (slot < 0) { incoming.stop(); return; }
            CLIENT* client = new CLIENT(incoming);
            if (!client) { incoming.stop(); return; }
            clients_[slot] = client;
            state_[slot] = 0;
            need_[slot] = 0;
        }
    }
    CLIENT* find(uint32_t peer) {
        for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
            if (!clients_[i] || !clients_[i]->connected()) continue;
            if (peer == 0 || static_cast<uint32_t>(clients_[i]->remoteIP()) == peer) return clients_[i];
        }
        return nullptr;
    }
    void drop(uint8_t slot) {
        if (!clients_[slot]) return;
        clients_[slot]->stop();
        delete clients_[slot];
        clients_[slot] = nullptr;
        state_[slot] = 0;
        need_[slot] = 0;
    }
    SERVER server_;
    CLIENT* clients_[kMaxTcpClients] = {};
    uint8_t header_[kMaxTcpClients][7] = {};
    uint8_t state_[kMaxTcpClients] = {};
    uint16_t need_[kMaxTcpClients] = {};
    Frame pending_;
    bool hasPending_ = false;
};
template <class CLIENT>
class TcpClientPort : public Port {
  public:
    TcpClientPort() = default;
    bool begin() override { return true; }
    bool connect(IPAddress ip, uint16_t port) {
        if (!client_.connect(ip, port)) return false;
        peer_ = static_cast<uint32_t>(ip);
        state_ = 0;
        need_ = 0;
        hasPending_ = false;
        return true;
    }
    bool connected() const { return client_.connected(); }
    void disconnect() { client_.stop(); }
    void task() override {
        if (!client_.connected() || hasPending_) return;
        if (state_ == 0) {
            if (client_.available() < 7) return;
            if (client_.read(header_, 7) != 7) { client_.stop(); return; }
            const uint16_t protocol = readU16(header_ + 2);
            const uint16_t length = readU16(header_ + 4);
            if (protocol != 0 || length < 2 || length > (kMaxPdu + 1)) { client_.stop(); return; }
            need_ = static_cast<uint16_t>(length - 1);
            state_ = 1;
        }
        if (state_ == 1) {
            if (client_.available() < need_) return;
            if (client_.read(pending_.pdu, need_) != need_) { client_.stop(); return; }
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
        return ok;
    }
    bool usesTransactionIds() const override { return true; }
  private:
    CLIENT client_;
    uint32_t peer_ = 0;
    uint8_t header_[7] = {};
    uint8_t state_ = 0;
    uint16_t need_ = 0;
    Frame pending_;
    bool hasPending_ = false;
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
