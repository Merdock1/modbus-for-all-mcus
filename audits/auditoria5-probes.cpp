// Sondas de la auditoria de contraste 2026-12-02 (5.0.0-beta.2, commit 5ad1868).
// Reproducen por ejecucion los hallazgos de las auditorias externas.
// Compilar desde la raiz del repo:
//   g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs -DMODBUS_HOST=1 \
//       audits/auditoria5-probes.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
//       src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes5
// Sonda 1 con la semantica real de IPAddress: igual, pero con
//   -Iaudits/auditoria5-realip ANTES de -Itest/stubs  (salida: probes5ip)
// Ejecutar: ./probes5 <n>   (sin argumento ejecuta todas)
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

static void probe(int p) {
    g_de.clear();
    if (p == 1) {  // MF-01 formatPeerAddress
        char out[16]; formatPeerAddress(IPAddress(192, 168, 1, 50), out);
        printf("[1] MF-01 formatPeerAddress(192.168.1.50) = %s\n", out);
    }
    if (p == 2) {  // MF-02 partial TCP write, server port
        for (long budget : {3L, 7L, 9L}) {
            g_links.clear(); TcpServerPort<FServer, FClient> port(502); port.begin();
            auto l = newLink(10); mbap(l->c2s, 1, 1, {0x03, 0x00, 0x00, 0x00, 0x01});
            port.task(); Frame* f = port.receive(); Frame resp = *f; resp.pdu[1] = 2; resp.size = 4; resp.response = true;
            l->budget = budget; bool ok = port.send(resp);
            printf("[2] MF-02 TcpServerPort budget=%ld: send_ok=%d socket_still_open=%d orphan_bytes=%zu\n", budget, ok, (int)l->up, l->s2c.size());
        }
        { TcpClientPort<FClient> port; port.connect(IPAddress(10, 0, 0, 1), 502);
          Frame req = mk(1, {0x03, 0, 0, 0, 1}); req.transactionId = 1;
          // reach the link through a second connect is not possible; use budget via a server-side view
          printf("[2] MF-02 TcpClientPort/TlsClientPort: same two-write pattern (TcpPort.h send, TlsPort.h send)\n"); (void)req; }
    }
    if (p == 3) {  // MF-03 gateway broadcast bypasses client guards
        FakePort down(false), upp(false); Gateway gw(down, upp, clk, 1000); gw.begin();
        gw.addRoute(1, 1); gw.addRoute(0, 0);
        down.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); gw.task();
        size_t afterUnicast = upp.tx.size();
        Frame b = mk(0, {0x06, 0, 1, 0, 5}); b.broadcast = true; down.rx.push_back(b); gw.task();
        printf("[3] MF-03 upstream frames after unicast=%zu, after broadcast while unicast still pending=%zu (expected: broadcast deferred)\n", afterUnicast, upp.tx.size());
        Frame b2 = b; down.rx.push_back(b2); down.rx.push_back(b2); gw.task();
        printf("[3] MF-03 two more broadcasts in the same task(): upstream frames=%zu, clock advanced=0 ms (no 100 ms turnaround)\n", upp.tx.size());
        // FC03 as broadcast: Client::submit rejects it, sendOnly does not
        FakePort d2(false), u2(false); Gateway g2(d2, u2, clk, 1000); g2.begin(); g2.addRoute(0, 0);
        Frame rb = mk(0, {0x03, 0, 0, 0, 1}); rb.broadcast = true; d2.rx.push_back(rb); g2.task();
        printf("[3] MF-03 read request (FC03) sent as broadcast upstream: forwarded=%zu (Client::submit would reject it)\n", u2.tx.size());
    }
    if (p == 4) {  // MF-04 server serves before begin()
        FakePort port(false); StaticBank<8, 2> bank; bank.add(holding(0), 7, 4); Server s(port, bank, 1);
        port.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); s.task();
        printf("[4] MF-04 Server.task() without begin(): port_begun=%d responses=%zu\n", (int)port.begun, port.tx.size());
        FakePort p0(false); Server s0(p0, bank, 0); bool b = s0.begin();
        p0.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); s0.task();
        printf("[4]       after rejected begin() (unit 0): begin=%d responses=%zu (T4 fixed)\n", (int)b, p0.tx.size());
    }
    if (p == 5) {  // MF-05 FC08/0x0014
#if MODBUS_ENABLE_DIAGNOSTICS
        FakePort port(false); StaticBank<8, 2> bank; bank.add(holding(0), 0, 4); Server s(port, bank, 1); s.begin();
        port.st.overrunErrors = 5; s.task();
        port.rx.push_back(mk(1, {0x08, 0x00, 0x14, 0, 0})); s.task();
        unsigned afterClear = s.state().counters[7];
        s.task();
        printf("[5] MF-05 overrun counter: after FC08/0x14=%u, after next task()=%u (port_overruns=5, no new overrun)\n", afterClear, (unsigned)s.state().counters[7]);
        // same pattern for 0x000A / 0x0001 (clear all counters)
        port.rx.push_back(mk(1, {0x08, 0x00, 0x0A, 0, 0})); s.task(); s.task();
        printf("[5]       after FC08/0x0A (clear counters) + task(): counter 0x12=%u\n", (unsigned)s.state().counters[7]);
#endif
    }
    if (p == 6) {  // MF-06 aggregator vs read-only map
        for (int mode = 0; mode < 3; ++mode) {
            FakePort local(true), up(false); StaticBank<8, 2> bank;
            bank.add(holding(0), 0, 2, mode == 1 ? BlockAccess::ReadOnly : BlockAccess::ReadWrite);
            if (mode == 2) bank.setReadOnly(true);
            Server srv(local, bank, 1); Client cl(up, clk, 1000); Aggregator ag(srv, clk);
            ag.addHolding(cl, 5, 0, 0, 2, 100); ag.begin(); g_us += 200000; ag.task();
            Frame r = mk(5, {0x03, 0x04, 0x12, 0x34, 0x56, 0x78}); up.rx.push_back(r); ag.task();
            uint16_t v0 = 0, v1 = 0; bank.read(holding(0), v0); bank.read(holding(1), v1);
            printf("[6] MF-06 aggregator, local map %s: polled=%zu map=[%04X %04X] (expected 1234 5678)\n",
                   mode == 0 ? "read-write" : mode == 1 ? "block ReadOnly" : "setReadOnly(true)", up.tx.size(), v0, v1);
        }
    }
    if (p == 7) {  // MF-07 FC15
#if MODBUS_ENABLE_FILE_RECORDS
        { StaticBank<4, 1> bank; FileHooks h;
          Frame f = mk(1, {0x15, 18, 0x06, 0, 4, 0, 7, 0, 1, 0xAA, 0xBB, 0x07 /*bad ref type*/, 0, 4, 0, 8, 0, 1, 0xCC, 0xDD});
          Result r = Pdu::process(f, bank, &h);
          printf("[7] MF-07 FC15 sub-request 1 valid + sub-request 2 invalid: result=0x%02X exception=%02X writeFile_calls=%d (expected 0)\n", (unsigned)r, f.pdu[1], h.writes); }
        { StaticBank<4, 1> bank; FileHooks h; h.failAt = 1;
          Frame f = mk(1, {0x15, 18, 0x06, 0, 4, 0, 7, 0, 1, 0xAA, 0xBB, 0x06, 0, 4, 0, 8, 0, 1, 0xCC, 0xDD});
          Result r = Pdu::process(f, bank, &h);
          printf("[7]       both valid, backend fails on 2nd: result=0x%02X writes_done=%d (needs documented contract)\n", (unsigned)r, h.writes); }
        { StaticBank<4, 1> bank; FileHooks h; Frame f; f.unit = 1; f.pdu[0] = 0x15; f.pdu[1] = 251; f.pdu[2] = 6; f.pdu[3] = 0; f.pdu[4] = 4; f.pdu[5] = 0; f.pdu[6] = 0; f.pdu[7] = 0; f.pdu[8] = 123; f.size = 253;
          Result r = Pdu::process(f, bank, &h);
          printf("[7]       length=123 words in a max PDU: result=0x%02X writes=%d (rejected by size, constant 124 has no practical effect)\n", (unsigned)r, h.writes); }
#endif
    }
    if (p == 8) {  // MF-08 FC08 validation
#if MODBUS_ENABLE_DIAGNOSTICS
        StaticBank<4, 1> bank; ServerState st; st.isAscii = true;
        { Frame f = mk(1, {0x08, 0x00, 0x0B, 0, 0, 0, 0}); Result r = Pdu::process(f, bank, nullptr, &st);
          printf("[8] MF-08 FC08/0x0B with 4 data bytes: result=0x%02X (expected exception 03)\n", (unsigned)r); }
        { st.addEvent(0x80); st.addEvent(0x40); unsigned before = st.eventLogLength;
          Frame f = mk(1, {0x08, 0x00, 0x01, 0x00, 0x00}); Pdu::process(f, bank, nullptr, &st);
          printf("[8]       FC08/01 data=0000 (must keep the event log): log length before=%u after=%u\n", before, (unsigned)st.eventLogLength); }
        { Frame f = mk(1, {0x08, 0x00, 0x01, 0x12, 0x34}); Result r = Pdu::process(f, bank, nullptr, &st);
          printf("[8]       FC08/01 data=1234: result=0x%02X (expected exception 03)\n", (unsigned)r); }
        for (uint8_t ch : {(uint8_t)':', (uint8_t)'A', (uint8_t)'\r', (uint8_t)0x90}) {
            Frame f = mk(1, {0x08, 0x00, 0x03, ch, 0x00}); Result r = Pdu::process(f, bank, nullptr, &st);
            printf("[8]       FC08/03 delimiter 0x%02X: result=0x%02X applied=0x%02X\n", ch, (unsigned)r, st.asciiDelimiter); }
#endif
    }
    if (p == 9) {  // MF-09 authorization sees only readStart on FC17
        g_links.clear(); TcpServerPort<FServer, FClient> port(502); StaticBank<64, 2> bank; bank.add(holding(0), 0, 40);
        Server s(port, bank, 1); s.begin(); s.onAuthorizePeer(authPeer);
        auto l = newLink(50); mbap(l->c2s, 1, 1, {0x17, 0x00, 0x00, 0x00, 0x01, 0x00, 0x14, 0x00, 0x01, 0x02, 0xBE, 0xEF});
        s.task(); uint16_t v = 0; bank.read(holding(20), v);
        printf("[9] MF-09 FC17 readStart=0 writeStart=20, policy allows only address<10: hook saw fc=0x%02X address=%u ip=%s -> holding[20]=0x%04X (written)\n", g_authFc, g_authAddr, g_authIp, v);
    }
    if (p == 10) {  // MF-10 TCP fairness
        g_links.clear(); TcpServerPort<FServer, FClient> port(502); port.begin();
        auto a = newLink(1); auto b = newLink(2); int served[2] = {0, 0};
        mbap(b->c2s, 9, 1, {0x03, 0, 0, 0, 1});
        for (int i = 0; i < 200; ++i) { mbap(a->c2s, (uint16_t)i, 1, {0x03, 0, 0, 0, 1}); port.task(); Frame* f = port.receive(); if (f) ++served[f->peer & 0xFF]; g_us += 1000; }
        printf("[10] MF-10 200 task() cycles, client A always has a request queued: served A=%d B=%d\n", served[0], served[1]);
    }
    if (p == 11) {  // MF-11 peer 0 fallback
        g_links.clear(); TcpServerPort<FServer, FClient> port(502); port.begin(); auto a = newLink(1); port.task();
        Frame f = mk(1, {0x03, 0x02, 0, 1}); f.peer = 0; bool ok = port.send(f);
        printf("[11] MF-11 send(peer=0): ok=%d bytes written to an unrelated client=%zu\n", ok, a->s2c.size());
    }
    if (p == 12) {  // MF-12 RegisterBank wrap/count
        uint16_t lo[2] = {0, 0}, hi[1] = {0}; RegisterBank::Block blocks[2]; RegisterBank bank(blocks, 2);
        bank.addBlock(Area::Holding, 0, lo, 2); bank.addBlock(Area::Holding, 0xFFFF, hi, 1);
        uint16_t v[2] = {1, 3}; bool ok = bank.write(holding(0xFFFF), v, 2);
        printf("[12] MF-12 write(holding(0xFFFF), count=2): ok=%d hi[0]=%u lo[0]=%u (wrapped to address 0)\n", ok, hi[0], lo[0]);
        static uint16_t big[40000]; RegisterBank::Block bb[2]; RegisterBank b2(bb, 2);
        b2.addBlock(Area::Holding, 0, big, 40000); b2.addBlock(Area::Input, 0, big, 40000);
        printf("[12]       count() with 80000 mapped registers = %u\n", (unsigned)b2.count());
    }
    if (p == 13) {  // MF-13 RTU timing and overrun classification
        FakeStream s; RtuPort port(s, 4, true, 9600); port.begin(); g_us += 100000; g_de.clear();
        Frame f = mk(0, {0x06, 0, 1, 0, 5});
        port.send(f); size_t first = s.tx.size(); unsigned long t1 = g_us; port.send(f); unsigned long t2 = g_us;
        printf("[13] MF-13 two consecutive RtuPort::send(): time between end of 1st and end of 2nd = %lu us (t3.5 at 9600 = ~4010 us; fake UART is instantaneous) bytes=%zu\n", t2 - t1, first);
        FakeStream s2; RtuPort p2(s2, -1, true, 9600); p2.begin();
        uint8_t req[8] = {1, 3, 0, 0, 0, 1, 0, 0}; uint16_t c = crc(req, 6); req[6] = (uint8_t)c; req[7] = (uint8_t)(c >> 8);
        s2.rx.assign(req, req + 8); p2.task(); g_us += 5000; p2.task();
        s2.rx.insert(s2.rx.end(), req, req + 8); p2.task(); g_us += 5000; p2.task();
        printf("[13]       2nd valid frame while 1st not consumed: rxFrames=%u framingErrors=%u overrunErrors=%u\n",
               (unsigned)p2.stats().rxFrames, (unsigned)p2.stats().framingErrors, (unsigned)p2.stats().overrunErrors);
        Frame* got = p2.receive(); if (got) dump("[13]       frame delivered to the service", *got);
    }
    if (p == 15) {  // MF-15 ASCII CR inside frame
        FakeStream s; AsciiPort port(s, -1, true, 9600); port.begin();
        const char* t = ":01\r0300000001FB\r\n"; s.rx.assign(t, t + strlen(t)); port.task();
        Frame* f = port.receive(); printf("[15] MF-15 ASCII frame with CR between bytes: accepted=%d\n", f != nullptr);
        FakeStream s2; AsciiPort p2(s2, -1, true, 9600); p2.begin();
        const char* t2 = ":0\r10300000001FB\r\n"; s2.rx.assign(t2, t2 + strlen(t2)); p2.task();
        printf("[15]       CR between the two nibbles of one byte: accepted=%d\n", p2.receive() != nullptr);
    }
    if (p == 16) {  // MF-16 stale lastError
        FakePort port(true); Client c(port, clk, 1000); uint16_t v[2];
        bool ok = c.readHolding(1, 0, 200, v);
        printf("[16] MF-16 readHolding(count=200): ok=%d lastError=0x%02X (%s) frames_sent=%zu\n", ok, (unsigned)c.lastError(), toString(c.lastError()), port.tx.size());
        bool ok2 = c.readHolding(1, 0, 1, nullptr);
        printf("[16]       readHolding(values=nullptr): ok=%d lastError=0x%02X\n", ok2, (unsigned)c.lastError());
    }
    if (p == 17) {  // MF-17 broadcast callback inside submit
        FakePort port(false); Client c(port, clk, 1000); g_cbCount = 0; g_reenter = false;
        bool ok = c.writeSingle(0, 1, 5, cb, nullptr);
        printf("[17] MF-17 broadcast writeSingle: ok=%d callbacks already run when the call returns=%d\n", ok, g_cbCount);
    }
    if (p == 18) {  // MF-18 lifetime of result buffers
        printf("[18] MF-18 see Client.h Pending: words/bits/bytes/aux/countOut/records are raw pointers kept until completion\n");
    }
    if (p == 20) {  // MF-20 TLS peer port
        TlsClientPort<FClient> port; port.connect(IPAddress(10, 0, 0, 7), 1502); PeerInfo info; bool ok = port.peerInfo(1, info);
        printf("[20] MF-20 TLS connect to port 1502: peerInfo ok=%d port=%u address=%s\n", ok, info.port, info.address);
    }
    if (p == 22) {  // MF-22 alias reentrancy, timeout and disconnect paths
        for (int mode = 0; mode < 2; ++mode) {
            FakePort port(true); Client c(port, clk, 100); g_client = &c; g_cbCount = 0; g_reenter = true; g_reentered = 0;
            uint16_t a[1], b[1], d[1];
            c.readHolding(1, 0, 1, a, cb, nullptr); c.readHolding(2, 0, 1, b, cb, nullptr); c.readHolding(3, 0, 1, d, cb, nullptr);
            if (mode == 0) g_us += 500000; else port.up = false;
            c.task();
            printf("[22] MF-22 %s with 3 pending, 1st callback submits a new request (ok=%d): callbacks=%d units=%u,%u,%u tids=%u,%u,%u (expected 1,2,3 / 1,2,3)\n",
                   mode == 0 ? "timeout" : "disconnect", g_reentered, g_cbCount, g_units[0], g_units[1], g_units[2], g_tids[0], g_tids[1], g_tids[2]);
            g_reenter = false; g_client = nullptr;
        }
    }
    if (p == 23) {  // gateway: missing route
        FakePort down(true), upp(false); Gateway gw(down, upp, clk, 1000); gw.begin();
        down.rx.push_back(mk(7, {0x03, 0, 0, 0, 1})); gw.task();
        if (!down.tx.empty()) dump("[23] MF-23 TCP request to unit without route ->", down.tx[0]);
    }
    if (p == 24) {  // aggregator staleness + ignored write result
        FakePort local(true), up(false); StaticBank<8, 2> bank; bank.add(holding(0), 0, 2);
        Server srv(local, bank, 1); Client cl(up, clk, 100); Aggregator ag(srv, clk);
        ag.addHolding(cl, 5, 0, 0, 2, 100); ag.begin(); g_us += 200000; ag.task();
        up.rx.push_back(mk(5, {0x03, 0x04, 0x12, 0x34, 0x56, 0x78})); ag.task();
        for (int i = 0; i < 50; ++i) { g_us += 200000; ag.task(); }
        uint16_t v0 = 0; bank.read(holding(0), v0);
        printf("[24] MF-24 slave silent for 10 s (%u timeouts): map still shows 0x%04X and there is no API to know it is stale\n", (unsigned)cl.stats().timeouts, v0);
    }
    if (p == 25) {  // FC2B paging stats
#if MODBUS_ENABLE_DEVICE_ID
        FakePort port(false); Client c(port, clk, 1000); uint8_t buf[64]; uint16_t len = 0; g_cbCount = 0; g_reenter = false;
        c.readDeviceIdAll(1, 1, buf, sizeof(buf), &len, cb, nullptr);
        Frame r1 = mk(1, {0x2B, 0x0E, 0x01, 0x81, 0xFF, 0x01, 0x01, 0x00, 0x02, 'A', 'B'}); port.rx.push_back(r1); c.task();
        Frame r2 = mk(1, {0x2B, 0x0E, 0x01, 0x81, 0x00, 0x00, 0x01, 0x01, 0x01, 'C'}); port.rx.push_back(r2); c.task();
        printf("[25] MF-19 FC2B two pages: frames sent=%zu stats.requests=%u stats.responses=%u callbacks=%d length=%u\n",
               port.tx.size(), (unsigned)c.stats().requests, (unsigned)c.stats().responses, g_cbCount, len);
#endif
    }
    if (p == 26) {  // new: TCP accept evicts an active client when slots are full
        g_links.clear(); TcpServerPort<FServer, FClient> port(502); port.begin();
        std::vector<std::shared_ptr<Link>> ls; for (uint8_t i = 0; i < kMaxTcpClients; ++i) ls.push_back(newLink((uint8_t)(i + 1)));
        port.task(); g_us += 2000000;
        for (uint8_t i = 1; i < kMaxTcpClients; ++i) { mbap(ls[i]->c2s, i, 1, {0x03, 0, 0, 0, 1}); port.task(); port.receive(); }
        auto intruder = newLink(99); port.task();
        printf("[26] NEW slots full (%u) + 1 new connection: oldest-idle client still connected=%d (it is closed without notice; any host can evict legitimate clients)\n", (unsigned)kMaxTcpClients, (int)ls[0]->up);
    }
    if (p == 27) {  // NEW: RtuPort overwrites a parsed-but-unconsumed frame (shared rx/pending buffer)
        FakeStream s; RtuPort port(s, -1, true, 9600); StaticBank<16, 2> bank; bank.add(holding(0), 0, 10);
        Server srv(port, bank, 1); srv.begin(); g_us += 100000;
        // frame 1: slave 2 echoes "write register 7 = 99" (not for us)
        uint8_t f1[8] = {2, 0x06, 0x00, 0x07, 0x00, 0x63, 0, 0}; uint16_t c = crc(f1, 6); f1[6] = (uint8_t)c; f1[7] = (uint8_t)(c >> 8);
        s.rx.assign(f1, f1 + 8); srv.task();          // all bytes read, t3.5 not elapsed yet
        g_us += 6000;                                 // sketch busy for 6 ms (> t3.5)
        // frame 2: master starts a request for us (unit 1); only its first 4 bytes have arrived
        uint8_t f2[8] = {1, 0x06, 0x00, 0x01, 0x00, 0x05, 0, 0}; c = crc(f2, 6); f2[6] = (uint8_t)c; f2[7] = (uint8_t)(c >> 8);
        s.rx.insert(s.rx.end(), f2, f2 + 4); srv.task();
        uint16_t v7 = 0, v1 = 0; bank.read(holding(7), v7); bank.read(holding(1), v1);
        printf("[27] NEW after other slave's frame + first 4 bytes of our request: holding[7]=%u (expected 0) responses already sent=%u bytes on the wire=%zu\n",
               v7, (unsigned)srv.stats().responses, s.tx.size());
        g_us += 200; s.rx.insert(s.rx.end(), f2 + 4, f2 + 8); srv.task(); g_us += 6000; srv.task();
        bank.read(holding(1), v1);
        printf("[27]       after the rest of our request: holding[1]=%u requests=%u responses=%u\n", v1, (unsigned)srv.stats().requests, (unsigned)srv.stats().responses);
    }
}
int main(int argc, char** argv) {
    alarm(20);
    if (argc > 1) { probe(atoi(argv[1])); return 0; }
    for (int i = 1; i <= 27; ++i) probe(i);
    return 0;
}
