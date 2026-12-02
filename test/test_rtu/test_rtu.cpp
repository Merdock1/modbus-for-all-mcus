#include <unity.h>
#include <stdint.h>
#include <vector>
#include <modbus/Modbus.h>
#include <modbus/RtuPort.h>

using namespace modbus;

class FakeStream : public Stream {
  public:
    int available() override { return static_cast<int>(rx.size() - pos); }
    int read() override {
        if (pos >= rx.size()) return -1;
        return rx[pos++];
    }
    size_t write(uint8_t value) override {
        if (!peer) return 0;
        peer->rx.push_back(value);
        return 1;
    }
    using Stream::write;
    size_t write(const uint8_t* data, size_t size) override {
        if (!peer) return 0;
        peer->rx.insert(peer->rx.end(), data, data + size);
        return size;
    }
    void flush() override {}
    void reset() { rx.clear(); pos = 0; }
    FakeStream* peer = nullptr;
    std::vector<uint8_t> rx;
    size_t pos = 0;
};

static uint32_t g_now = 1000;
static unsigned long clockNow() { return g_now; }
static bool g_called = false;
static Result g_result = Result::Ok;
static void onResponse(void*, Result result, const Frame&) {
    g_called = true;
    g_result = result;
}

void setUp() {
    g_modbusMicros = 1000;
    g_now = 1000;
    g_called = false;
    g_result = Result::Ok;
}
void tearDown() {}

static void advance(unsigned long us) { g_modbusMicros += us; g_now += static_cast<uint32_t>(us); }

static void test_rtu_to_rtu_read_holding() {
    FakeStream masterStream;
    FakeStream slaveStream;
    masterStream.peer = &slaveStream;
    slaveStream.peer = &masterStream;

    RtuPort masterPort(masterStream, -1, true, 9600);
    RtuPort slavePort(slaveStream, -1, true, 9600);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    Server server(slavePort, bank, 1);
    Client client(masterPort, &clockNow, 1000);

    masterPort.begin();
    slavePort.begin();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));

    // Let RtuPort read the bytes, then let t3.5 expire.
    slavePort.task();
    advance(5000);
    server.task();
    masterPort.task();
    advance(5000);
    client.task();

    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);
}


static void test_rtu_oversize_frame_is_rejected() {
    FakeStream masterStream;
    FakeStream slaveStream;
    masterStream.peer = &slaveStream;
    slaveStream.peer = &masterStream;
    RtuPort slavePort(slaveStream, -1, true, 9600);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    Server server(slavePort, bank, 1);
    slavePort.begin();

    // 257-byte ADU: one address + 254 PDU bytes + two CRC bytes.
    for (uint16_t i = 0; i < 257; ++i) slaveStream.rx.push_back(0x01);
    slavePort.task();
    advance(5000);
    server.task();
    Frame frame;
    TEST_ASSERT_FALSE(slavePort.receive(frame));
    TEST_ASSERT_TRUE(slavePort.stats().framingErrors > 0);
    TEST_ASSERT_TRUE(slavePort.stats().overrunErrors > 0);
}


static void test_rtu_random_bytes_do_not_crash() {
    FakeStream stream;
    RtuPort port(stream, -1, true, 9600);
    port.begin();
    uint32_t seed = 0xCAFEBABE;
    for (uint16_t i = 0; i < 5000; ++i) {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        const uint8_t count = static_cast<uint8_t>(seed % 40U);
        for (uint8_t j = 0; j < count; ++j) {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            stream.rx.push_back(static_cast<uint8_t>(seed));
        }
        port.task();
        advance(5000);
        port.task();
        Frame frame;
        while (port.receive(frame)) { }
        stream.rx.clear();
        stream.pos = 0;
    }
    TEST_ASSERT_TRUE(port.stats().rxBytes > 0);
}

static void test_rtu_bad_crc_is_ignored() {
    FakeStream masterStream;
    FakeStream slaveStream;
    masterStream.peer = &slaveStream;
    slaveStream.peer = &masterStream;
    RtuPort slavePort(slaveStream, -1, true, 9600);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    Server server(slavePort, bank, 1);
    slavePort.begin();

    const uint8_t bad[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00};
    for (uint8_t byte : bad) slaveStream.rx.push_back(byte);
    slavePort.task();
    advance(5000);
    server.task();
    TEST_ASSERT_TRUE(masterStream.rx.empty());
    TEST_ASSERT_EQUAL_UINT32(1, slavePort.stats().crcErrors);
}

#if defined(ARDUINO)
void setup() {}
void loop() {}
#else
int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_rtu_to_rtu_read_holding);
    RUN_TEST(test_rtu_oversize_frame_is_rejected);
    RUN_TEST(test_rtu_random_bytes_do_not_crash);
    RUN_TEST(test_rtu_bad_crc_is_ignored);
    return UNITY_END();
}
#endif
