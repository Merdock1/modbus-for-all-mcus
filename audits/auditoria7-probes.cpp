// Sondas de la evaluacion del informe externo "Gemini" (2026-12-03), sobre el
// codigo posterior a 5.0.0-beta.2 con PollTable y ModbusEasy.
// Compilar desde la raiz del repo:
//   g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs -DMODBUS_HOST=1 \
//       audits/auditoria7-probes.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
//       src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes7
// Ejecutar una por vez: ./probes7 <n>   (1 y 6 terminan con un informe de ASan: es el resultado esperado)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vector>
#include <deque>
#include <memory>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/AsciiPort.h>
#include <modbus/TcpPort.h>
#include <modbus/TlsPort.h>
using namespace modbus;
unsigned long g_us = 1000000;
unsigned long g_modbusMicros = 0;
unsigned long micros() { return g_us; }
unsigned long millis() { return g_us / 1000UL; }
void pinMode(uint8_t, uint8_t) {}
static std::vector<std::pair<unsigned long, int>> g_de;
void digitalWrite(uint8_t, uint8_t v) { g_de.push_back(std::make_pair(g_us, (int)v)); }
void delayMicroseconds(uint32_t v) { g_us += v; }
static unsigned long clk() { return millis(); }

struct FakeStream : Stream {
    std::vector<uint8_t> rx, tx; size_t pos = 0; std::vector<unsigned long> txTimes;
    int available() override { return (int)(rx.size() - pos); }
    int read() override { return pos < rx.size() ? rx[pos++] : -1; }
    size_t write(uint8_t v) override { if (tx.empty() || txTimes.empty() || txTimes.back() != g_us) txTimes.push_back(g_us); tx.push_back(v); return 1; }
    size_t write(const uint8_t* d, size_t n) override { tx.insert(tx.end(), d, d + n); return n; }
};
struct FakePort : Port {
    bool tr, serial, up = true, begun = false; PortStats st; Frame cur;
    explicit FakePort(bool tcp = false) : tr(tcp), serial(!tcp) {}
    bool isSerialLine() const override { return serial; }
    std::deque<Frame> rx; std::vector<Frame> tx;
    bool begin() override { begun = true; return true; }
    void task() override {}
    Frame* receive() override { if (rx.empty()) return nullptr; cur = rx.front(); rx.pop_front(); return &cur; }
    bool send(const Frame& f) override { tx.push_back(f); return true; }
    bool usesTransactionIds() const override { return tr; }
    bool connected() override { return up; }
    const PortStats& stats() const override { return st; }
};
static uint16_t crc(const uint8_t* d, size_t n) {
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; ++i) { c ^= d[i]; for (int b = 0; b < 8; ++b) c = (c & 1) ? (uint16_t)((c >> 1) ^ 0xA001) : (uint16_t)(c >> 1); }
    return c;
}
static Frame mk(uint8_t unit, std::initializer_list<uint8_t> b) {
    Frame f; f.unit = unit; f.size = (uint16_t)b.size(); size_t i = 0; for (uint8_t x : b) f.pdu[i++] = x; return f;
}
static void dump(const char* tag, const Frame& f) {
    printf("%s unit=%u size=%u:", tag, f.unit, f.size);
    for (uint16_t i = 0; i < f.size && i < 16; ++i) printf(" %02X", f.pdu[i]);
    printf("\n");
}
// fake TCP sockets with a write budget (to force partial writes)
struct Link { std::vector<uint8_t> c2s, s2c; size_t cpos = 0, spos = 0; bool up = true; IPAddress ip; uint16_t port = 0; long budget = -1; };
static std::deque<std::shared_ptr<Link>> g_links;
struct FClient {
    std::shared_ptr<Link> l; bool server = false;
    FClient() {} FClient(std::shared_ptr<Link> x, bool s) : l(x), server(s) {}
    bool connected() const { return l && l->up; }
    int available() const { if (!l) return 0; return server ? (int)(l->c2s.size() - l->cpos) : (int)(l->s2c.size() - l->spos); }
    int read(uint8_t* d, size_t n) { size_t k = 0; std::vector<uint8_t>& in = server ? l->c2s : l->s2c; size_t& p = server ? l->cpos : l->spos;
        while (k < n && p < in.size()) d[k++] = in[p++]; return (int)k; }
    size_t write(const uint8_t* d, size_t n) { if (!l) return 0; size_t k = n;
        if (l->budget >= 0) { if ((long)k > l->budget) k = (size_t)l->budget; l->budget -= (long)k; }
        std::vector<uint8_t>& out = server ? l->s2c : l->c2s; out.insert(out.end(), d, d + k); return k; }
    void stop() { if (l) l->up = false; }
    IPAddress remoteIP() const { return l ? l->ip : IPAddress(); }
    uint16_t remotePort() const { return l ? l->port : 0; }
    int connect(IPAddress ip, uint16_t port) { l = std::make_shared<Link>(); l->ip = ip; l->port = port; server = false; return 1; }
    int connect(const char*, uint16_t port) { return connect(IPAddress(10, 0, 0, 9), port); }
    explicit operator bool() const { return connected(); }
};
struct FServer { explicit FServer(uint16_t) {} void begin() {}
    FClient accept() { if (g_links.empty()) return FClient(); auto l = g_links.front(); g_links.pop_front(); return FClient(l, true); } };
