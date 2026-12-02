// Host interoperability server: Modbus/TCP over POSIX sockets using the
// library's core/services only (no Arduino). Used by scripts/interop_test.sh.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <modbus/Modbus.h>

class PosixTcpPort : public modbus::Port {
  public:
    explicit PosixTcpPort(uint16_t port) : port_(port) {}
    bool begin() override {
        listen_ = socket(AF_INET, SOCK_STREAM, 0);
        if (listen_ < 0) return false;
        int one = 1;
        setsockopt(listen_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = htons(port_);
        if (bind(listen_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) return false;
        if (listen(listen_, 1) < 0) return false;
        std::printf("interop-server-ready\n");
        std::fflush(stdout);
        return true;
    }
    void task() override {
        if (client_ >= 0) return;
        client_ = accept(listen_, nullptr, nullptr);
    }
    modbus::Frame* receive() override {
        if (client_ < 0) return nullptr;
        uint8_t header[7];
        if (!readFully(header, 7)) return nullptr;
        const uint16_t length = static_cast<uint16_t>((header[4] << 8) | header[5]);
        if (length < 2 || length > 254) return nullptr;
        scratch_.unit = header[6];
        scratch_.transactionId = static_cast<uint16_t>((header[0] << 8) | header[1]);
        scratch_.peer = 1;
        scratch_.size = static_cast<uint16_t>(length - 1);
        if (!readFully(scratch_.pdu, scratch_.size)) return nullptr;
        return &scratch_;
    }
    bool send(const modbus::Frame& frame) override {
        if (client_ < 0) return false;
        uint8_t header[7];
        header[0] = static_cast<uint8_t>(frame.transactionId >> 8);
        header[1] = static_cast<uint8_t>(frame.transactionId & 0xFF);
        header[2] = 0; header[3] = 0;
        const uint16_t length = static_cast<uint16_t>(frame.size + 1);
        header[4] = static_cast<uint8_t>(length >> 8);
        header[5] = static_cast<uint8_t>(length & 0xFF);
        header[6] = frame.unit;
        return writeFully(header, 7) && writeFully(frame.pdu, frame.size);
    }
    bool usesTransactionIds() const override { return true; }
  private:
    bool readFully(uint8_t* data, size_t size) {
        size_t done = 0;
        while (done < size) {
            const ssize_t n = recv(client_, data + done, size - done, 0);
            if (n <= 0) return false;
            done += static_cast<size_t>(n);
        }
        return true;
    }
    bool writeFully(const uint8_t* data, size_t size) {
        size_t done = 0;
        while (done < size) {
            const ssize_t n = ::send(client_, data + done, size - done, 0);
            if (n <= 0) return false;
            done += static_cast<size_t>(n);
        }
        return true;
    }
    uint16_t port_;
    int listen_ = -1;
    int client_ = -1;
    modbus::Frame scratch_;
};

int main(int argc, char** argv) {
    const uint16_t port = (argc > 1) ? static_cast<uint16_t>(std::atoi(argv[1])) : 15020;
    uint16_t holdingValues[4] = {1234, 0, 0, 0};
    uint16_t coilValues[8] = {0};
    modbus::RegisterBank::Block blocks[2];
    modbus::RegisterBank bank(blocks, 2);
    bank.addBlock(modbus::Area::Holding, 0, holdingValues, 4);
    bank.addBlock(modbus::Area::Coil, 0, coilValues, 8);
    PosixTcpPort port_(port);
    modbus::Server server(port_, bank, 0);
    if (!server.begin()) return 1;
    for (;;) server.task();
}
