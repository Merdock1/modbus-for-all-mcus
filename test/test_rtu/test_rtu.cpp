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
    TEST_ASSERT_TRUE(server.begin());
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
    TEST_ASSERT_TRUE(server.begin());

    // 257-byte ADU: one address + 254 PDU bytes + two CRC bytes.
    for (uint16_t i = 0; i < 257; ++i) slaveStream.rx.push_back(0x01);
    slavePort.task();
    advance(5000);
    server.task();
    TEST_ASSERT_NULL(slavePort.receive());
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
        while (port.receive()) { }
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
    TEST_ASSERT_TRUE(server.begin());

    const uint8_t bad[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00};
    for (uint8_t byte : bad) slaveStream.rx.push_back(byte);
    slavePort.task();
    advance(5000);
    server.task();
    TEST_ASSERT_TRUE(masterStream.rx.empty());
    TEST_ASSERT_EQUAL_UINT32(1, slavePort.stats().crcErrors);
}

static uint16_t modbusCrc(const uint8_t* data, uint16_t length) {
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; ++b) {
            crc = (crc & 1U) ? static_cast<uint16_t>((crc >> 1) ^ 0xA001U)
                             : static_cast<uint16_t>(crc >> 1);
        }
    }
    return crc;
}

static void test_rtu_pending_frame_is_not_overwritten() {
    FakeStream stream;
    RtuPort port(stream, -1, true, 9600);
    StaticBank<16, 2> bank;
    bank.add(holding(0), 0, 10);
    Server server(port, bank, 1);
    TEST_ASSERT_TRUE(server.begin());

    // A frame for another slave, already complete in the UART buffer.
    uint8_t foreign[8] = {2, 0x06, 0x00, 0x07, 0x00, 0x63, 0, 0};
    const uint16_t foreignCrc = modbusCrc(foreign, 6);
    foreign[6] = static_cast<uint8_t>(foreignCrc & 0xFF);
    foreign[7] = static_cast<uint8_t>(foreignCrc >> 8);
    stream.rx.insert(stream.rx.end(), foreign, foreign + sizeof(foreign));
    server.task();

    // While that frame waits for t3.5, the next request starts arriving.
    advance(6000);
    uint8_t request[8] = {1, 0x06, 0x00, 0x01, 0x00, 0x05, 0, 0};
    const uint16_t requestCrc = modbusCrc(request, 6);
    request[6] = static_cast<uint8_t>(requestCrc & 0xFF);
    request[7] = static_cast<uint8_t>(requestCrc >> 8);
    stream.rx.insert(stream.rx.end(), request, request + 4);
    server.task();

    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(7), value));
    TEST_ASSERT_EQUAL_HEX16(0, value);  // foreign write must never be applied
    TEST_ASSERT_EQUAL_UINT32(0, server.stats().requests);

    advance(6000);
    stream.rx.insert(stream.rx.end(), request + 4, request + 8);
    server.task();
    advance(6000);
    server.task();
    TEST_ASSERT_TRUE(bank.read(holding(1), value));
    TEST_ASSERT_EQUAL_HEX16(5, value);
    TEST_ASSERT_EQUAL_UINT32(1, server.stats().requests);
}

// R8-1: a sketch whose loop() is slower than one character must still receive
// whole frames.  Bytes arrive one character at a time and task() is called
// every `loopUs`; before the fix, a loop of 1..5 ms at 9600 dropped the frame.
static void run_frame_with_slow_loop(uint32_t baud, unsigned long loopUs) {
    FakeStream stream;
    RtuPort port(stream, -1, true, baud);
    StaticBank<16, 2> bank;
    bank.add(holding(0), 0x1234, 1);
    Server server(port, bank, 1);
    TEST_ASSERT_TRUE(server.begin());

    FakeStream answer;          // peer that receives the reply
    stream.peer = &answer;
    uint8_t request[8] = {1, 0x03, 0x00, 0x00, 0x00, 0x01, 0, 0};
    const uint16_t requestCrc = modbusCrc(request, 6);
    request[6] = static_cast<uint8_t>(requestCrc & 0xFF);
    request[7] = static_cast<uint8_t>(requestCrc >> 8);

    // One character is 11 bits at this rate; feed the frame at that speed and
    // call task() once per loop period in between.
    const unsigned long charUs = 11000000UL / baud;
    size_t next = 0;
    for (unsigned long elapsed = 0; elapsed < charUs * (sizeof(request) + 6);
         elapsed += loopUs) {
        while (next < sizeof(request) && elapsed >= charUs * (next + 1)) {
            stream.rx.push_back(request[next++]);
        }
        server.task();
        advance(loopUs);
    }
    for (; next < sizeof(request); ++next) stream.rx.push_back(request[next]);
    // Let t3.5 elapse with an empty buffer so the frame is closed.
    advance(50000);
    server.task();

    TEST_ASSERT_EQUAL_UINT32(1, server.stats().requests);
    TEST_ASSERT_EQUAL_UINT32(0, port.stats().framingErrors);
    TEST_ASSERT_EQUAL_UINT32(0, port.stats().crcErrors);
    // The answer goes to the peer's rx buffer as raw RTU bytes.
    TEST_ASSERT_TRUE(stream.peer != nullptr);
    TEST_ASSERT_TRUE(stream.peer->rx.size() >= 7);
}