static std::shared_ptr<Link> newLink(uint8_t last) { auto l = std::make_shared<Link>(); l->ip = IPAddress(192, 168, 1, last); l->port = 50000; g_links.push_back(l); return l; }
static void mbap(std::vector<uint8_t>& v, uint16_t tid, uint8_t unit, std::initializer_list<uint8_t> pdu) {
    v.push_back((uint8_t)(tid >> 8)); v.push_back((uint8_t)tid); v.push_back(0); v.push_back(0);
    v.push_back(0); v.push_back((uint8_t)(pdu.size() + 1)); v.push_back(unit); for (uint8_t x : pdu) v.push_back(x);
}
struct FileHooks : DeviceHooks {
    int writes = 0, failAt = -1;
    Result writeFile(uint16_t, uint16_t, uint16_t, const uint16_t*) override { if (writes == failAt) return Result::ServerFailure; ++writes; return Result::Ok; }
};
static int g_cbCount; static Result g_res; static uint8_t g_units[8]; static uint16_t g_tids[8];
static Client* g_client; static uint16_t g_buf[4]; static bool g_reenter; static int g_reentered;
static void cb(void*, Result r, const Frame& f) {
    if (g_cbCount < 8) { g_units[g_cbCount] = f.unit; g_tids[g_cbCount] = f.transactionId; }
    ++g_cbCount; g_res = r;
    if (g_reenter && g_cbCount == 1 && g_client) g_reentered = g_client->readHolding(9, 100, 1, g_buf, nullptr, nullptr);
}
static uint8_t g_authFc; static uint16_t g_authAddr; static char g_authIp[16];
static bool authPeer(void*, const PeerInfo& p, uint8_t fc, uint16_t a) { g_authFc = fc; g_authAddr = a; strcpy(g_authIp, p.address); return a < 10; }


struct BurstServer { static long pending; static long accepted; explicit BurstServer(uint16_t) {} void begin() {}
    FClient accept() { if (pending <= 0) return FClient(); --pending; ++accepted; auto l = std::make_shared<Link>(); l->ip = IPAddress(10, 0, 0, 66); g_links.push_back(l); g_links.pop_front(); return FClient(l, true); } };
