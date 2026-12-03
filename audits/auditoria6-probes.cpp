// Sondas adicionales de la verificacion 2026-12-03 (codigo posterior a beta.2).
// Complementan audits/auditoria5-probes.cpp.  Compilar desde la raiz del repo:
//   g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs -DMODBUS_HOST=1 \
//       audits/auditoria6-probes.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
//       src/modbus/transport/RtuPort.cpp src/modbus/transport/AsciiPort.cpp -o probes6
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vector>
#include <deque>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/AsciiPort.h>
using namespace modbus;
unsigned long g_us = 1000000;
unsigned long g_modbusMicros = 0;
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
    bool tr, serial; Frame cur; PortStats st;
    explicit FakePort(bool tcp = false) : tr(tcp), serial(!tcp) {}
    bool isSerialLine() const override { return serial; }
    std::deque<Frame> rx; std::vector<Frame> tx; std::vector<unsigned long> txMs;
    bool begin() override { return true; }
    void task() override {}
    Frame* receive() override { if (rx.empty()) return nullptr; cur = rx.front(); rx.pop_front(); return &cur; }
    bool send(const Frame& f) override { tx.push_back(f); txMs.push_back(millis()); return true; }
    bool usesTransactionIds() const override { return tr; }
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
static void rtu(std::vector<uint8_t>& v, std::initializer_list<uint8_t> b) {
    std::vector<uint8_t> f(b); uint16_t c = crc(f.data(), f.size()); f.push_back((uint8_t)c); f.push_back((uint8_t)(c >> 8));
    v.insert(v.end(), f.begin(), f.end());
}
static int g_calls;
static bool rangePolicy(void*, const PeerInfo&, const AuthRequest& r) {
    ++g_calls;
    if (!r.hasAddress) return !r.isWrite;
    if (r.isWrite && (uint32_t)r.writeAddress + r.writeCount > 10) return false;
    return true;
}
static bool legacyPolicy(void*, const PeerInfo&, uint8_t, uint16_t a) { ++g_calls; return a < 10; }

