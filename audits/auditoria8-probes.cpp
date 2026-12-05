// Sonda de la revision 2026-12-05: recepcion RTU cuando loop() es mas lento que
// el tiempo entre caracteres.  Los bytes llegan a la velocidad real de la linea
// (un caracter cada 11 bits) y task() se llama cada `loopUs` microsegundos.
// Compilar desde la raiz del repo:
//   g++ -std=gnu++11 -g -fsanitize=address,undefined -Isrc -Itest/stubs -DMODBUS_HOST=1 \
//       audits/auditoria8-probes.cpp src/modbus/core/*.cpp src/modbus/services/*.cpp \
//       src/modbus/transport/RtuPort.cpp -o probes8 && ./probes8
#include <stdio.h>
#include <stdint.h>
#include <vector>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
using namespace modbus;
unsigned long g_us = 1000000;
unsigned long g_modbusMicros = 0;
unsigned long micros() { return g_us; }
unsigned long millis() { return g_us / 1000UL; }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}
void delayMicroseconds(uint32_t v) { g_us += v; }
// A UART: bytes become readable at their arrival time, like a receive buffer.
struct Uart : Stream {
    std::vector<std::pair<unsigned long, uint8_t>> rx; size_t pos = 0; std::vector<uint8_t> tx;
    int available() override { int n = 0; for (size_t i = pos; i < rx.size() && rx[i].first <= g_us; ++i) ++n; return n; }
    int read() override { return (pos < rx.size() && rx[pos].first <= g_us) ? rx[pos++].second : -1; }
    size_t write(uint8_t v) override { tx.push_back(v); return 1; }
    size_t write(const uint8_t* d, size_t n) override { tx.insert(tx.end(), d, d + n); return n; }
};
static uint16_t crc(const uint8_t* d, size_t n) {
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; ++i) { c ^= d[i]; for (int b = 0; b < 8; ++b) c = (c & 1) ? (uint16_t)((c >> 1) ^ 0xA001) : (uint16_t)(c >> 1); }
    return c;
}
static void run(uint32_t baud, unsigned long loopUs) {
    g_us = 1000000;
    Uart u; RtuPort port(u, -1, true, baud); StaticBank<16, 2> bank; bank.add(holding(0), 7, 8);
    Server srv(port, bank, 1); srv.begin();
    const unsigned long charUs = 11000000UL / baud;
    const int total = 50;
    unsigned long t = g_us + 20000;
    for (int k = 0; k < total; ++k) {            // 50 requests, 100 ms apart
        uint8_t f[8] = {1, 3, 0, 0, 0, 2, 0, 0}; uint16_t c = crc(f, 6); f[6] = (uint8_t)c; f[7] = (uint8_t)(c >> 8);
        for (int i = 0; i < 8; ++i) u.rx.push_back(std::make_pair(t + (unsigned long)(i + 1) * charUs, f[i]));
        t += 100000;
    }
    while (g_us < t + 50000) { srv.task(); g_us += loopUs; }
    printf("  %6u bps, loop every %5lu us (char %4lu us, t1.5 %4lu us, t3.5 %4lu us): answered %2u/%d, framing errors %u, crc errors %u\n",
           (unsigned)baud, loopUs, charUs, charUs + charUs / 2, baud > 19200 ? 1750UL : 38500000UL / baud,
           (unsigned)srv.stats().responses, total, (unsigned)port.stats().framingErrors, (unsigned)port.stats().crcErrors);
}
int main() {
    printf("RTU server, 50 valid FC03 requests arriving at line speed:\n");
    for (unsigned long loopUs : {100UL, 1000UL, 2000UL, 3000UL, 5000UL, 10000UL, 20000UL}) run(9600, loopUs);
    for (unsigned long loopUs : {50UL, 200UL, 500UL, 1000UL, 2000UL}) run(115200, loopUs);
    return 0;
}