long BurstServer::pending = 0; long BurstServer::accepted = 0;
struct LegacyIdHooks : DeviceHooks {
    Result serverId(uint8_t* data, uint16_t& length) override { for (int i = 0; i < 300; ++i) data[i] = 0x55; length = 300; return Result::Ok; }
};
static void probe(int p) {
    if (p == 1) {  // 2.1 PollTable broadcast with an oversized count
        int words = 200;
        FakePort port(false); Client c(port, clk, 1000); PollTable t(c, clk);
        static uint16_t big[400];
        int8_t line = t.writeHolding(0, 0, (uint16_t)words, big, 100);
        printf("[1] 2.1 writeHolding(id=0, count=%d) accepted as line %d; Frame::pdu holds %u bytes, request needs %d\n", words, line, (unsigned)kMaxPdu, 6 + words * 2);
        fflush(stdout);
        t.task();
        printf("[1]     task() returned without a sanitizer report\n");
    }
    if (p == 11) {  // 2.1 same count on a normal (non-broadcast) line
        FakePort port(false); Client c(port, clk, 1000); PollTable t(c, clk);
        static uint16_t big[400];
        int8_t line = t.writeHolding(5, 0, 200, big, 100);
        for (int i = 0; i < 5; ++i) { t.task(); g_us += 200000; }
        printf("[11] 2.1 unicast writeHolding(count=200): accepted as line %d, frames sent=%zu, fails=%u, lastResult=%s (never works, never reported at add())\n",
               line, port.tx.size(), t.fails(line), toString(t.lastResult(line)));
    }
    if (p == 2) {  // 2.2 FC2B/0E endless paging
#if MODBUS_ENABLE_DEVICE_ID
        FakePort port(false); Client c(port, clk, 1000); uint8_t buf[64]; uint16_t len = 0; g_cbCount = 0; g_reenter = false;
        c.readDeviceIdAll(1, 1, buf, sizeof(buf), &len, cb, nullptr);
        unsigned long t0 = millis();
        for (int i = 0; i < 2000; ++i) {
            port.rx.push_back(mk(1, {0x2B, 0x0E, 0x01, 0x81, 0xFF, 0x00, 0x00}));  // more follows, next object 0, zero objects
            c.task(); g_us += 500000;   // 500 ms per page, below the 1000 ms timeout
        }
        printf("[2] 2.2 server always answers 'more follows, next=0, 0 objects': requests sent=%zu in %lu s, callbacks=%d, timeouts=%u\n",
               port.tx.size(), (millis() - t0) / 1000, g_cbCount, (unsigned)c.stats().timeouts);
        uint16_t v[1]; bool other = c.readHolding(1, 0, 1, v);
        printf("[2]     a different request on the same client meanwhile: accepted=%d (%s)\n", other, toString(c.lastError()));
#endif
    }
    if (p == 3) {  // 2.3 accept() loop and eviction
        g_links.clear(); for (int i = 0; i < 8; ++i) g_links.push_back(std::make_shared<Link>());
        TcpServerPort<BurstServer, FClient> port(502); port.begin();
        BurstServer::pending = 100000; BurstServer::accepted = 0;
        port.task();
        printf("[3] 2.3 100000 connections waiting: accepted inside ONE task() call=%ld (slots=%u)\n", BurstServer::accepted, (unsigned)kMaxTcpClients);
    }
    if (p == 4) {  // 3.1 setUnit(0) after begin
        FakePort port(false); StaticBank<8, 2> bank; bank.add(holding(0), 7, 4); Server s(port, bank, 1); bool b = s.begin();
        port.rx.push_back(mk(9, {0x03, 0, 0, 0, 1})); s.task(); size_t before = port.tx.size();
        s.setUnit(0);
        port.rx.push_back(mk(9, {0x03, 0, 0, 0, 1})); port.rx.push_back(mk(33, {0x06, 0, 0, 0, 9})); s.task();
        uint16_t v = 0; bank.read(holding(0), v);
        printf("[4] 3.1 serial server unit 1 (begin=%d): request for unit 9 answered=%zu; after setUnit(0): answers to units 9 and 33=%zu, holding[0]=%u\n", b, before, port.tx.size() - before, v);
        Server s2(port, bank, 1); s2.begin(); s2.setUnit(250); port.tx.clear();
        port.rx.push_back(mk(250, {0x03, 0, 0, 0, 1})); s2.task();
        printf("[4]     after setUnit(250) (reserved address): answered=%zu\n", port.tx.size());
    }
    if (p == 5) {  // 3.3 Aggregator wrap
        FakePort local(true), up(false); uint16_t lo[2] = {0, 0}, hi[1] = {0}; RegisterBank::Block blocks[2]; RegisterBank bank(blocks, 2);
        bank.addBlock(Area::Holding, 0, lo, 2); bank.addBlock(Area::Holding, 0xFFFF, hi, 1);
        Server srv(local, bank, 1); Client cl(up, clk, 1000); Aggregator ag(srv, clk);
        bool added = ag.addHolding(cl, 5, 0, 0xFFFF, 2, 100); ag.begin(); g_us += 200000; ag.task();
        up.rx.push_back(mk(5, {0x03, 0x04, 0x12, 0x34, 0x56, 0x78})); ag.task();
        printf("[5] 3.3 addHolding(to=0xFFFF, count=2) accepted=%d; after a good poll: hi[0]=%04X lo[0]=%04X (nothing stored, no error reported)\n", added, hi[0], lo[0]);
    }
    if (p == 6) {  // 3.4 legacy serverId without capacity
        StaticBank<4, 1> bank; LegacyIdHooks h; Frame* f = new Frame(); f->unit = 1; f->pdu[0] = 0x11; f->size = 1;
        printf("[6] 3.4 legacy serverId(data, length) writing 300 bytes into a %zu-byte Frame...\n", sizeof(Frame)); fflush(stdout);
        Result r = Pdu::process(*f, bank, &h);
        printf("[6]     returned 0x%02X without a sanitizer report\n", (unsigned)r); delete f;
    }
    if (p == 7) {  // 4.x sizes
        printf("[7] sizes on this host (64-bit): Frame=%zu Aggregator=%zu (MODBUS_MAX_SLAVES=%d) Gateway=%zu PollTable=%zu (MODBUS_EASY_POLLS=%d) Client=%zu\n",
               sizeof(Frame), sizeof(Aggregator), MODBUS_MAX_SLAVES, sizeof(Gateway), sizeof(PollTable), MODBUS_EASY_POLLS, sizeof(Client));
    }
    if (p == 8) {  // 4.5 Gateway concurrency limited by MODBUS_MAX_ROUTES
        FakePort down(true), upp(true); Gateway gw(down, upp, clk, 1000); gw.begin(); gw.addRoute(1, 1); gw.addRoute(2, 2);
        for (int i = 0; i < 8; ++i) { Frame f = mk((uint8_t)(1 + i % 2), {0x03, 0, 0, 0, 1}); f.transactionId = (uint16_t)(i + 1); f.peer = 0x101; down.rx.push_back(f); }
        gw.task();
        printf("[8] 4.5 TCP->TCP gateway, 8 requests at once: forwarded immediately=%zu (MODBUS_MAX_ROUTES=%d, MODBUS_MAX_PENDING=%d), busy answers=%zu\n",
               upp.tx.size(), MODBUS_MAX_ROUTES, MODBUS_MAX_PENDING, down.tx.size());
    }
    if (p == 9) {  // 4.4 PollTable created without a clock (host default)
        FakePort port(false); Client c(port, clk, 1000); PollTable t(c); uint16_t v[1];
        int8_t line = t.readHolding(1, 0, 1, v, 100);
        for (int i = 0; i < 20; ++i) { t.task(); if (i % 2 == 0 && !port.tx.empty() && port.rx.empty()) port.rx.push_back(mk(1, {0x03, 0x02, 0, 7})); g_us += 200000; }
        printf("[9] 4.4 PollTable used without setClock(): requests in 4 s with a 100 ms line=%zu, ok=%d\n", port.tx.size(), (int)t.ok(line));
    }
}
int main(int argc, char** argv) {
    alarm(30);
    if (argc > 1) { probe(atoi(argv[1])); return 0; }
    for (int i : {11, 2, 3, 4, 5, 7, 8, 9}) probe(i);
    return 0;
}