static void probe(int p) {
    if (p == 1) {  // MF-03: deferred broadcasts are eventually sent, in order, with turnaround
        FakePort down(false), upp(false); Gateway gw(down, upp, clk, 1000); gw.begin();
        gw.addRoute(1, 1); gw.addRoute(0, 0);
        down.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); gw.task();
        Frame b = mk(0, {0x06, 0, 1, 0, 5}); b.broadcast = true;
        down.rx.push_back(b); b.pdu[4] = 6; down.rx.push_back(b); gw.task();
        printf("[1] MF-03 while unicast pending: upstream frames=%zu\n", upp.tx.size());
        upp.rx.push_back(mk(1, {0x03, 0x02, 0, 7})); gw.task();
        printf("[1]       after unicast answer: upstream=%zu downstream answers=%zu\n", upp.tx.size(), down.tx.size());
        for (int i = 0; i < 30; ++i) { g_us += 10000; gw.task(); }
        printf("[1]       300 ms later: upstream=%zu", upp.tx.size());
        for (size_t i = 0; i < upp.tx.size(); ++i) printf(" [unit=%u fc=%02X val=%u t=%lums]", upp.tx[i].unit, upp.tx[i].pdu[0], upp.tx[i].pdu[4], upp.txMs[i] - upp.txMs[0]);
        printf("\n");
        // broadcast without a route for unit 0
        FakePort d2(false), u2(false); Gateway g2(d2, u2, clk, 1000); g2.begin(); g2.addRoute(1, 1);
        Frame b2 = mk(0, {0x06, 0, 1, 0, 5}); b2.broadcast = true; d2.rx.push_back(b2); g2.task();
        printf("[1]       broadcast with no route for unit 0: forwarded=%zu (needs addRoute(0, x); is it documented?)\n", u2.tx.size());
        // queue full of broadcasts
        FakePort d3(false), u3(false); Gateway g3(d3, u3, clk, 1000); g3.begin(); g3.addRoute(0, 0); g3.addRoute(1, 1);
        d3.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); g3.task();
        for (int i = 0; i < 8; ++i) { Frame x = mk(0, {0x06, 0, 1, 0, (uint8_t)i}); x.broadcast = true; d3.rx.push_back(x); }
        g3.task(); u3.rx.push_back(mk(1, {0x03, 0x02, 0, 7})); g3.task();
        for (int i = 0; i < 200; ++i) { g_us += 10000; g3.task(); }
        printf("[1]       8 broadcasts queued behind a unicast (queue=%u): delivered broadcasts=%zu, rest dropped silently\n", (unsigned)kGatewayQueue, u3.tx.size() - 1);
    }
    if (p == 2) {  // MF-31: second complete frame is kept and served after the first
        FakeStream s; RtuPort port(s, -1, true, 9600); StaticBank<16, 2> bank; bank.add(holding(0), 0, 10);
        Server srv(port, bank, 1); srv.begin(); g_us += 100000;
        rtu(s.rx, {1, 0x06, 0x00, 0x02, 0x00, 0x11}); srv.task();
        g_us += 6000; rtu(s.rx, {1, 0x06, 0x00, 0x03, 0x00, 0x22}); srv.task(); g_us += 6000; srv.task(); g_us += 6000; srv.task();
        uint16_t a = 0, b = 0; bank.read(holding(2), a); bank.read(holding(3), b);
        printf("[2] MF-31 two requests 6 ms apart, slow loop: holding[2]=0x%02X holding[3]=0x%02X responses=%u crcErrors=%u overruns=%u\n",
               a, b, (unsigned)srv.stats().responses, (unsigned)port.stats().crcErrors, (unsigned)port.stats().overrunErrors);
        // other slave's frame then ours, bytes trickling in
        FakeStream s2; RtuPort p2(s2, -1, true, 9600); StaticBank<16, 2> bk; bk.add(holding(0), 0, 10);
        Server sv(p2, bk, 1); sv.begin(); g_us += 100000;
        std::vector<uint8_t> f1, f2; rtu(f1, {2, 0x06, 0x00, 0x07, 0x00, 0x63}); rtu(f2, {1, 0x06, 0x00, 0x01, 0x00, 0x05});
        s2.rx = f1; sv.task(); g_us += 6000;
        for (size_t i = 0; i < f2.size(); ++i) { s2.rx.push_back(f2[i]); sv.task(); g_us += 300; }
        g_us += 6000; sv.task();
        uint16_t v7 = 0, v1 = 0; bk.read(holding(7), v7); bk.read(holding(1), v1);
        printf("[2]       foreign frame then ours byte by byte: holding[7]=%u (expect 0) holding[1]=%u (expect 5) responses=%u\n", v7, v1, (unsigned)sv.stats().responses);
    }
    if (p == 3) {  // MF-09: complete-range hook and legacy hooks
        FakePort port(true); StaticBank<64, 2> bank; bank.add(holding(0), 0, 40);
        Server s(port, bank, 1); s.begin(); s.onAuthorizeRequest(rangePolicy);
        port.rx.push_back(mk(1, {0x10, 0x00, 0x09, 0x00, 0x02, 0x04, 0xAA, 0xAA, 0xBB, 0xBB})); s.task();
        uint16_t v9 = 0, v10 = 0; bank.read(holding(9), v9); bank.read(holding(10), v10);
        printf("[3] MF-09 new hook, FC10 start=9 count=2 (limit <10): answer=%02X %02X holding[9]=%04X holding[10]=%04X\n", port.tx[0].pdu[0], port.tx[0].pdu[1], v9, v10);
        port.rx.push_back(mk(1, {0x10, 0x00, 0x08, 0x00, 0x02, 0x04, 0xAA, 0xAA, 0xBB, 0xBB})); s.task();
        bank.read(holding(9), v9); printf("[3]       FC10 start=8 count=2 allowed: answer=%02X holding[9]=%04X\n", port.tx[1].pdu[0], v9);
        port.rx.push_back(mk(1, {0x17, 0, 0, 0, 1, 0, 0x14, 0, 1, 2, 0xBE, 0xEF})); s.task();
        uint16_t v20 = 0; bank.read(holding(20), v20); printf("[3]       FC17 write at 20: answer=%02X %02X holding[20]=%04X\n", port.tx[2].pdu[0], port.tx[2].pdu[1], v20);
        port.rx.push_back(mk(1, {0x08, 0x00, 0x04, 0, 0})); s.task();
        printf("[3]       FC08/04 force listen-only under the range policy: listenOnly=%d (hasAddress=false, isWrite=false for FC08)\n", (int)s.state().listenOnly);
        FakePort p2(true); StaticBank<64, 2> b2; b2.add(holding(0), 0, 40); Server s2(p2, b2, 1); s2.begin(); s2.onAuthorizePeer(legacyPolicy);
        g_calls = 0; p2.rx.push_back(mk(1, {0x17, 0, 0, 0, 1, 0, 0x14, 0, 1, 2, 0xBE, 0xEF})); s2.task();
        b2.read(holding(20), v20); printf("[3]       legacy hook, FC17 write at 20: hook calls=%d answer=%02X %02X holding[20]=%04X\n", g_calls, p2.tx[0].pdu[0], p2.tx[0].pdu[1], v20);
        p2.rx.push_back(mk(1, {0x10, 0x00, 0x09, 0x00, 0x02, 0x04, 0xAA, 0xAA, 0xBB, 0xBB})); s2.task();
        b2.read(holding(10), v10); printf("[3]       legacy hook, FC10 start=9 count=2: holding[10]=%04X (legacy hooks still see only the start address)\n", v10);
    }
    if (p == 4) {  // MF-06: StaticBank read-only block updated by the sketch
        StaticBank<8, 2> bank; bank.add(input(0), 0, 2, BlockAccess::ReadOnly); bank.add(holding(0), 0, 2, BlockAccess::ReadOnly);
        bool w = bank.write(holding(0), 5); bool u = bank.update(holding(0), 7); uint16_t v = 0; bank.read(holding(0), v);
        uint16_t two[2] = {1, 2}; bool cross = bank.update(holding(1), two, 2);
        Frame f = mk(1, {0x06, 0, 0, 0, 9}); Result r = Pdu::process(f, bank, nullptr, nullptr); bank.read(holding(0), v);
        printf("[4] MF-06 ReadOnly block: write()=%d update()=%d update past the block=%d remote FC06 result=0x%02X value=%u\n", w, u, cross, (unsigned)r, v);
    }
    if (p == 5) {  // MF-08: restart event and listen-only exit
#if MODBUS_ENABLE_DIAGNOSTICS
        StaticBank<4, 1> bank; ServerState st; st.addEvent(0x80); st.addEvent(0x40);
        Frame f = mk(1, {0x08, 0x00, 0x01, 0x00, 0x00}); Pdu::process(f, bank, nullptr, &st);
        printf("[5] MF-08 FC08/01 data=0000: log length=%u newest=0x%02X (APP 6.12: a restart event 0x00 is added to the existing log)\n", (unsigned)st.eventLogLength, st.eventLog[0]);
        Frame g = mk(1, {0x08, 0x00, 0x01, 0xFF, 0x00}); Pdu::process(g, bank, nullptr, &st);
        printf("[5]       FC08/01 data=FF00: log length=%u newest=0x%02X\n", (unsigned)st.eventLogLength, st.eventLog[0]);
        FakePort port(false); Server s(port, bank, 1); s.begin();
        port.rx.push_back(mk(1, {0x08, 0x00, 0x04, 0, 0})); s.task();
        port.rx.push_back(mk(1, {0x08, 0x00, 0x01, 0x12, 0x34})); s.task(); int still = s.state().listenOnly;
        port.rx.push_back(mk(1, {0x08, 0x00, 0x01, 0x00, 0x00})); s.task();
        printf("[5]       listen-only: invalid restart keeps listenOnly=%d, valid restart -> listenOnly=%d, responses=%zu\n", still, (int)s.state().listenOnly, port.tx.size());
#endif
    }
    if (p == 6) {  // MF-15: ASCII strictness side effects
        const char* cases[] = {":010300000001FB\r\n", ":010300000001FB\n", ":010300000001FB\r\r\n", ":010300000001fb\r\n"};
        for (const char* t : cases) { FakeStream s; AsciiPort port(s, -1, true, 9600); port.begin(); s.rx.assign(t, t + strlen(t)); port.task();
            printf("[6] MF-15 ASCII accepted=%d framingErrors=%u  <-", port.receive() != nullptr, (unsigned)port.stats().framingErrors);
            for (const char* c = t; *c; ++c) { if (*c == '\r') printf("<CR>"); else if (*c == '\n') printf("<LF>"); else putchar(*c); } printf("\n"); }
        FakeStream s; AsciiPort port(s, -1, true, 9600); port.begin();
        const char* two = ":010300000001FB\r\n:010300010001FA\r\n"; s.rx.assign(two, two + strlen(two)); port.task();
        int first = port.receive() != nullptr; port.task(); int second = port.receive() != nullptr;
        printf("[6]       two ASCII frames already buffered: first=%d second=%d overruns=%u\n", first, second, (unsigned)port.stats().overrunErrors);
    }
    if (p == 7) {  // MF-04 with the other services
        FakePort local(true), up(false); StaticBank<8, 2> bank; bank.add(holding(0), 3, 2);
        Server srv(local, bank, 1); Client cl(up, clk, 100); Aggregator ag(srv, clk); ag.addHolding(cl, 5, 0, 0, 2, 100);
        bool ok = ag.begin(); local.rx.push_back(mk(1, {0x03, 0, 0, 0, 1})); ag.task();
        printf("[7] MF-04 Aggregator.begin()=%d starts its local Server: responses=%zu\n", ok, local.tx.size());
    }
}
int main(int argc, char** argv) {
    alarm(20);
    if (argc > 1) { probe(atoi(argv[1])); return 0; }
    for (int i = 1; i <= 7; ++i) probe(i);
    return 0;
}
