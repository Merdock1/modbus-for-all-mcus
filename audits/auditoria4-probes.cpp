// Sondas de la auditoria integral 2026-12-02 (5.0.0-beta.1, banco por bloques).
// Sondas 0-21, 30-38, 40-41 de rondas anteriores y 50-51 nuevas.
// Compilar desde la raiz del repo:
//   g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs audits/auditoria4-probes.cpp \
//       src/modbus/core/*.cpp src/modbus/services/*.cpp \
//       src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes4
// Ejecutar: ./probes4 <n>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vector>
#include <deque>
#include <memory>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>
#include <modbus/AsciiPort.h>
using namespace modbus;
unsigned long g_us = 1000;
unsigned long micros() { return g_us; }
unsigned long millis() { return g_us / 1000UL; }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}
void delayMicroseconds(uint32_t v) { g_us += v; }
static unsigned long clk() { return millis(); }

struct FakeStream : Stream {
    std::vector<uint8_t> rx, tx; size_t pos = 0;
    int available() override { return (int)(rx.size() - pos); }
    int read() override { return pos < rx.size() ? rx[pos++] : -1; }
    size_t write(uint8_t v) override { tx.push_back(v); return 1; }
    size_t write(const uint8_t* d, size_t n) override { tx.insert(tx.end(), d, d + n); return n; }
};
struct FakePort : Port {
    bool tr; bool serial; explicit FakePort(bool t = false) : tr(t), serial(!t) {}
    bool isSerialLine() const override { return serial; }
    std::deque<Frame> rx; std::vector<Frame> tx;
    bool begin() override { return true; }
    void task() override {}
    bool receive(Frame& f) override { if (rx.empty()) return false; f = rx.front(); rx.pop_front(); return true; }
    bool send(const Frame& f) override { tx.push_back(f); return true; }
    bool usesTransactionIds() const override { return tr; }
};
static uint16_t crc(const uint8_t* d, size_t n) {
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; ++i) { c ^= d[i]; for (int b = 0; b < 8; ++b) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1; }
    return c;
}
static Frame mk(uint8_t unit, std::initializer_list<uint8_t> b) {
    Frame f; f.unit = unit; f.size = (uint16_t)b.size(); size_t i = 0; for (uint8_t x : b) f.pdu[i++] = x; return f;
}
static void dump(const char* tag, const Frame& f) {
    printf("%s unit=%u size=%u:", tag, f.unit, f.size);
    for (uint16_t i = 0; i < f.size && i < 24; ++i) printf(" %02X", f.pdu[i]);
    printf("\n");
}
struct Hooks : DeviceHooks {
    Result readFifo(uint16_t, uint16_t* v, uint16_t& c) override { v[0] = 0x01B8; v[1] = 0x1284; c = 2; return Result::Ok; }
    const char* deviceId(uint8_t id) override {
        static const char* s[] = {"Vendor", "Code", "1.0", "http://x", "Product", "Model", "App"};
        return id < 7 ? s[id] : nullptr;
    }
};
static Result g_res; static bool g_called; static Frame g_frame;
static void cb(void*, Result r, const Frame& f) { g_res = r; g_called = true; g_frame = f; }

// fake TCP sockets
struct Link { std::vector<uint8_t> c2s, s2c; size_t cpos = 0; bool up = true; uint32_t ip = 0; };
static std::deque<std::shared_ptr<Link>> g_links;
struct FClient {
    std::shared_ptr<Link> l;
    FClient() {} explicit FClient(std::shared_ptr<Link> x) : l(x) {}
    bool connected() { return l && l->up; }
    int available() { return l ? (int)(l->c2s.size() - l->cpos) : 0; }
    int read(uint8_t* d, size_t n) { size_t k = 0; while (k < n && l->cpos < l->c2s.size()) d[k++] = l->c2s[l->cpos++]; return (int)k; }
    size_t write(const uint8_t* d, size_t n) { l->s2c.insert(l->s2c.end(), d, d + n); return n; }
    void stop() { if (l) l->up = false; }
    IPAddress remoteIP() { return IPAddress(l ? l->ip : 0); }
    explicit operator bool() { return connected(); }
};
struct FServer { explicit FServer(uint16_t) {} void begin() {}
    FClient accept() { if (g_links.empty()) return FClient(); auto l = g_links.front(); g_links.pop_front(); return FClient(l); } };