static void test_rtu_slow_loop_still_receives_9600() {
    for (unsigned long loopUs : {100UL, 1000UL, 2000UL, 5000UL, 10000UL}) {
        run_frame_with_slow_loop(9600, loopUs);
    }
}

static void test_rtu_slow_loop_still_receives_115200() {
    for (unsigned long loopUs : {50UL, 200UL, 500UL, 1000UL}) {
        run_frame_with_slow_loop(115200, loopUs);
    }
}

// MODBUS over Serial Line V1.02, 2.5.1.1: above 19200 Bps the inter-character
// time-out is the fixed 750 us the document recommends, not 1.5 characters.
// At 115200 a character lasts 95 us: a 400 us pause between two bytes is over
// 1.5 characters (143 us) and under 750 us, so the frame is still one frame.
// A pause of 900 us is over the limit: the frame is broken and discarded.
static void run_frame_with_pause(unsigned long pauseUs, bool expectServed) {
    g_modbusMicros = 0;
    FakeStream stream;
    RtuPort port(stream, -1, true, 115200);
    StaticBank<16, 2> bank;
    bank.add(holding(0), 0x1234, 1);
    Server server(port, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    FakeStream answer;
    stream.peer = &answer;
    uint8_t request[8] = {1, 0x03, 0x00, 0x00, 0x00, 0x01, 0, 0};
    const uint16_t requestCrc = modbusCrc(request, 6);
    request[6] = static_cast<uint8_t>(requestCrc & 0xFF);
    request[7] = static_cast<uint8_t>(requestCrc >> 8);
    stream.rx.insert(stream.rx.end(), request, request + 4);
    server.task();
    advance(pauseUs);
    server.task();                       // sees the silence with the buffer empty
    stream.rx.insert(stream.rx.end(), request + 4, request + 8);
    server.task();
    advance(50000);                      // t3.5 with an empty buffer closes the frame
    server.task();
    TEST_ASSERT_EQUAL_UINT32(expectServed ? 1 : 0, server.stats().requests);
    TEST_ASSERT_EQUAL_UINT32(expectServed ? 0 : 1, port.stats().framingErrors);
}

static void test_rtu_t1_5_is_750us_above_19200() {
    run_frame_with_pause(400, true);
    run_frame_with_pause(900, false);
}

static void test_rtu_send_waits_t3_5_after_tx() {
    FakeStream master;
    FakeStream slave;
    master.peer = &slave;
    RtuPort port(master, -1, true, 9600);
    TEST_ASSERT_TRUE(port.begin());
    Frame frame;
    frame.unit = 1;
    frame.size = 1;
    frame.pdu[0] = 0x03;
    g_modbusMicros = 1000;
    TEST_ASSERT_TRUE(port.send(frame));
    const unsigned long firstEnd = g_modbusMicros;
    TEST_ASSERT_TRUE(port.send(frame));
    TEST_ASSERT_TRUE(g_modbusMicros - firstEnd >= 4000);
}


// The library must not reconfigure a pin the UART is using: pinMode() on it
// detaches the peripheral (ESP32 leaves the pin matrix, STM32 leaves the
// alternate function) and the link goes silent.  This test locks that in.
static void test_rtu_does_not_touch_uart_pins() {
    extern unsigned long g_rtuPinModes;
    FakeStream stream;
    RtuPort port(stream, -1, true, 9600);
    g_rtuPinModes = 0;
    TEST_ASSERT_TRUE(port.begin());
    TEST_ASSERT_EQUAL_UINT32(0, g_rtuPinModes);   // no pin is configured at all
}


// A MAX485 module that brings DE and RE out separately: RE must follow DE, because
// RE is active low and DE is active high, so one level means "transmit" for both.
// Without this the caller has to bridge the pins, and a floating RE leaves the
// receiver undefined -- measured on a Nano with a MAX485, RO never reached the MCU.
static void test_rtu_receiver_enable_follows_de() {
    extern unsigned long g_rtuPinWrites;
    extern int g_rtuLastPinValue;
    extern int g_rtuLastPinNumber;
    Frame frame;
    frame.unit = 1;
    frame.size = 1;
    frame.pdu[0] = 0x03;

    FakeStream stream;
    stream.peer = &stream;
    RtuPort port(stream, 9, DePolarity::ActiveHigh, 9600);
    port.setReceiverEnablePin(10);          // MAX485: RE active low
    TEST_ASSERT_EQUAL_INT(10, port.receiverEnablePin());
    g_rtuPinWrites = 0;
    TEST_ASSERT_TRUE(port.begin());

    // Idle: receiving, so DE low and RE low.
    TEST_ASSERT_EQUAL_INT(10, g_rtuLastPinNumber);
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);

    // Before send: DE and RE were driven once each by begin().
    TEST_ASSERT_EQUAL_UINT32(2, g_rtuPinWrites);
    TEST_ASSERT_TRUE(port.send(frame));
    // send() must drive both pins on the way out and both again on the way back,
    // so four writes and never only the DE pin.
    TEST_ASSERT_EQUAL_UINT32(6, g_rtuPinWrites);
    TEST_ASSERT_EQUAL_INT(10, g_rtuLastPinNumber);
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);
}

