#include <unity.h>
#include <stdint.h>
#include <vector>
#include <string.h>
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
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    Server server(slavePort, bank, 1);
    Client client(masterPort, &clockNow, 1000);
    masterPort.begin();
    TEST_ASSERT_TRUE(server.begin());

    uint16_t value = 0;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    server.task();
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);
}



static void feedAsciiPdu(FakeStream& stream, uint16_t pduSize) {
    std::vector<uint8_t> bytes(pduSize + 1, 0);  // address + PDU
    bytes[0] = 1;
    bytes[1] = 0x10;
    uint8_t sum = 0;
    for (uint8_t b : bytes) sum = static_cast<uint8_t>(sum + b);
    bytes.push_back(static_cast<uint8_t>(-sum));
    static const char digits[] = "0123456789ABCDEF";
    stream.rx.push_back(':');
    for (uint8_t b : bytes) {
        stream.rx.push_back(static_cast<uint8_t>(digits[b >> 4]));
        stream.rx.push_back(static_cast<uint8_t>(digits[b & 15]));
    }
    stream.rx.push_back('\r');
    stream.rx.push_back('\n');
}

static void test_ascii_pdu_limit() {
    FakeStream okStream;
    AsciiPort okPort(okStream);
    okPort.begin();
    feedAsciiPdu(okStream, 253);
    okPort.task();
    Frame* frame = okPort.receive();
    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_EQUAL_UINT16(253, frame->size);

    FakeStream badStream;
    AsciiPort badPort(badStream);
    badPort.begin();
    feedAsciiPdu(badStream, 254);
    badPort.task();
    TEST_ASSERT_NULL(badPort.receive());
    TEST_ASSERT_TRUE(badPort.stats().framingErrors > 0);
}


static void test_ascii_two_frames_one_task_keeps_first() {
    FakeStream stream;
    AsciiPort port(stream);
    port.begin();
    feedAsciiPdu(stream, 1);
    feedAsciiPdu(stream, 1);
    port.task();
    Frame* frame = port.receive();
    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_EQUAL_UINT16(1, frame->size);
    TEST_ASSERT_EQUAL_UINT32(0, port.stats().overrunErrors);
    TEST_ASSERT_NULL(port.receive());
    port.task();  // the second frame was preserved
    frame = port.receive();
    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_EQUAL_UINT16(1, frame->size);
    TEST_ASSERT_NULL(port.receive());
}

static void test_ascii_delimiter_change() {
    FakeStream masterStream;
    FakeStream slaveStream;
    masterStream.peer = &slaveStream;
    slaveStream.peer = &masterStream;
    AsciiPort masterPort(masterStream);
    AsciiPort slavePort(slaveStream);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x4321);
    Server server(slavePort, bank, 1);
    Client client(masterPort, &clockNow, 1000);
    masterPort.begin();
    TEST_ASSERT_TRUE(server.begin());

    uint16_t result = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.diagnostics(1, 3, 0x3B00, &result, &onResponse, nullptr));
    server.task();
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(server.state().asciiDelimiter == ';');

    masterPort.setAsciiDelimiter(';');
    slavePort.setAsciiDelimiter(';');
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
    TEST_ASSERT_NULL(port.receive());
    TEST_ASSERT_TRUE(port.stats().crcErrors > 0);
}

static void test_ascii_cr_only_before_delimiter() {
    FakeStream stream;
    AsciiPort port(stream);
    port.begin();
    feedAsciiPdu(stream, 5);
    stream.rx.insert(stream.rx.begin() + 3, static_cast<uint8_t>('\r'));
    port.task();
    TEST_ASSERT_NULL(port.receive());
    TEST_ASSERT_TRUE(port.stats().framingErrors > 0);

    FakeStream nibbleStream;
    AsciiPort nibblePort(nibbleStream);
    nibblePort.begin();
    feedAsciiPdu(nibbleStream, 5);
    nibbleStream.rx.insert(nibbleStream.rx.begin() + 2,
                           static_cast<uint8_t>('\r'));
    nibblePort.task();
    TEST_ASSERT_NULL(nibblePort.receive());
}

// MODBUS over Serial Line V1.02, 2.5.2: each byte is two hex characters; a
// frame with a half byte left before CR LF is malformed, even if the LRC of
// the whole bytes is right.
static void test_ascii_half_byte_is_rejected() {
    FakeStream stream;
    AsciiPort port(stream);
    port.begin();
    const char odd[] = ":010300000001FB0\r\n";
    for (const char* p = odd; *p; ++p) stream.rx.push_back(static_cast<uint8_t>(*p));
    port.task();
    TEST_ASSERT_NULL(port.receive());
    TEST_ASSERT_TRUE(port.stats().framingErrors > 0);

    FakeStream good;
    AsciiPort goodPort(good);
    goodPort.begin();
    const char even[] = ":010300000001FB\r\n";
    for (const char* p = even; *p; ++p) good.rx.push_back(static_cast<uint8_t>(*p));
    goodPort.task();
    TEST_ASSERT_NOT_NULL(goodPort.receive());
}

// SL 2.5.2.1: each byte is two characters.  If one character in the middle cannot
// be written, the frame did not go out and send() reports it.
class FailingStream : public FakeStream {
  public:
    size_t write(uint8_t value) override {
        if (++count == failAt) return 0;
        return FakeStream::write(value);
    }
    using FakeStream::write;
    int count = 0;
    int failAt = 0;
};

