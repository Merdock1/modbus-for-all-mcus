// Real-time simulator used by the auditor to validate audits/hw/auditor_battery.py
// before it is run on boards.  It runs the library itself (RtuPort, TcpServerPort,
// Server, Gateway) over a pseudo-terminal and POSIX sockets, with real clocks.
//   hwsim rtu  [loop_ms]          RTU slave, unit 1, on a pty (prints its path)
//   hwsim tcp  <port>             TCP server, any unit
//   hwsim gw   <port> [loop_ms]   TCP -> RTU gateway with an RTU slave behind it
#define _XOPEN_SOURCE 600
#define _DEFAULT_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>
#include <modbus/TcpPort.h>
using namespace modbus;

unsigned long g_modbusMicros = 0;
unsigned long micros() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (unsigned long)(t.tv_sec * 1000000ULL + t.tv_nsec / 1000); }
unsigned long millis() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (unsigned long)(t.tv_sec * 1000ULL + t.tv_nsec / 1000000); }
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t, uint8_t) {}
void delayMicroseconds(uint32_t v) { usleep(v); }

struct FdStream : Stream {
    int fd = -1;
    int available() override { int n = 0; ioctl(fd, FIONREAD, &n); return n; }
    int read() override { uint8_t b; return ::read(fd, &b, 1) == 1 ? b : -1; }
    size_t write(uint8_t v) override { return ::write(fd, &v, 1) == 1 ? 1 : 0; }
    size_t write(const uint8_t* d, size_t n) override { ssize_t k = ::write(fd, d, n); return k < 0 ? 0 : (size_t)k; }
};
struct PClient {
    int fd = -1; uint32_t ip = 0; uint16_t port = 0;
    bool connected() const { if (fd < 0) return false; if (available() > 0) return true; char c; ssize_t n = recv(fd, &c, 1, MSG_PEEK | MSG_DONTWAIT); return !(n == 0 || (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK)); }
    int available() const { int n = 0; if (fd >= 0) ioctl(fd, FIONREAD, &n); return n; }
    int read(uint8_t* d, size_t n) { ssize_t k = recv(fd, d, n, MSG_DONTWAIT); return k < 0 ? 0 : (int)k; }
    size_t write(const uint8_t* d, size_t n) { ssize_t k = send(fd, d, n, MSG_NOSIGNAL); return k < 0 ? 0 : (size_t)k; }
    void stop() { if (fd >= 0) close(fd); fd = -1; }
    IPAddress remoteIP() const { return IPAddress((uint8_t)(ip >> 24), (uint8_t)(ip >> 16), (uint8_t)(ip >> 8), (uint8_t)ip); }
    uint16_t remotePort() const { return port; }
    explicit operator bool() const { return fd >= 0; }
};
struct PServer {
    int fd = -1; uint16_t port;
    explicit PServer(uint16_t p) : port(p) {}
    void begin() {
        fd = socket(AF_INET, SOCK_STREAM, 0); int one = 1; setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(port);
        if (bind(fd, (sockaddr*)&a, sizeof a) < 0 || listen(fd, 8) < 0) { perror("listen"); exit(1); }
        fcntl(fd, F_SETFL, O_NONBLOCK);
    }
    PClient accept() {
        PClient c; sockaddr_in a{}; socklen_t l = sizeof a; int s = ::accept(fd, (sockaddr*)&a, &l);
        if (s >= 0) { int one = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); c.fd = s; c.ip = ntohl(a.sin_addr.s_addr); c.port = ntohs(a.sin_port); }
        return c;
    }
};
static uint16_t hr[16], ir[8], co[16], di[8];
static RegisterBank::Block blocks[4];
static void fill(RegisterBank& bank) {
    for (int i = 0; i < 16; ++i) { hr[i] = (uint16_t)(0x1000 + i); co[i] = 0; }
    for (int i = 0; i < 8; ++i) { ir[i] = (uint16_t)(0x2000 + i); di[i] = (uint16_t)(i & 1); }
    bank.addBlock(Area::Holding, 0, hr, 16); bank.addBlock(Area::Input, 0, ir, 8);
    bank.addBlock(Area::Coil, 0, co, 16); bank.addBlock(Area::DiscreteInput, 0, di, 8);
}
int main(int argc, char** argv) {
    const char* mode = argc > 1 ? argv[1] : "rtu";
    setvbuf(stdout, nullptr, _IOLBF, 0);
    RegisterBank bank(blocks, 4); fill(bank);
    if (!strcmp(mode, "rtu")) {
        int loopMs = argc > 2 ? atoi(argv[2]) : 0;
        FdStream s; s.fd = posix_openpt(O_RDWR | O_NOCTTY); grantpt(s.fd); unlockpt(s.fd);
        termios t; tcgetattr(s.fd, &t); cfmakeraw(&t); tcsetattr(s.fd, TCSANOW, &t);
        printf("PTY %s\n", ptsname(s.fd));
        RtuPort port(s, -1, true, 9600); Server srv(port, bank, 1); srv.begin();
        for (;;) { srv.task(); usleep(loopMs ? loopMs * 1000 : 200); }
    }
    if (!strcmp(mode, "tcp")) {
        TcpServerPort<PServer, PClient> port((uint16_t)atoi(argv[2])); Server srv(port, bank, 0); srv.begin(); printf("READY\n");
        for (;;) { srv.task(); usleep(200); }
    }
    if (!strcmp(mode, "gw")) {
        int loopMs = argc > 3 ? atoi(argv[3]) : 0;
        int sv[2]; socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
        FdStream up, down; up.fd = sv[0]; down.fd = sv[1];
        RtuPort slavePort(down, -1, true, 9600); Server slave(slavePort, bank, 1); slave.begin();
        TcpServerPort<PServer, PClient> tcp((uint16_t)atoi(argv[2])); RtuPort rtu(up, -1, true, 9600);
        Gateway gw(tcp, rtu, millis, 1000); gw.begin(); gw.addRoute(1, 1); printf("READY\n");
        for (;;) { gw.task(); slave.task(); usleep(loopMs ? loopMs * 1000 : 200); }
    }
    return 0;
}