static void test_rtu_receiver_enable_can_be_active_high() {
    extern int g_rtuLastPinValue;
    FakeStream stream;
    RtuPort port(stream, 9, DePolarity::ActiveHigh, 9600);
    port.setReceiverEnablePin(10, true);    // inverted module
    TEST_ASSERT_TRUE(port.begin());
    // Receiving with an active-high RE means driving it high.
    TEST_ASSERT_EQUAL_INT(1, g_rtuLastPinValue);
}

static void test_rtu_de_polarity() {
    extern unsigned long g_rtuPinWrites;
    extern int g_rtuLastPinValue;
    extern int g_rtuLastPinNumber;
    Frame frame;
    frame.unit = 1;
    frame.size = 1;
    frame.pdu[0] = 0x03;

    FakeStream high;
    RtuPort activeHigh(high, 5, DePolarity::ActiveHigh, 9600);
    high.peer = &high;  // loopback is not used; a peer keeps write() happy
    TEST_ASSERT_TRUE(activeHigh.begin());
    TEST_ASSERT_EQUAL_INT(5, g_rtuLastPinNumber);
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);  // idle low before transmitting
    TEST_ASSERT_TRUE(activeHigh.send(frame));
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);  // back to idle low after

    FakeStream low;
    RtuPort activeLow(low, 6, DePolarity::ActiveLow, 9600);
    low.peer = &low;
    TEST_ASSERT_TRUE(activeLow.begin());
    TEST_ASSERT_EQUAL_INT(6, g_rtuLastPinNumber);
    TEST_ASSERT_EQUAL_INT(1, g_rtuLastPinValue);  // idle high before transmitting
    TEST_ASSERT_TRUE(activeLow.send(frame));
    TEST_ASSERT_EQUAL_INT(1, g_rtuLastPinValue);  // back to idle high after

    // The bool constructor keeps its meaning: true == ActiveHigh.
    FakeStream legacy;
    RtuPort legacyPort(legacy, 7, true, 9600);
    TEST_ASSERT_TRUE(legacyPort.begin());
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);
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
    RUN_TEST(test_rtu_pending_frame_is_not_overwritten);
    RUN_TEST(test_rtu_slow_loop_still_receives_9600);
    RUN_TEST(test_rtu_slow_loop_still_receives_115200);
    RUN_TEST(test_rtu_t1_5_is_750us_above_19200);
    RUN_TEST(test_rtu_send_waits_t3_5_after_tx);
    RUN_TEST(test_rtu_does_not_touch_uart_pins);
    RUN_TEST(test_rtu_receiver_enable_follows_de);
    RUN_TEST(test_rtu_receiver_enable_can_be_active_high);
    RUN_TEST(test_rtu_de_polarity);
    return UNITY_END();
}
#endif