static void test_ascii_send_fails_when_a_character_is_not_written() {
    FailingStream stream;
    FakeStream sink;
    stream.peer = &sink;
    stream.failAt = 4;                      // ':' + unit (2) + first PDU char
    AsciiPort port(stream);
    Frame f;
    f.unit = 1;
    f.size = 5;
    f.pdu[0] = 0x03; f.pdu[1] = 0; f.pdu[2] = 0; f.pdu[3] = 0; f.pdu[4] = 1;
    TEST_ASSERT_FALSE(port.send(f));
    TEST_ASSERT_EQUAL_UINT32(0, port.stats().txFrames);
}

static void test_ascii_de_polarity() {
    extern int g_rtuLastPinValue;
    extern int g_rtuLastPinNumber;
    Frame frame;
    frame.unit = 1;
    frame.size = 1;
    frame.pdu[0] = 0x03;

    FakeStream high;
    high.peer = &high;
    AsciiPort activeHigh(high, 4, DePolarity::ActiveHigh, 9600);
    TEST_ASSERT_TRUE(activeHigh.begin());
    TEST_ASSERT_EQUAL_INT(4, g_rtuLastPinNumber);
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);
    TEST_ASSERT_TRUE(activeHigh.send(frame));
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);

    FakeStream low;
    low.peer = &low;
    AsciiPort activeLow(low, 8, DePolarity::ActiveLow, 9600);
    TEST_ASSERT_TRUE(activeLow.begin());
    TEST_ASSERT_EQUAL_INT(8, g_rtuLastPinNumber);
    TEST_ASSERT_EQUAL_INT(1, g_rtuLastPinValue);
    TEST_ASSERT_TRUE(activeLow.send(frame));
    TEST_ASSERT_EQUAL_INT(1, g_rtuLastPinValue);
}

// A11-4: AsciiPort needed the same RE handling as RtuPort.  With /RE left floating the
// receiver can stay off and the port hears nothing while transmitting perfectly.
static void test_ascii_receiver_enable_follows_de() {
    extern unsigned long g_rtuPinWrites;
    extern int g_rtuLastPinValue;
    extern int g_rtuLastPinNumber;
    Frame frame;
    frame.unit = 1;
    frame.size = 1;
    frame.pdu[0] = 0x03;

    FakeStream stream;
    stream.peer = &stream;
    AsciiPort port(stream, 9, DePolarity::ActiveHigh, 9600);
    port.setReceiverEnablePin(10);          // MAX485: /RE active low
    TEST_ASSERT_EQUAL_INT(10, port.receiverEnablePin());

    g_rtuPinWrites = 0;
    TEST_ASSERT_TRUE(port.begin());
    // begin() drives both lines to receive: DE low, /RE low.
    TEST_ASSERT_EQUAL_UINT32(2, g_rtuPinWrites);
    TEST_ASSERT_EQUAL_INT(10, g_rtuLastPinNumber);
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);

    TEST_ASSERT_TRUE(port.send(frame));
    // send() drives both on the way out and both again on the way back.
    TEST_ASSERT_EQUAL_UINT32(6, g_rtuPinWrites);
    TEST_ASSERT_EQUAL_INT(0, g_rtuLastPinValue);
}

static void test_ascii_receiver_enable_can_be_active_high() {
    extern int g_rtuLastPinValue;
    FakeStream stream;
    stream.peer = &stream;
    AsciiPort port(stream, 9, DePolarity::ActiveHigh, 9600);
    port.setReceiverEnablePin(10, true);    // inverted module
    TEST_ASSERT_TRUE(port.begin());
    TEST_ASSERT_EQUAL_INT(1, g_rtuLastPinValue);
}

// A sent frame is ':' + unit (2) + PDU (2 per byte) + LRC (2) + CR + LF: 2 x size + 7
// characters.  A ':' in the middle of a frame starts a new one (Serial Line V1.02,
// 2.5.2.1) and the abandoned frame counts as a framing error (sixth external review).
static void test_ascii_tx_bytes_and_restart_on_colon() {
    FakeStream out;
    FakeStream sink;
    out.peer = &sink;
    AsciiPort tx(out);
    tx.begin();
    Frame f;
    f.unit = 1;
    f.size = 5;
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    memcpy(f.pdu, pdu, sizeof(pdu));
    TEST_ASSERT_TRUE(tx.send(f));
    TEST_ASSERT_EQUAL_UINT32(sink.rx.size(), tx.stats().txBytes);
    TEST_ASSERT_EQUAL_UINT32(5U * 2U + 7U, tx.stats().txBytes);

    FakeStream in;
    AsciiPort rx(in);
    rx.begin();
    const char* abandoned = ":0103";
    in.rx.insert(in.rx.end(), abandoned, abandoned + 5);
    in.rx.insert(in.rx.end(), sink.rx.begin(), sink.rx.end());   // a whole frame after it
    rx.task();
    TEST_ASSERT_NOT_NULL(rx.receive());
    TEST_ASSERT_EQUAL_UINT32(1, rx.stats().framingErrors);
}

#if defined(ARDUINO)
void setup() {}
void loop() {}
#else
int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_ascii_to_ascii_read_holding);
    RUN_TEST(test_ascii_pdu_limit);
    RUN_TEST(test_ascii_two_frames_one_task_keeps_first);
    RUN_TEST(test_ascii_delimiter_change);
    RUN_TEST(test_ascii_bad_lrc_is_ignored);
    RUN_TEST(test_ascii_cr_only_before_delimiter);
    RUN_TEST(test_ascii_half_byte_is_rejected);
    RUN_TEST(test_ascii_send_fails_when_a_character_is_not_written);
    RUN_TEST(test_ascii_de_polarity);
    RUN_TEST(test_ascii_receiver_enable_follows_de);
    RUN_TEST(test_ascii_receiver_enable_can_be_active_high);
    RUN_TEST(test_ascii_tx_bytes_and_restart_on_colon);
    return UNITY_END();
}
#endif