int main(int argc, char** argv) {
    int p = argc > 1 ? atoi(argv[1]) : 0;
    alarm(5);
    if (p == 0) {
        printf("sizeof Frame=%zu RegisterBank=%zu RtuPort=%zu Client=%zu Gateway=%zu Aggregator=%zu Server=%zu\n",
               sizeof(Frame), sizeof(RegisterBank), sizeof(RtuPort), sizeof(Client), sizeof(Gateway), sizeof(Aggregator), sizeof(Server));
    }
    if (p == 1) {  // RTU oversize frame with valid CRC
        int total = argc > 2 ? atoi(argv[2]) : 260;
        FakeStream s; RtuPort port(s, -1, true, 9600); port.begin();
        std::vector<uint8_t> f(total - 2, 0x00); f[0] = 1; f[1] = 0x10;
        uint16_t c = crc(f.data(), f.size()); f.push_back(c & 0xFF); f.push_back(c >> 8);
        s.rx = f; port.task(); g_us += 5000; port.task();
        Frame out; bool got = port.receive(out);
        printf("RTU ADU %d bytes: accepted=%d pduSize=%u (max legal ADU 256 / PDU 253)\n", total, got, out.size);
    }
    if (p == 2) { FakePort port(true); Client c(port, clk); uint16_t v[125] = {0};
        bool ok = c.writeFileRecord(1, 4, 7, 125, v); printf("writeFileRecord(count=125) ok=%d size=%u\n", ok, port.tx.empty() ? 0 : port.tx[0].size); }
    if (p == 3) { FakePort port(true); Client c(port, clk); uint16_t v[125] = {0}, r[4];
        bool ok = c.readWriteHolding(1, 0, 1, 0, v, 123, r); printf("readWriteHolding(writeCount=123) ok=%d size=%u\n", ok, port.tx.empty() ? 0 : port.tx[0].size); }
    if (p == 4) { StaticBank<200, 32> bank; Hooks h; Frame f = mk(1, {0x2B, 0x0E, 0x04, 0xFF});
        printf("FC2B code 4 object 0xFF ...\n"); fflush(stdout);
        Result r = Pdu::process(f, bank, &h); printf("returned %d\n", (int)r); }
    if (p == 5) { StaticBank<200, 32> bank; Hooks h; Frame f = mk(1, {0x18, 0x04, 0xDE});
        Pdu::process(f, bank, &h); dump("FC18 resp (spec: 18 00 06 00 02 01 B8 12 84)", f); }
    if (p == 6) { StaticBank<200, 32> bank; bank.add(holding(0), 0x1111, 2);  // 0,1 exist; 2 missing
        Frame f = mk(1, {0x10, 0, 0, 0, 3, 6, 0xAA, 0xAA, 0xBB, 0xBB, 0xCC, 0xCC});
        Pdu::process(f, bank); dump("FC10 resp", f); uint16_t a, b; bank.read(holding(0), a); bank.read(holding(1), b);
        printf("after rejected FC10: h0=%04X h1=%04X (expected unchanged 1111 1111)\n", a, b); }
    if (p == 7) { StaticBank<200, 32> bank; bank.add(holding(0), 0x1111, 1);
        Frame f = mk(1, {0x17, 0, 50, 0, 1, 0, 0, 0, 1, 2, 0xAB, 0xCD});  // read 50 (missing), write 0
        Pdu::process(f, bank); dump("FC17 resp", f); uint16_t a; bank.read(holding(0), a);
        printf("after rejected FC17: h0=%04X (expected unchanged 1111)\n", a); }
    if (p == 8) {
        { FakePort down(false), up(true); Gateway g(down, up, clk); g.addRoute(1, 1);
          down.rx.push_back(mk(9, {0x03, 0, 0, 0, 1})); g.task();
          printf("RTU downstream, unit 9 not routed -> gateway answered %zu frame(s)", down.tx.size()); if (!down.tx.empty()) dump(" :", down.tx[0]); else printf("\n"); }
        { FakePort down(false), up(true); Gateway g(down, up, clk); g.addRoute(1, 1);
          Frame b = mk(0, {0x06, 0, 0, 0, 1}); b.broadcast = true; down.rx.push_back(b); g.task();
          printf("RTU broadcast -> answered %zu frame(s), forwarded upstream %zu", down.tx.size(), up.tx.size()); if (!down.tx.empty()) dump(" :", down.tx[0]); else printf("\n"); }
        { FakePort down(true), up(true); Gateway g(down, up, clk); g.addRoute(1, 1);
          for (int i = 0; i < 6; ++i) { Frame r = mk(1, {0x03, 0, 0, 0, 1}); r.transactionId = (uint16_t)(i + 1); down.rx.push_back(r); }
          g.task(); printf("6 concurrent TCP requests (MAX_ROUTES contexts=4): answers=%zu", down.tx.size()); if (!down.tx.empty()) dump(" first:", down.tx[0]); else printf("\n"); }
        { FakePort down(true), up(false); Gateway g(down, up, clk); g.addRoute(1, 1);
          for (int i = 0; i < 2; ++i) { Frame r = mk(1, {0x03, 0, 0, 0, 1}); r.transactionId = (uint16_t)(i + 1); down.rx.push_back(r); }
          g.task(); printf("TCP->RTU, 2 queued requests: upstream sent=%zu immediate answers=%zu", up.tx.size(), down.tx.size()); if (!down.tx.empty()) dump(" :", down.tx[0]); else printf("\n"); }
        { FakePort down(false), up(true); Gateway g(down, up, clk); g.addRoute(1, 1);
          down.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); g.task();
          Frame ex = mk(1, {0x83, 0x06}); ex.transactionId = up.tx[0].transactionId; up.rx.push_back(ex); g.task();
          dump("upstream exception 06 (busy) forwarded downstream as", down.tx[0]); }
    }
    if (p == 9) {
        for (uint8_t code : {0x00, 0x05, 0x06, 0x0A, 0x0B, 0x10, 0x11, 0xE4}) {
            FakePort port(true); Client c(port, clk); uint16_t v; g_called = false;
            c.readHolding(1, 0, 1, &v, cb, nullptr);
            Frame ex = mk(1, {0x83, code}); ex.transactionId = port.tx[0].transactionId; port.rx.push_back(ex); c.task();
            printf("server exception 0x%02X -> Result %3d \"%s\" isException=%d\n", code, (int)g_res, toString(g_res), isException(g_res));
        }
    }
    if (p == 10) { FakePort port(false); Client c(port, clk, 1000); g_called = false;
        bool ok = c.writeSingle(0, 0, 1, cb, nullptr); c.task(); uint16_t v;
        bool second = c.readHolding(1, 0, 1, &v);
        g_us += 1100000; c.task();
        printf("broadcast writeSingle(unit 0): accepted=%d, next request accepted while 'waiting'=%d, final result=\"%s\"\n", ok, second, g_called ? toString(g_res) : "-"); }
    if (p == 11) { StaticBank<200, 32> bank; struct H : DeviceHooks { Result writeFile(uint16_t, uint16_t, uint16_t, const uint16_t*) override { return Result::Ok; } } h;
        Frame f; f.unit = 1; f.pdu[0] = 0x15; f.pdu[1] = 251; f.pdu[2] = 6; f.pdu[3] = 0; f.pdu[4] = 4; f.pdu[5] = 0; f.pdu[6] = 7; f.pdu[7] = 0; f.pdu[8] = 122; f.size = 253;
        Pdu::process(f, bank, &h); dump("FC15, 1 sub-request of 122 words (data length 0xFB, legal)", f); }
    if (p == 13) {
        TcpServerPort<FServer, FClient> port(502); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank, 0); srv.begin();
        auto a = std::make_shared<Link>(); auto b = std::make_shared<Link>(); a->ip = b->ip = 0x0A000005;
        g_links.push_back(a); g_links.push_back(b);
        srv.task();
        const uint8_t rq[] = {0, 9, 0, 0, 0, 6, 1, 3, 0, 0, 0, 1};
        b->c2s.assign(rq, rq + 12); srv.task(); srv.task();
        printf("two connections from same IP, request on B: bytes answered on A=%zu, on B=%zu\n", a->s2c.size(), b->s2c.size());
    }
    if (p == 14) {
        FakePort port(false); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank, 1);
        port.rx.push_back(mk(1, {0x08, 0, 4, 0, 0})); srv.task();
        port.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); srv.task();
        printf("after FC08/04 Force Listen Only: answers to later FC03 = %zu (spec: 0)\n", port.tx.size());
        Frame f = mk(1, {0x08, 0, 0x0C, 0, 0}); Pdu::process(f, bank); dump("FC08/0C (CRC error count) with no hooks", f);
        Frame q = mk(1, {0x08, 0, 0, 0x12, 0x34, 0x56, 0x78}); Pdu::process(q, bank); dump("FC08/00 echo with 4 data bytes", q);
    }
    if (p == 15) { FakePort port(true); Client c(port, clk); uint16_t v[2] = {1, 2}; g_called = false;
        c.writeHolding(1, 100, v, 2, cb, nullptr);
        Frame r = mk(1, {0x05, 0, 9, 0xFF, 0}); r.transactionId = port.tx[0].transactionId; port.rx.push_back(r); c.task();
        printf("writeHolding(FC10 @100 x2) answered with an FC05 frame -> \"%s\"\n", toString(g_res));
        g_called = false; uint16_t x = 0; c.readHolding(1, 0, 1, &x, cb, nullptr);
        Frame e = mk(1, {0x90, 0x02}); e.transactionId = port.tx[1].transactionId; port.rx.push_back(e); c.task();
        printf("readHolding (FC03) answered with exception for FC10 (0x90) -> \"%s\"\n", toString(g_res)); }
    if (p == 16) { FakeStream s; RtuPort port(s, -1, true, 9600); port.send(mk(1, {0x03, 0, 0, 0, 1}));
        printf("RTU tx:"); for (uint8_t b : s.tx) printf(" %02X", b); printf("  (reference: 01 03 00 00 00 01 84 0A)\n"); }
    if (p == 17) { FakePort lp(true), cp(false); StaticBank<200, 32> bank; Server local(lp, bank, 0); Client c(cp, clk); Aggregator agg(local, clk);
        bank.add(holding(1000), 0, 127);
        bool ok = agg.addHolding(c, 1, 0, 0, 10, 1000); g_us += 2000000; agg.task();
        printf("addHolding with full bank returned %d, but polls sent anyway=%zu\n", ok, cp.tx.size()); }
    if (p == 19) { StaticBank<200, 32> bank; bank.add(holding(65535), 1);
        Frame f = mk(1, {0x03, 0xFF, 0xFF, 0, 2}); Pdu::process(f, bank); dump("FC03 start=65535 qty=2 (spec: exception 02)", f);
        Frame z = mk(1, {0x83, 0x02}); Pdu::process(z, bank); dump("request with FC 0x83", z); }
    if (p == 20) { StaticBank<200, 32> bank; Hooks h;
        Frame f = mk(1, {0x2B, 0x0E, 0x02, 0x00}); Pdu::process(f, bank, &h); printf("FC2B regular: conformity=%02X objects=%u (ids 00..06 available)\n", f.pdu[3], f.pdu[6]);
        Frame g = mk(1, {0x2B, 0x0E, 0x01, 0x02}); Pdu::process(g, bank, &h); printf("FC2B basic starting at object 02: first object returned=%02X objects=%u\n", g.pdu[7], g.pdu[6]); }
    if (p == 21) { FakeStream s; RtuPort port(s, -1, true, 9600); port.begin();
        const uint8_t a[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x84, 0x0A};
        s.rx.assign(a, a + 8); port.task(); g_us += 5000; port.task();   // frame 1 parsed, not consumed
        s.rx.insert(s.rx.end(), a, a + 8); port.task(); g_us += 5000; port.task();
        Frame f; int n = 0; while (port.receive(f)) ++n;
        printf("2 valid frames, consumer slow: delivered=%d rxFrames=%u framingErrors=%u (second frame lost silently)\n", n, port.stats().rxFrames, port.stats().framingErrors); }

    if (p == 30) {  // ASCII: PDU of 254 bytes (decoded 256 bytes) with valid LRC
        FakeStream s; AsciiPort port(s, -1, true, 9600); port.begin();
        int pdu = argc > 2 ? atoi(argv[2]) : 254;
        std::vector<uint8_t> b(1 + pdu, 0); b[0] = 1; b[1] = 0x10; uint8_t sum = 0; for (uint8_t x : b) sum = (uint8_t)(sum + x); b.push_back((uint8_t)(-sum));
        static const char* H = "0123456789ABCDEF"; s.rx.push_back(':'); for (uint8_t x : b) { s.rx.push_back(H[x >> 4]); s.rx.push_back(H[x & 15]); } s.rx.push_back('\r'); s.rx.push_back('\n');
        port.task(); Frame f; f.size = 7777; bool got = port.receive(f);
        printf("ASCII PDU %d bytes: accepted=%d size=%u (max legal PDU 253)\n", pdu, got, f.size);
    }
    if (p == 31) {  // listen only
        FakePort port(false); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank, 1);
        port.rx.push_back(mk(1, {0x08, 0, 4, 0, 0})); srv.task();
        port.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); srv.task(); size_t a = port.tx.size();
        port.rx.push_back(mk(1, {0x08, 0, 0, 0x12, 0x34})); srv.task(); size_t b = port.tx.size();
        port.rx.push_back(mk(1, {0x08, 0, 1, 0, 0})); srv.task(); size_t c = port.tx.size();
        port.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); srv.task(); size_t d = port.tx.size();
        printf("listen-only: answers to FC03=%zu (spec 0); to FC08/00=%zu (spec 0); to FC08/01 restart=%zu (spec 0); FC03 after restart=%zu (spec 1)\n", a, b - a, c - b, d - c);
    }
    if (p == 32) {  // serial counters
        FakeStream s; RtuPort port(s, -1, true, 9600); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank, 1); srv.begin();
        const uint8_t bad[] = {1, 3, 0, 0, 0, 1, 0, 0}; s.rx.assign(bad, bad + 8); srv.task(); g_us += 5000; srv.task();
        const uint8_t other[] = {2, 3, 0, 0, 0, 1, 0x84, 0x39}; s.rx.insert(s.rx.end(), other, other + 8); srv.task(); g_us += 5000; srv.task();
        const uint8_t q[][8] = {{1, 8, 0, 0x0B, 0, 0, 0, 0}, {1, 8, 0, 0x0C, 0, 0, 0, 0}, {1, 8, 0, 0x0E, 0, 0, 0, 0}};
        for (auto& r : q) { uint8_t fr[8]; memcpy(fr, r, 6); uint16_t c = crc(fr, 6); fr[6] = c & 0xFF; fr[7] = c >> 8; s.tx.clear(); s.rx.insert(s.rx.end(), fr, fr + 8); srv.task(); g_us += 5000; srv.task();
            printf("FC08/%02X ->", r[3]); for (uint8_t x : s.tx) printf(" %02X", x); printf("\n"); }
        printf("port crcErrors=%u (1 bad-CRC frame and 1 frame for unit 2 were on the bus before; spec: 0B counts all bus messages, 0C counts CRC errors)\n", port.stats().crcErrors);
    }
    if (p == 33) {  // comm event counter
        FakePort port(false); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank, 1);
        for (int i = 0; i < 3; ++i) { port.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); srv.task(); }
        port.rx.push_back(mk(1, {0x0B})); srv.task(); dump("FC0B after 3 successful reads (spec event count=3)", port.tx.back());
        port.rx.push_back(mk(1, {0x03, 0, 9, 0, 1})); srv.task();
        port.rx.push_back(mk(1, {0x0B})); srv.task(); dump("FC0B after 1 more request that got an exception (spec: unchanged)", port.tx.back());
        port.rx.push_back(mk(1, {0x0C})); srv.task(); dump("FC0C", port.tx.back());
    }
    if (p == 34) {  // authorize + broadcast
        FakePort port(false); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank, 1);
        srv.onAuthorize([](void*, uint32_t, uint8_t, uint16_t) { return false; });
        Frame b = mk(0, {0x06, 0, 0, 0, 1}); b.broadcast = true; port.rx.push_back(b); srv.task();
        printf("broadcast write denied by onAuthorize: frames sent on the bus=%zu (spec: never answer a broadcast)\n", port.tx.size());
    }
    if (p == 35) {  // client broadcast vs pending
        FakePort port(false); Client c(port, clk, 1000); uint16_t v;
        bool a = c.readHolding(1, 0, 1, &v); bool b = c.writeSingle(0, 0, 1);
        printf("RTU: request pending to unit 1, then broadcast write: accepted=%d frames on bus=%zu (spec: one transaction at a time)\n", b, port.tx.size()); (void)a;
        FakePort port2(false); Client c2(port2, clk, 1000); c2.writeSingle(0, 0, 1); bool d = c2.readHolding(1, 0, 1, &v);
        printf("RTU: unicast request right after a broadcast, inside the 100 ms turnaround: accepted=%d (spec: wait turnaround delay)\n", d);
    }
    if (p == 36) {  // device id
        StaticBank<200, 32> bank; struct H : DeviceHooks { const char* deviceId(uint8_t id) override { static const char* s[] = {"V", "C", "1", "u", "P", "M", "A"}; if (id < 7) return s[id]; if (id == 0x80) return "ext"; return nullptr; } } h;
        Frame f = mk(1, {0x2B, 0x0E, 0x02, 0x00}); Pdu::process(f, bank, &h); printf("regular stream from 00: conformity=%02X objects=%u last id=%02X (ids 00..06 exist; spec regular = up to 06)\n", f.pdu[3], f.pdu[6], f.pdu[f.size - 3]);
        Frame g = mk(1, {0x2B, 0x0E, 0x03, 0x80}); Pdu::process(g, bank, &h); dump("extended stream from 80 (object 0x80 exists)", g);
        Frame i = mk(1, {0x2B, 0x0E, 0x04, 0x80}); Pdu::process(i, bank, &h); dump("individual 80", i);
    }
    if (p == 37) {  // FC08/03 delimiter
        FakeStream s; AsciiPort port(s, -1, true, 9600); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank, 1); srv.begin();
        auto feed = [&](const char* t) { s.tx.clear(); for (const char* q = t; *q; ++q) s.rx.push_back((uint8_t)*q); srv.task(); printf("  rx \"%s\" -> tx \"", t); for (uint8_t x : s.tx) printf(x >= 32 ? "%c" : "\\x%02X", x); printf("\"\n"); };
        printf("FC08/03 with CHAR='$' (spec: request data = CHAR 00; '$' replaces LF as END delimiter)\n");
        feed(":010800032400D0\r\n");
        feed(":010300000001FB\r$");
        feed(":010300000001FB\r\n");
        feed("$010300000001FB\r\n");
    }
    if (p == 38) {  // misc
        FakePort port(false); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank);  // default unit
        port.rx.push_back(mk(77, {0x03, 0, 0, 0, 1})); srv.task();
        printf("serial Server with default unit: request for unit 77 answered=%zu (spec: only own address 1..247)\n", port.tx.size());
        FakePort p2(false); Server s2(p2, bank, 1); p2.rx.push_back(mk(1, {0x83, 0x02})); p2.rx.push_back(mk(1, {0x00})); s2.task();
        printf("frames with FC 0x83 and FC 0x00: answers=%zu\n", p2.tx.size());
        struct H : DeviceHooks { Result readFifo(uint16_t, uint16_t*, uint16_t& c) override { c = 0; return Result::Busy; } } h;
        Frame f = mk(1, {0x18, 0, 0}); Pdu::process(f, bank, &h); dump("hook wants to signal 'server busy' (06): wire", f);
    }

    if (p == 40) {  // ASCII: second frame arrives before the first is consumed
        FakeStream s; AsciiPort port(s, -1, true, 9600); port.begin();
        const char* t = ":010300000001FB\r\n:0110000A000204AAAABBBB15\r\n";
        for (const char* q = t; *q; ++q) s.rx.push_back((uint8_t)*q);
        port.task(); Frame f; int n = 0; while (port.receive(f)) { ++n; dump("delivered", f); }
        printf("frames delivered=%d framingErrors=%u (sent: #1 = 01 03 00 00 00 01 [5 bytes], #2 = 01 10 00 0A 00 02 04 AA AA BB BB [11 bytes])\n", n, port.stats().framingErrors);
    }
    if (p == 41) {  // explicit unit 0 on a serial port; restart with FF00
        FakePort port(false); StaticBank<200, 32> bank; bank.add(holding(0), 7); Server srv(port, bank, 0);
        port.rx.push_back(mk(77, {0x03, 0, 0, 0, 1})); srv.task();
        printf("serial Server constructed with unit 0: request for unit 77 answered=%zu\n", port.tx.size());
        FakePort p2(false); Server s2(p2, bank, 1);
        for (int i = 0; i < 2; ++i) { p2.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); s2.task(); }
        p2.rx.push_back(mk(1, {0x08, 0, 1, 0xFF, 0})); s2.task();
        p2.rx.push_back(mk(1, {0x0C})); s2.task(); dump("FC0C right after FC08/01 with FF00 (spec: event counter cleared, log cleared, then restart event 00)", p2.tx.back());
    }

    if (p == 50) {  // device-id object that can never fit in one PDU
        StaticBank<4, 2> bank; struct H : DeviceHooks { const char* deviceId(uint8_t id) override { static char big[251]; if (!big[0]) { memset(big, 'x', 250); } return id == 0 ? "V" : id == 1 ? big : id == 2 ? "1" : nullptr; } } h;
        uint8_t next = 0; for (int i = 0; i < 4; ++i) { Frame f = mk(1, {0x2B, 0x0E, 0x01, next}); Pdu::process(f, bank, &h);
            printf("page %d: request from object %02X -> objects=%u moreFollows=%02X nextObject=%02X\n", i, next, f.size > 6 ? f.pdu[6] : 0, f.pdu[4], f.pdu[5]); if (f.pdu[4] != 0xFF) break; next = f.pdu[5]; }
    }
    if (p == 51) {  // read spanning two adjacent blocks
        uint16_t a[2] = {1, 2}, b[2] = {3, 4}; RegisterBank::Block bl[2]; RegisterBank bank(bl, 2);
        bank.addBlock(Area::Holding, 0, a, 2); bank.addBlock(Area::Holding, 2, b, 2);
        Frame f = mk(1, {0x03, 0, 0, 0, 4}); Pdu::process(f, bank); dump("FC03 across two adjacent blocks", f);
        printf("RAM per coil: %zu bytes (values are uint16_t per point)\n", sizeof(uint16_t));
    }
    return 0;
}
