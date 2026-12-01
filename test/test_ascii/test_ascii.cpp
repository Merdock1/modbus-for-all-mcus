#include <unity.h>
#include <stdint.h>
#include <vector>
#include <modbus/Modbus.h>
#include <modbus/AsciiPort.h>

using namespace modbus;

class FakeStream : public Stream {
  public:
    int available() override { return static_cast<int>(rx.size() - pos); }
    int read() override { return pos < rx.size() ? rx[pos++] : -1; }
    size_t write(uint8_t value) override { if (!peer) return 0; peer->rx.push_back(value); return 1; }
    using Stream::write;
    size_t write(const uint8_t* data, size_t size) override {
        if (!peer) return 0;
        peer->rx.insert(peer->rx.end(), data, data + size);
        return size;
    }
    void flush() override {}
    FakeStream* peer = nullptr;
    std::vector<uint8_t> rx;
    size_t pos = 0;
};

static uint32_t g_now = 1000;
static unsigned long clockNow() { return g_now; }
static bool g_called = false;
static Result g_result = Result::Ok;
static void onResponse(void*, Result result, const Frame&) { g_called = true; g_result = result; }

void setUp() {
    g_now = 1000;
    g_called = false;
    g_result = Result::Ok;
}
void tearDown() {}

static void test_ascii_to_ascii_read_holding() {
    FakeStream masterStream;
    FakeStream slaveStream;
    masterStream.peer = &slaveStream;
    slaveStream.peer = &masterStream;
    AsciiPort masterPort(masterStream);
    AsciiPort slavePort(slaveStream);
    RegisterBank bank;
    bank.add(holding(0), 0x1234);
    Server server(slavePort, bank, 1);
    Client client(masterPort, &clockNow, 1000);
    masterPort.begin();
    slavePort.begin();

    uint16_t value = 0;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    server.task();
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);
}


static void test_ascii_delimiter_change() {
    FakeStream masterStream;
    FakeStream slaveStream;
    masterStream.peer = &slaveStream;
    slaveStream.peer = &masterStream;
    AsciiPort masterPort(masterStream);
    AsciiPort slavePort(slaveStream);
    RegisterBank bank;
    bank.add(holding(0), 0x4321);
    Server server(slavePort, bank, 1);
    Client client(masterPort, &clockNow, 1000);
    masterPort.begin();
    slavePort.begin();

    uint16_t result = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.diagnostics(1, 3, ';', &result, &onResponse, nullptr));
    server.task();
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(server.state().asciiDelimiter == ';');

    masterPort.setAsciiDelimiter(';');
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    server.task();
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_HEX16(0x4321, value);
}

static void test_ascii_bad_lrc_is_ignored() {
    FakeStream stream;
    AsciiPort port(stream);
    port.begin();
    const char bad[] = ":01030000000100\r\n";
    for (const char* p = bad; *p; ++p) stream.rx.push_back(static_cast<uint8_t>(*p));
    port.task();
    Frame frame;
    TEST_ASSERT_FALSE(port.receive(frame));
    TEST_ASSERT_TRUE(port.stats().crcErrors > 0);
}

#if defined(ARDUINO)
void setup() {}
void loop() {}
#else
int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ascii_to_ascii_read_holding);
    RUN_TEST(test_ascii_delimiter_change);
    RUN_TEST(test_ascii_bad_lrc_is_ignored);
    return UNITY_END();
}
#endif
