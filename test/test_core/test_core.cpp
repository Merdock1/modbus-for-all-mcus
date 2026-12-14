#include <unity.h>
#include <stdint.h>
#include <string.h>
#include <vector>
#include <deque>
#include <modbus/Modbus.h>

using namespace modbus;

static uint32_t g_now = 1000;
static unsigned long now() { return g_now; }

class FakePort : public Port {
  public:
    explicit FakePort(bool transactional = false, bool serial = false)
        : transactional_(transactional), serial_(serial) {}
    bool begin() override { return true; }
    void task() override {}
    Frame* receive() override {
        if (rx.empty()) return nullptr;
        current_ = rx.front();
        rx.erase(rx.begin());
        return &current_;
    }
    bool send(const Frame& frame) override {
        if (failSend) return false;
        tx.push_back(frame);
        return true;
    }
    bool usesTransactionIds() const override { return transactional_; }
    bool connected() override { return connected_; }
    const PortStats& stats() const override { return st; }
    void resetStats() override { st = PortStats(); }
    bool isSerialLine() const override { return serial_; }
    void setSerial(bool serial) { serial_ = serial; }
    void setConnected(bool value) { connected_ = value; }
    void setFailSend(bool value) { failSend = value; }
    void push(const Frame& frame) { rx.push_back(frame); }
    std::vector<Frame> rx;
    std::vector<Frame> tx;
    PortStats st;
  private:
    bool transactional_;
    bool serial_ = false;
    bool connected_ = true;
    bool failSend = false;
    Frame current_;
};

class PeerPort : public FakePort {
  public:
    PeerPort() : FakePort(false, true) {}
    bool peerInfo(uint32_t, PeerInfo& info) override {
        strcpy(info.address, "192.168.1.9");
        info.port = 1502;
        info.connection = 3;
        info.secure = true;
        info.role = 7;
        return true;
    }
};

class AsciiFakePort : public FakePort {
  public:
    AsciiFakePort() : FakePort(false, true) {}
    bool isAsciiLine() const override { return true; }
};

class FailingPort : public FakePort {
  public:
    FailingPort() : FakePort(true) {}
    bool send(const Frame&) override { return false; }
};

// Most service tests need a started server; MF-04 has its own test that uses
// the base Server without calling begin().
class StartedServer : public Server {
  public:
    StartedServer(Port& port, RegisterBank& bank, uint8_t unit = 1,
                  DeviceHooks* hooks = nullptr)
        : Server(port, bank, unit, hooks) {
        TEST_ASSERT_TRUE(begin());
    }
};


class LoopbackPort : public Port {
  public:
    explicit LoopbackPort(bool transactional = false) : transactional_(transactional) {}
    bool begin() override { return true; }
    void task() override {}
    Frame* receive() override {
        if (queue.empty()) return nullptr;
        current_ = queue.front();
        queue.pop_front();
        return &current_;
    }
    bool send(const Frame& frame) override {
        if (!peer) return false;
        peer->queue.push_back(frame);
        return true;
    }
    bool usesTransactionIds() const override { return transactional_; }
    void inject(const Frame& frame) { queue.push_back(frame); }
    LoopbackPort* peer = nullptr;
    std::deque<Frame> queue;
  private:
    bool transactional_;
    bool serial_ = false;
    bool connected_ = true;
    Frame current_;
};

static Frame request(uint8_t unit, const uint8_t* pdu, uint16_t size) {
    Frame f;
    f.unit = unit;
    f.size = size;
    if (size != 0) memcpy(f.pdu, pdu, size);  // memcpy(dst, nullptr, 0) is undefined
    return f;
}

static Frame response(uint8_t unit, uint16_t tid, const uint8_t* pdu, uint16_t size) {
    Frame f;
    f.unit = unit;
    f.transactionId = tid;
    f.size = size;
    if (size != 0) memcpy(f.pdu, pdu, size);  // memcpy(dst, nullptr, 0) is undefined
    f.response = true;
    return f;
}


class TestHooks : public DeviceHooks {
  public:
    uint16_t lastFileValues[8] = {0};
    uint16_t lastFileLength = 0;
    Result readFile(uint16_t, uint16_t, uint16_t length, uint16_t* values) override {
        for (uint16_t i = 0; i < length; ++i) values[i] = static_cast<uint16_t>(0x1000 + i);
        return Result::Ok;
    }
    Result writeFile(uint16_t, uint16_t, uint16_t length, const uint16_t* values) override {
        lastFileLength = length;
        for (uint16_t i = 0; i < length; ++i) lastFileValues[i] = values[i];
        return Result::Ok;
    }
    Result readFifo(uint16_t, uint16_t* values, uint16_t& count) override {
        count = 3;
        values[0] = 0xAAAA;
        values[1] = 0xBBBB;
        values[2] = 0xCCCC;
        return Result::Ok;
    }
    uint8_t exceptionStatus() override { return 0x42; }
    Result diagnostics(uint16_t sub, uint16_t, uint16_t& out) override {
        if (sub == 0x0B) { out = 7; return Result::Ok; }
        return Result::IllegalFunction;
    }
    Result serverId(uint8_t* data, uint16_t& length) override {
        const char id[] = "DEV";
        memcpy(data, id, 3);
        length = 3;
        return Result::Ok;
    }
    const char* deviceId(uint8_t objectId) override {
        static const char* values[] = {"ACME", "P1", "1.2", "http://acme", "Product", "Model", "App"};
        return objectId < 7 ? values[objectId] : nullptr;
    }
};

static bool g_called = false;
static Result g_serverError = Result::Ok;
static Result g_result = Result::Ok;
static uint16_t g_read = 0;
static void onResponse(void*, Result result, const Frame&) {
    g_called = true;
    g_result = result;
}

static void onServerError(void*, Result result, const RequestInfo&) {
    g_serverError = result;
}

void setUp() {
    g_now = 1000;
    g_serverError = Result::Ok;
    g_called = false;
    g_result = Result::Ok;
    g_read = 0;
}
void tearDown() {}

static void test_server_read_holding() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);
    TEST_ASSERT_EQUAL_HEX16(0x1234, readU16(port.tx[0].pdu + 2));
    TEST_ASSERT_EQUAL_UINT16(4, port.tx[0].size);
}

static void test_server_set_unit_validation() {
    FakePort port(false, true);          // serial line: one real address only
    StaticBank<32, 16> bank;
    bank.add(holding(0), 0x1111);
    StartedServer server(port, bank, 1);
    TEST_ASSERT_FALSE(server.setUnit(0));    // wildcard is not a serial address
    TEST_ASSERT_FALSE(server.setUnit(248));  // reserved
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(9, pdu, sizeof(pdu)));  // still unit 1: ignored
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
    TEST_ASSERT_TRUE(server.setUnit(9));      // a valid change is applied
    port.push(request(9, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(9, port.tx[0].unit);
    // On TCP, unit 0 (answer every unit) remains valid.
    FakePort tcpPort(true);
    StaticBank<32, 16> tcpBank;
    StartedServer tcpServer(tcpPort, tcpBank, 1);
    TEST_ASSERT_TRUE(tcpServer.setUnit(0));
}

static void test_server_write_single() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(5), 0);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x06, 0x00, 0x05, 0xBE, 0xEF};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(5), value));
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, value);
    TEST_ASSERT_EQUAL_UINT8(0x06, port.tx[0].pdu[0]);
}


static void test_server_read_coils() {
    FakePort port;
    StaticBank<128, 32> bank;
    for (uint16_t i = 0; i < 10; ++i) bank.add(coil(i), (i % 3 == 0) ? 1 : 0);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x01, 0x00, 0x00, 0x00, 0x0A};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(2, port.tx[0].pdu[1]);
    TEST_ASSERT_EQUAL_UINT8(0x49, port.tx[0].pdu[2]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[3]);
}

static void test_server_write_multiple_registers() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0, 2);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x10, 0x00, 0x00, 0x00, 0x02, 0x04, 0x11, 0x11, 0x22, 0x22};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(0), value));
    TEST_ASSERT_EQUAL_HEX16(0x1111, value);
    TEST_ASSERT_TRUE(bank.read(holding(1), value));
    TEST_ASSERT_EQUAL_HEX16(0x2222, value);
    TEST_ASSERT_EQUAL_UINT8(0x10, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT16(5, port.tx[0].size);
}

static void test_client_read_coils_tcp() {
    FakePort port(true);
    Client client(port, &now, 1000);
    bool values[10] = {false};
    g_called = false;
    TEST_ASSERT_TRUE(client.readCoils(1, 0, 10, values, &onResponse, nullptr));
    const uint8_t pdu[] = {0x01, 0x02, 0x49, 0x02};
    port.push(response(1, port.tx[0].transactionId, pdu, sizeof(pdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(values[0]);
    TEST_ASSERT_FALSE(values[1]);
    TEST_ASSERT_TRUE(values[3]);
    TEST_ASSERT_TRUE(values[9]);
}

static void test_client_write_single() {
    FakePort port(true);
    Client client(port, &now, 1000);
    g_called = false;
    TEST_ASSERT_TRUE(client.writeSingle(1, 5, 0xBEEF, &onResponse, nullptr));
    const uint8_t pdu[] = {0x06, 0x00, 0x05, 0xBE, 0xEF};
    port.push(response(1, port.tx[0].transactionId, pdu, sizeof(pdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
}

static void test_server_missing_register_is_exception() {
    FakePort port;
    StaticBank<128, 32> bank;
    StartedServer server(port, bank, 1);
    server.onError(&onServerError);
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x83, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);
    TEST_ASSERT_EQUAL_UINT32(1, server.stats().exceptions);
    TEST_ASSERT_TRUE(g_serverError == Result::IllegalAddress);
}

static void test_client_read_holding_tcp() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    const uint16_t tid = port.tx[0].transactionId;
    const uint8_t pdu[] = {0x03, 0x02, 0x12, 0x34};
    port.push(response(1, tid, pdu, sizeof(pdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);
}

static void test_client_read_holding_rtu() {
    FakePort port(false);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    const uint8_t pdu[] = {0x03, 0x02, 0xCA, 0xFE};
    port.push(response(1, 0, pdu, sizeof(pdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_HEX16(0xCAFE, value);
}

static void test_client_timeout() {
    FakePort port(false);
    Client client(port, &now, 10);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    g_now += 11;
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Timeout);
    TEST_ASSERT_EQUAL_UINT32(1, client.stats().timeouts);
    TEST_ASSERT_TRUE(client.lastError() == Result::Timeout);
}




static void test_fc2b_object_ff_does_not_hang() {
    StaticBank<128, 32> bank;
    TestHooks hooks;
    const uint8_t pdu[] = {0x2B, 0x0E, 0x04, 0xFF};
    Frame frame = request(1, pdu, sizeof(pdu));
    Pdu::process(frame, bank, &hooks);
    TEST_ASSERT_EQUAL_UINT8(0xAB, frame.pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, frame.pdu[1]);
}

static void test_client_read_device_id_all_stops_without_progress() {
    FakePort port;
    Client client(port, &now, 1000);
    uint8_t buffer[64] = {0};
    uint16_t length = 123;
    g_called = false;
    g_result = Result::Ok;
    TEST_ASSERT_TRUE(client.readDeviceIdAll(1, 1, buffer, sizeof(buffer), &length,
                                            &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    // "More follows" with no object and next id 0: the page carries nothing
    // and does not advance, so the operation must end instead of looping.
    const uint8_t stuck[] = {0x2B, 0x0E, 0x01, 0x01, 0xFF, 0x00, 0x00};
    for (uint8_t i = 0; i < 8; ++i) {
        port.push(response(1, 0, stuck, sizeof(stuck)));
        client.task();
    }
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());   // it stopped asking
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
    TEST_ASSERT_EQUAL_UINT16(0, length);
    // The client is free again: another request is accepted.
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(2, 0, 1, &value, &onResponse, nullptr));
}

static void test_client_read_device_id_all_requires_advance() {
    FakePort port;
    Client client(port, &now, 1000);
    uint8_t buffer[64] = {0};
    uint16_t length = 0;
    g_called = false;
    g_result = Result::Ok;
    TEST_ASSERT_TRUE(client.readDeviceIdAll(1, 1, buffer, sizeof(buffer), &length,
                                            &onResponse, nullptr));
    // Page 1: one object, next id 2.
    const uint8_t page1[] = {0x2B, 0x0E, 0x01, 0x01, 0xFF, 0x02, 0x01,
                             0x00, 0x01, 'A'};
    port.push(response(1, 0, page1, sizeof(page1)));
    client.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());        // page 2 requested
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[1].pdu[3]);
    // Page 2 claims more data but points back to the same object: reject.
    const uint8_t repeated[] = {0x2B, 0x0E, 0x01, 0x01, 0xFF, 0x02, 0x01,
                                0x02, 0x01, 'B'};
    port.push(response(1, 0, repeated, sizeof(repeated)));
    client.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
}

static void test_client_read_device_id_all_two_pages() {
    FakePort port;
    Client client(port, &now, 1000);
    uint8_t buffer[64] = {0};
    uint16_t length = 0;
    g_called = false;
    g_result = Result::BadFrame;
    TEST_ASSERT_TRUE(client.readDeviceIdAll(1, 1, buffer, sizeof(buffer), &length,
                                            &onResponse, nullptr));
    const uint8_t page1[] = {0x2B, 0x0E, 0x01, 0x01, 0xFF, 0x02, 0x01,
                             0x00, 0x02, 'A', 'B'};
    port.push(response(1, 0, page1, sizeof(page1)));
    client.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());
    const uint8_t page2[] = {0x2B, 0x0E, 0x01, 0x01, 0x00, 0xFF, 0x01,
                             0x02, 0x01, 'C'};
    port.push(response(1, 0, page2, sizeof(page2)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_UINT16(7, length);   // (2+2) + (2+1)
    TEST_ASSERT_EQUAL_UINT8(0x00, buffer[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, buffer[1]);
    TEST_ASSERT_EQUAL_UINT8('A', buffer[2]);
    TEST_ASSERT_EQUAL_UINT8('B', buffer[3]);
    TEST_ASSERT_EQUAL_UINT8(0x02, buffer[4]);
    TEST_ASSERT_EQUAL_UINT8(0x01, buffer[5]);
    TEST_ASSERT_EQUAL_UINT8('C', buffer[6]);
}


static void test_client_broadcast_turnaround_and_pending() {
    FakePort port(false, true);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    TEST_ASSERT_FALSE(client.writeSingle(0, 0, 1, &onResponse, nullptr));
    TEST_ASSERT_TRUE(client.lastError() == Result::Busy);
    g_now += 2000;
    client.task();  // timeout clears the pending read
    g_now += 1000;
    g_called = false;
    TEST_ASSERT_TRUE(client.writeSingle(0, 0, 1, &onResponse, nullptr));
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    TEST_ASSERT_TRUE(client.lastError() == Result::Busy);
    g_now += 200;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
}

// MODBUS over Serial Line V1.02, 2.4.1 (figure 7): after a broadcast the master
// waits the turnaround delay before the next request, counted from the end of the
// transmission.  This port takes 150 ms to send, as a long frame at 9600 bps does.
class SlowSendPort : public FakePort {
  public:
    SlowSendPort() : FakePort(false, true) {}
    bool send(const Frame& frame) override {
        g_now += 150;
        return FakePort::send(frame);
    }
};

static void test_client_broadcast_turnaround_counts_from_end_of_send() {
    SlowSendPort port;
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_now = 5000;
    TEST_ASSERT_TRUE(client.writeSingle(0, 0, 1, nullptr, nullptr));
    // send() returned at 5150: the turnaround runs from there.
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    TEST_ASSERT_TRUE(client.lastError() == Result::Busy);
    g_now += 99;
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    TEST_ASSERT_TRUE(client.lastError() == Result::Busy);
    g_now += 1;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    g_now = 1000;
}

// millis() wraps every 49.7 days.  The turnaround must keep its length across the
// wrap, and a client that has not sent a broadcast for more than 24.8 days must not
// read as "still waiting".
static void test_client_turnaround_survives_millis_wrap() {
    FakePort port(false, true);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_now = 0x80000010UL;          // 24.8 days of uptime, never a broadcast
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    g_now += 2000;
    client.task();                 // timeout frees the slot
    g_now = 0xFFFFFFC0UL;          // broadcast 64 ms before the wrap
    TEST_ASSERT_TRUE(client.writeSingle(0, 0, 1, nullptr, nullptr));
    g_now = 0x00000023UL;          // 99 ms later, past the wrap
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    TEST_ASSERT_TRUE(client.lastError() == Result::Busy);
    g_now = 0x00000024UL;          // 100 ms later
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    g_now = 0x00000024UL + 2000 + 0x80000000UL;  // 24.8 days after the broadcast
    client.task();
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    g_now = 1000;
}

// APP 6.21: "For the first transaction, the client must set the Object Id to 0";
// with More Follows = FF it asks next for the id the server returned, 0xFF included
// (a private object).
static void test_client_read_device_id_all_object_ids() {
    FakePort port;
    Client client(port, &now, 1000);
    uint8_t buffer[64] = {0};
    uint16_t length = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readDeviceIdAll(1, 3, buffer, sizeof(buffer), &length,
                                            &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x00, port.tx[0].pdu[3]);
    const uint8_t page1[] = {0x2B, 0x0E, 0x03, 0x83, 0xFF, 0xFF, 0x01,
                             0x80, 0x01, 'P'};
    port.push(response(1, 0, page1, sizeof(page1)));
    client.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());          // asks for object 0xFF
    TEST_ASSERT_EQUAL_UINT8(0xFF, port.tx[1].pdu[3]);
    TEST_ASSERT_FALSE(g_called);
    const uint8_t page2[] = {0x2B, 0x0E, 0x03, 0x83, 0x00, 0x00, 0x01,
                             0xFF, 0x01, 'Q'};
    port.push(response(1, 0, page2, sizeof(page2)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_UINT16(6, length);
    TEST_ASSERT_EQUAL_UINT8(0xFF, buffer[3]);
}

// TCP Implementation Guide V1.0b, 4.4.1.2: on a connection the transaction id is
// unique at a time.  After the 16-bit counter wraps, an id still waiting for its
// answer is skipped.
static void test_client_transaction_id_skips_pending_after_wrap() {
    FakePort port(true);
    Client client(port, &now, 60000);
    uint16_t held = 0;
    uint16_t value = 0;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &held, nullptr, nullptr));
    const uint16_t first = port.tx[0].transactionId;
    for (uint32_t i = 0; i < 65534UL; ++i) {
        TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
        const uint8_t pdu[] = {0x03, 0x02, 0x00, 0x00};
        port.push(response(1, port.tx.back().transactionId, pdu, sizeof(pdu)));
        client.task();
        port.tx.clear();
    }
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    TEST_ASSERT_TRUE(port.tx.back().transactionId != first);
    TEST_ASSERT_TRUE(port.tx.back().transactionId != 0);
}

// SL 2.4.1, figure 7: the response time-out starts once the request has been sent,
// not before; a long frame must not eat the time the slave has to answer.
static void test_client_timeout_starts_after_send() {
    SlowSendPort port;
    Client client(port, &now, 100);
    uint16_t value = 0;
    g_now = 5000;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));  // ends at 5150
    client.task();
    TEST_ASSERT_FALSE(g_called);
    g_now += 100;
    client.task();
    TEST_ASSERT_FALSE(g_called);
    g_now += 1;
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Timeout);
    g_now = 1000;
}

// A broadcast that ends with the clock exactly at 0 still gets its full turnaround.
static void test_client_turnaround_at_clock_zero() {
    FakePort port(false, true);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_now = 0;
    TEST_ASSERT_TRUE(client.writeSingle(0, 0, 1, nullptr, nullptr));
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    TEST_ASSERT_TRUE(client.lastError() == Result::Busy);
    g_now = 99;
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    g_now = 100;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, nullptr, nullptr));
    g_now = 1000;
}

static void test_client_file_and_fc17_limits() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint16_t values[125] = {0};
    uint16_t readValue = 0;
    TEST_ASSERT_FALSE(client.writeFileRecord(1, 1, 0, 123, values, nullptr, nullptr));
    TEST_ASSERT_FALSE(client.readFileRecord(1, 1, 0, 125, values, nullptr, nullptr));
    TEST_ASSERT_FALSE(client.readWriteHolding(1, 0, 1, 2, values, 122, &readValue, nullptr, nullptr));
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
    TEST_ASSERT_TRUE(client.lastError() == Result::Ok || client.lastError() == Result::InvalidArgument);
}

static void test_fc10_atomic_on_missing_register() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x10, 0x00, 0x00, 0x00, 0x02, 0x04, 0xAA, 0xAA, 0xBB, 0xBB};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(0), value));
    TEST_ASSERT_EQUAL_HEX16(0x1111, value);
    TEST_ASSERT_EQUAL_UINT8(0x90, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);
}

static void test_fc17_atomic_on_invalid_read_range() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    bank.add(holding(2), 0x2222);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x17, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x02, 0xAB, 0xCD};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(0), value));
    TEST_ASSERT_EQUAL_HEX16(0x1111, value);
    TEST_ASSERT_EQUAL_UINT8(0x97, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);
}


static void test_client_exception_and_echo_validation() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    const uint8_t exceptionPdu[] = {0x83, 0x0B};
    port.push(response(1, port.tx[0].transactionId, exceptionPdu, sizeof(exceptionPdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::ExceptionReceived);
    TEST_ASSERT_EQUAL_UINT8(0x0B, client.lastException());
    TEST_ASSERT_TRUE(client.lastExceptionCode() == Exception::GatewayTargetFailed);

    g_called = false;
    TEST_ASSERT_TRUE(client.writeHolding(1, 0, &value, 1, &onResponse, nullptr));
    const uint8_t wrongEcho[] = {0x10, 0x00, 0x01, 0x00, 0x01};
    port.push(response(1, port.tx[1].transactionId, wrongEcho, sizeof(wrongEcho)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
}

static void test_client_broadcast_serial() {
    FakePort port(false, true);
    Client client(port, &now, 1000);
    g_called = false;
    TEST_ASSERT_TRUE(client.writeSingle(0, 0, 1, &onResponse, nullptr));
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());

    g_called = false;
    uint16_t value = 0;
    TEST_ASSERT_FALSE(client.readHolding(0, 0, 1, &value, &onResponse, nullptr));
    TEST_ASSERT_TRUE(client.lastError() == Result::InvalidArgument);
    g_now += 1000;
    g_called = false;
    TEST_ASSERT_TRUE(client.writeSingle(0, 1, 1, &onResponse, nullptr));
    TEST_ASSERT_TRUE(g_called);
}



static void test_conf_section9_tcp_unit_255() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0, 128);
    StartedServer server(port, bank, 1);

    const uint8_t readMax[] = {0x03, 0x00, 0x00, 0x00, 0x7D};  // 125 at 0
    Frame read = request(255, readMax, sizeof(readMax));
    port.push(read);
    server.task();
    TEST_ASSERT_EQUAL_UINT8(255, port.tx[0].unit);
    TEST_ASSERT_EQUAL_UINT16(252, port.tx[0].size);

    const uint8_t readLast[] = {0x03, 0x00, 0x7F, 0x00, 0x01};  // 127
    port.push(request(255, readLast, sizeof(readLast)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[1].pdu[0]);

    const uint8_t overflow[] = {0x03, 0x00, 0x7F, 0x00, 0x02};  // 127 + 2
    port.push(request(255, overflow, sizeof(overflow)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x83, port.tx[2].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[2].pdu[1]);

    const uint8_t tooMany[] = {0x03, 0x00, 0x00, 0x00, 0x7E};  // 126
    port.push(request(255, tooMany, sizeof(tooMany)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[3].pdu[1]);

    const uint8_t invalidSub[] = {0x08, 0x00, 0x13, 0x00, 0x00};
    port.push(request(255, invalidSub, sizeof(invalidSub)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x88, port.tx[4].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[4].pdu[1]);

    const uint8_t asciiDelimiter[] = {0x08, 0x00, 0x03, 0x00, 0x3B};
    port.push(request(255, asciiDelimiter, sizeof(asciiDelimiter)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x88, port.tx[5].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[5].pdu[1]);
}


static void test_pdu_fuzz_deterministic() {
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111, 8);
    bank.add(coil(0), 0, 16);
    ServerState state;
    DeviceHooks* hooks = nullptr;
    uint32_t seed = 0x12345678;
    for (uint16_t i = 0; i < 5000; ++i) {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        Frame frame;
        frame.unit = static_cast<uint8_t>(seed);
        frame.size = static_cast<uint16_t>(seed % 254U);
        for (uint16_t j = 0; j < frame.size; ++j) {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            frame.pdu[j] = static_cast<uint8_t>(seed);
        }
        Pdu::process(frame, bank, hooks, &state);
        TEST_ASSERT_TRUE(frame.size <= kMaxPdu);
    }
}

static void test_server_conformance_boundaries() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0, 125);
    StartedServer server(port, bank, 1);

    const uint8_t readMax[] = {0x03, 0x00, 0x00, 0x00, 0x7D};  // 125
    port.push(request(1, readMax, sizeof(readMax)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(252, port.tx[0].size);
    TEST_ASSERT_EQUAL_UINT8(250, port.tx[0].pdu[1]);

    const uint8_t readTooMany[] = {0x03, 0x00, 0x00, 0x00, 0x7E};  // 126
    port.push(request(1, readTooMany, sizeof(readTooMany)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x83, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[1].pdu[1]);

    uint8_t writePdu[252] = {0};
    writePdu[0] = 0x10;
    writePdu[1] = 0x00; writePdu[2] = 0x00;  // 0
    writePdu[3] = 0x00; writePdu[4] = 0x7B;  // 123
    writePdu[5] = 246;
    port.push(request(1, writePdu, sizeof(writePdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x10, port.tx[2].pdu[0]);

    uint8_t rwPdu[252] = {0};
    rwPdu[0] = 0x17;
    rwPdu[1] = 0x00; rwPdu[2] = 0x00;  // read start 0
    rwPdu[3] = 0x00; rwPdu[4] = 0x7D;  // read 125
    rwPdu[5] = 0x00; rwPdu[6] = 0x00;  // write start 0
    rwPdu[7] = 0x00; rwPdu[8] = 0x79;  // write 121
    rwPdu[9] = 242;
    port.push(request(1, rwPdu, sizeof(rwPdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x17, port.tx[3].pdu[0]);
    TEST_ASSERT_EQUAL_UINT16(252, port.tx[3].size);
}

static void test_server_fc05_invalid_value() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(coil(0), 0);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x05, 0x00, 0x00, 0x12, 0x34};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x85, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[0].pdu[1]);
}


static bool denyAll(void*, uint32_t, uint8_t, uint16_t) { return false; }


class BusyHooks : public DeviceHooks {
  public:
    Result serverId(uint8_t*, uint16_t&) override { return Result::ServerBusy; }
};


static void test_counters_busy_overrun() {
    FakePort port(false, true);   // 07/0B/0C/11 are serial-line functions
    StaticBank<128, 32> bank;
    struct H : DeviceHooks {
        Result serverId(uint8_t*, uint16_t&) override { return Result::ServerBusy; }
    } hooks;
    StartedServer server(port, bank, 1, &hooks);
    const uint8_t id[] = {0x11};
    port.push(request(1, id, sizeof(id)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x91, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x06, port.tx[0].pdu[1]);
    const uint8_t counter[] = {0x08, 0x00, 0x11, 0x00, 0x00};
    port.push(request(1, counter, sizeof(counter)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(1, readU16(port.tx[1].pdu + 3));
}

static void test_server_overrun_counter_not_restored() {
    FakePort port;
    StaticBank<128, 32> bank;
    StartedServer server(port, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    port.st.overrunErrors = 5;
    server.task();
    TEST_ASSERT_EQUAL_UINT16(5, server.state().counters[7]);

    const uint8_t clear[] = {0x08, 0x00, 0x14, 0x00, 0x00};
    port.push(request(1, clear, sizeof(clear)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(0, server.state().counters[7]);
    server.task();
    TEST_ASSERT_EQUAL_UINT16(0, server.state().counters[7]);  // was restored to 5 before

    port.st.overrunErrors = 7;
    server.task();
    TEST_ASSERT_EQUAL_UINT16(2, server.state().counters[7]);
}

static void test_hook_exception_codes_and_invalid_fc() {
    FakePort port(false, true);   // 07/0B/0C/11 are serial-line functions
    StaticBank<128, 32> bank;
    BusyHooks hooks;
    StartedServer server(port, bank, 1, &hooks);
    const uint8_t serverId[] = {0x11};
    port.push(request(1, serverId, sizeof(serverId)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x91, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x06, port.tx[0].pdu[1]);

    const uint8_t invalidFc[] = {0x83, 0x02};
    port.push(request(1, invalidFc, sizeof(invalidFc)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());  // no response for FC >= 0x80

    const uint8_t zeroFc[] = {0x00};
    port.push(request(1, zeroFc, sizeof(zeroFc)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());  // no response for FC 0
}

static void test_comm_event_counter_counts_success_only() {
    FakePort port(false, true);   // 07/0B/0C/11 are serial-line functions
    StaticBank<128, 32> bank;
    bank.add(holding(0), 1);
    StartedServer server(port, bank, 1);
    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    for (int i = 0; i < 3; ++i) {
        port.push(request(1, read, sizeof(read)));
        server.task();
    }
    const uint8_t counter[] = {0x0B};
    port.push(request(1, counter, sizeof(counter)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(3, readU16(port.tx[3].pdu + 3));

    const uint8_t missing[] = {0x03, 0x00, 0x7F, 0x00, 0x01};
    port.push(request(1, missing, sizeof(missing)));
    server.task();
    port.push(request(1, counter, sizeof(counter)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(3, readU16(port.tx[5].pdu + 3));
}

static void test_authorization_broadcast_is_silent() {
    FakePort port(false, true);
    StaticBank<128, 32> bank;
    StartedServer server(port, bank, 1);
    server.onAuthorize(&denyAll);
    Frame broadcast = request(0, nullptr, 0);
    broadcast.size = 5;
    broadcast.pdu[0] = 0x06;
    broadcast.pdu[1] = 0; broadcast.pdu[2] = 0;
    broadcast.pdu[3] = 0; broadcast.pdu[4] = 1;
    broadcast.broadcast = true;
    port.push(broadcast);
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
}


// MODBUS over Serial Line V1.02, 2.1: broadcast requests are necessarily
// writes.  A broadcast that is not a write is not executed: FC08/04 must not
// put the server in listen-only mode, FC17 must not write.  A write still runs.
static void test_server_broadcast_only_executes_writes() {
    FakePort port(false, true);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    StartedServer server(port, bank, 1);

    const uint8_t listenOnly[] = {0x08, 0x00, 0x04, 0x00, 0x00};
    Frame b1 = request(0, listenOnly, sizeof(listenOnly));
    b1.broadcast = true;
    port.push(b1);
    const uint8_t readWrite[] = {0x17, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
                                 0x00, 0x01, 0x02, 0x22, 0x22};
    Frame b2 = request(0, readWrite, sizeof(readWrite));
    b2.broadcast = true;
    port.push(b2);
    server.task();
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(0), value));
    TEST_ASSERT_EQUAL_HEX16(0x1111, value);   // FC17 broadcast did not write

    const uint8_t write[] = {0x06, 0x00, 0x00, 0x33, 0x33};
    Frame b3 = request(0, write, sizeof(write));
    b3.broadcast = true;
    port.push(b3);
    server.task();
    TEST_ASSERT_TRUE(bank.read(holding(0), value));
    TEST_ASSERT_EQUAL_HEX16(0x3333, value);   // a broadcast write runs
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());

    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());  // not in listen-only mode
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[0].pdu[0]);
}

static void test_serial_server_rejects_unit_zero() {
    FakePort port(false, true);
    StaticBank<128, 32> bank;
    Server server(port, bank, 0);
    TEST_ASSERT_FALSE(server.begin());
}

static void test_server_serial_unit_filter() {
    FakePort port(false, true);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 1);
    StartedServer server(port, bank, 1);
    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(77, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
}

static void test_server_authorization_hook() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    StartedServer server(port, bank, 1);
    server.onAuthorize(&denyAll);
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x83, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[0].pdu[1]);
    TEST_ASSERT_EQUAL_UINT32(1, server.stats().exceptions);
}

static void test_server_mask_write() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x16, 0x00, 0x00, 0x00, 0xFF, 0x0F, 0x00};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(0), value));
    TEST_ASSERT_EQUAL_HEX16(0x0F34, value);
    TEST_ASSERT_EQUAL_UINT8(0x16, port.tx[0].pdu[0]);
}

static void test_server_read_write_registers() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    bank.add(holding(1), 0x2222);
    bank.add(holding(2), 0);
    StartedServer server(port, bank, 1);
    const uint8_t pdu[] = {0x17, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x01, 0x02, 0xBE, 0xEF};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(2), value));
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, value);
    TEST_ASSERT_EQUAL_UINT8(0x17, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_HEX16(0x1111, readU16(port.tx[0].pdu + 2));
}

static void test_server_file_records() {
    FakePort port;
    StaticBank<128, 32> bank;
    TestHooks hooks;
    StartedServer server(port, bank, 1, &hooks);
    const uint8_t read[] = {0x14, 0x07, 0x06, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02};
    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x14, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x06, port.tx[0].pdu[1]);
    TEST_ASSERT_EQUAL_UINT8(0x05, port.tx[0].pdu[2]);
    TEST_ASSERT_EQUAL_HEX16(0x1000, readU16(port.tx[0].pdu + 4));
    TEST_ASSERT_EQUAL_HEX16(0x1001, readU16(port.tx[0].pdu + 6));

    const uint8_t write[] = {0x15, 0x0B, 0x06, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02, 0x11, 0x11, 0x22, 0x22};
    port.push(request(1, write, sizeof(write)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(2, hooks.lastFileLength);
    TEST_ASSERT_EQUAL_HEX16(0x1111, hooks.lastFileValues[0]);
    TEST_ASSERT_EQUAL_HEX16(0x2222, hooks.lastFileValues[1]);
    TEST_ASSERT_EQUAL_UINT16(sizeof(write), port.tx[1].size);
}

// APP figure 24: a reference type other than 6 is answered with exception 02, the same
// as a wrong file or record number (F-20).
static void test_fc14_wrong_reference_type_is_exception_02() {
    FakePort port;
    StaticBank<128, 32> bank;
    TestHooks hooks;
    StartedServer server(port, bank, 1, &hooks);
    const uint8_t read[] = {0x14, 0x07, 0x07, 0x00, 0x01, 0x00, 0x00, 0x00, 0x02};
    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x94, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);
}

class CountingFileHooks : public DeviceHooks {
  public:
    int writes = 0;
    Result writeFile(uint16_t, uint16_t, uint16_t, const uint16_t*) override {
        ++writes;
        return Result::Ok;
    }
};

static void test_fc15_validates_all_subrequests_before_writing() {
    FakePort port;
    StaticBank<128, 32> bank;
    CountingFileHooks hooks;
    StartedServer server(port, bank, 1, &hooks);
    // First sub-request is valid; the second has an invalid reference type.
    const uint8_t write[] = {
        0x15, 18,
        0x06, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x11, 0x11,
        0x05, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x22, 0x22
    };
    port.push(request(1, write, sizeof(write)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x95, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);   // APP figure 25: reference type -> 02
    TEST_ASSERT_EQUAL_INT(0, hooks.writes);
}





static void test_client_device_id_pagination() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint8_t objects[64] = {0};
    uint16_t length = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readDeviceIdAll(1, 1, objects, sizeof(objects), &length, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x2B, port.tx[0].pdu[0]);
    const uint8_t page1[] = {0x2B, 0x0E, 0x01, 0x81, 0xFF, 0x02, 0x01,
                             0x00, 0x04, 'A', 'C', 'M', 'E'};
    port.push(response(1, port.tx[0].transactionId, page1, sizeof(page1)));
    client.task();
    TEST_ASSERT_FALSE(g_called);
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[1].pdu[3]);

    const uint8_t page2[] = {0x2B, 0x0E, 0x01, 0x81, 0x00, 0x00, 0x01,
                             0x01, 0x02, 'P', '1'};
    port.push(response(1, port.tx[1].transactionId, page2, sizeof(page2)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_UINT16(10, length);
    TEST_ASSERT_EQUAL_UINT8(0x00, objects[0]);
    TEST_ASSERT_EQUAL_UINT8('A', objects[2]);
    TEST_ASSERT_EQUAL_UINT8(0x01, objects[6]);
}

static void test_client_multi_file_records() {
    FakePort port(true);
    Client client(port, &now, 1000);
    const FileRecord records[2] = {{1, 0, 2}, {2, 0, 1}};
    uint16_t values[3] = {0};
    g_called = false;
    TEST_ASSERT_TRUE(client.readFileRecords(1, records, 2, values, 3, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x14, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(14, port.tx[0].pdu[1]);
    const uint8_t readPdu[] = {0x14, 0x0A, 0x05, 0x06, 0x10, 0x00, 0x10, 0x01,
                               0x03, 0x06, 0x10, 0x00};
    port.push(response(1, port.tx[0].transactionId, readPdu, sizeof(readPdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_HEX16(0x1000, values[0]);
    TEST_ASSERT_EQUAL_HEX16(0x1001, values[1]);
    TEST_ASSERT_EQUAL_HEX16(0x1000, values[2]);

    g_called = false;
    TEST_ASSERT_TRUE(client.writeFileRecords(1, records, 2, values, 3, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x15, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(20, port.tx[1].pdu[1]);
    port.push(response(1, port.tx[1].transactionId, port.tx[1].pdu, port.tx[1].size));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
}

static void test_client_diagnostic_and_device_helpers() {
    FakePort port(true);
    Client client(port, &now, 1000);

    uint8_t status = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readExceptionStatus(1, &status, &onResponse, nullptr));
    const uint8_t statusPdu[] = {0x07, 0x42};
    port.push(response(1, port.tx[0].transactionId, statusPdu, sizeof(statusPdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_UINT8(0x42, status);

    uint16_t result = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.diagnostics(1, 0x0B, 0, &result, &onResponse, nullptr));
    const uint8_t diagPdu[] = {0x08, 0x00, 0x0B, 0x00, 0x07};
    port.push(response(1, port.tx[1].transactionId, diagPdu, sizeof(diagPdu)));
    client.task();
    TEST_ASSERT_EQUAL_UINT16(7, result);

    uint16_t eventStatus = 0;
    uint16_t eventCount = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readCommEventCounter(1, &eventStatus, &eventCount, &onResponse, nullptr));
    const uint8_t counterPdu[] = {0x0B, 0x00, 0x01, 0x00, 0x05};
    port.push(response(1, port.tx[2].transactionId, counterPdu, sizeof(counterPdu)));
    client.task();
    TEST_ASSERT_EQUAL_UINT16(1, eventStatus);
    TEST_ASSERT_EQUAL_UINT16(5, eventCount);

    uint8_t log[16] = {0};
    uint16_t length = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readCommEventLog(1, log, sizeof(log), &length, &onResponse, nullptr));
    const uint8_t logPdu[] = {0x0C, 0x06, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02};
    port.push(response(1, port.tx[3].transactionId, logPdu, sizeof(logPdu)));
    client.task();
    TEST_ASSERT_EQUAL_UINT16(6, length);

    uint8_t id[16] = {0};
    g_called = false;
    TEST_ASSERT_TRUE(client.reportServerId(1, id, sizeof(id), &length, &onResponse, nullptr));
    const uint8_t idPdu[] = {0x11, 0x04, 'D', 'E', 'V', 0xFF};
    port.push(response(1, port.tx[4].transactionId, idPdu, sizeof(idPdu)));
    client.task();
    TEST_ASSERT_EQUAL_UINT16(4, length);

    uint16_t fifo[4] = {0};
    uint16_t fifoCount = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readFifo(1, 0, fifo, 4, &fifoCount, &onResponse, nullptr));
    const uint8_t fifoPdu[] = {0x18, 0x00, 0x06, 0x00, 0x02, 0x12, 0x34, 0x56, 0x78};
    port.push(response(1, port.tx[5].transactionId, fifoPdu, sizeof(fifoPdu)));
    client.task();
    TEST_ASSERT_EQUAL_UINT16(2, fifoCount);
    TEST_ASSERT_EQUAL_HEX16(0x1234, fifo[0]);

    uint8_t device[16] = {0};
    g_called = false;
    TEST_ASSERT_TRUE(client.readDeviceId(1, 1, 0, device, sizeof(device), &length, &onResponse, nullptr));
    const uint8_t devicePdu[] = {0x2B, 0x0E, 0x01, 0x81, 0x00, 0x00, 0x01, 0x00, 0x04, 'A', 'C', 'M', 'E'};
    port.push(response(1, port.tx[6].transactionId, devicePdu, sizeof(devicePdu)));
    client.task();
    TEST_ASSERT_EQUAL_UINT16(6, length);
    TEST_ASSERT_EQUAL_UINT8('A', device[2]);
}

static void test_server_comm_event_counter_and_log() {
    FakePort port(false, true);   // 07/0B/0C/11 are serial-line functions
    StaticBank<128, 32> bank;
    StartedServer server(port, bank, 1);
    const uint8_t counter[] = {0x0B};
    port.push(request(1, counter, sizeof(counter)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x0B, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT16(5, port.tx[0].size);

    const uint8_t log[] = {0x0C};
    port.push(request(1, log, sizeof(log)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x0C, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(9, port.tx[1].pdu[1]);
    TEST_ASSERT_EQUAL_UINT8(0x80, port.tx[1].pdu[8]);  // receive event for this FC0C
    TEST_ASSERT_EQUAL_UINT8(0x40, port.tx[1].pdu[9]);  // previous send event
}

static void test_server_device_id_start_object() {
    FakePort port;
    StaticBank<128, 32> bank;
    TestHooks hooks;
    StartedServer server(port, bank, 1, &hooks);
    const uint8_t pdu[] = {0x2B, 0x0E, 0x01, 0x02};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x2B, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(1, port.tx[0].pdu[6]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[7]);
}

static void test_server_fifo_and_device_id() {
    FakePort port;
    StaticBank<128, 32> bank;
    TestHooks hooks;
    StartedServer server(port, bank, 1, &hooks);
    const uint8_t fifo[] = {0x18, 0x00, 0x00};
    port.push(request(1, fifo, sizeof(fifo)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x18, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT16(8, readU16(port.tx[0].pdu + 1));
    TEST_ASSERT_EQUAL_UINT16(3, readU16(port.tx[0].pdu + 3));
    TEST_ASSERT_EQUAL_HEX16(0xAAAA, readU16(port.tx[0].pdu + 5));

    const uint8_t device[] = {0x2B, 0x0E, 0x01, 0x00};
    port.push(request(1, device, sizeof(device)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x2B, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x0E, port.tx[1].pdu[1]);
    TEST_ASSERT_EQUAL_UINT8(3, port.tx[1].pdu[6]);
    TEST_ASSERT_EQUAL_UINT8(0x00, port.tx[1].pdu[7]);
    TEST_ASSERT_EQUAL_UINT8(4, port.tx[1].pdu[8]);
    TEST_ASSERT_EQUAL_UINT8('A', port.tx[1].pdu[9]);
}


static void test_server_fc08_listen_only_and_restart() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    StartedServer server(port, bank, 1);
    const uint8_t listen[] = {0x08, 0x00, 0x04, 0x00, 0x00};
    port.push(request(1, listen, sizeof(listen)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());

    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());

    const uint8_t restart[] = {0x08, 0x00, 0x01, 0x00, 0x00};
    const uint8_t logBefore = server.state().eventLogLength;
    port.push(request(1, restart, sizeof(restart)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());  // restart in listen-only: no response

    TEST_ASSERT_EQUAL_UINT16(0, server.state().eventCount);
    // 00 00 restarts but leaves the event log as it was (APP §6.8).
    TEST_ASSERT_TRUE(server.state().eventLogLength >= logBefore);
    TEST_ASSERT_EQUAL_UINT8(0x00, server.state().eventLog[0]);  // restart event

    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_EQUAL_HEX16(0x1234, readU16(port.tx[0].pdu + 2));
}

// APP V1.1b3, 6.7, 6.9, 6.10, 6.13: 07, 0B, 0C and 11 are "Serial Line only".
// Over TCP the server answers exception 01; FC08 stays (TCP conformance test
// V3.0, section 9).  On a serial line all of them are answered, and a TCP to
// RTU gateway still forwards them to the serial slave.
static void test_serial_line_only_functions_over_tcp() {
    StaticBank<128, 32> bank;
    TestHooks hooks;
    FakePort tcp(true, false);
    StartedServer server(tcp, bank, 1, &hooks);
    const uint8_t fcs[] = {0x07, 0x0B, 0x0C, 0x11};
    for (uint8_t i = 0; i < 4; ++i) {
        const uint8_t pdu[] = {fcs[i]};
        tcp.push(request(1, pdu, 1));
        server.task();
        TEST_ASSERT_EQUAL_UINT32(i + 1U, tcp.tx.size());
        TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(fcs[i] | 0x80), tcp.tx[i].pdu[0]);
        TEST_ASSERT_EQUAL_UINT8(0x01, tcp.tx[i].pdu[1]);
    }
    const uint8_t echo[] = {0x08, 0x00, 0x00, 0x12, 0x34};
    tcp.push(request(1, echo, sizeof(echo)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x08, tcp.tx[4].pdu[0]);

    FakePort serial(false, true);
    StartedServer serialServer(serial, bank, 1, &hooks);
    for (uint8_t i = 0; i < 4; ++i) {
        const uint8_t pdu[] = {fcs[i]};
        serial.push(request(1, pdu, 1));
        serialServer.task();
        TEST_ASSERT_EQUAL_UINT8(fcs[i], serial.tx[i].pdu[0]);
    }

    FakePort down(true, false);
    FakePort up(false, true);
    Gateway gateway(down, up, &now, 1000);
    TEST_ASSERT_TRUE(gateway.addRoute(1, 1));
    const uint8_t fc07[] = {0x07};
    Frame req = request(1, fc07, 1);
    req.transactionId = 0x44;
    down.push(req);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, up.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x07, up.tx[0].pdu[0]);
}

static void test_server_diagnostics_and_server_id() {
    FakePort port(false, true);   // 07/0B/0C/11 are serial-line functions
    StaticBank<128, 32> bank;
    TestHooks hooks;
    StartedServer server(port, bank, 1, &hooks);
    const uint8_t status[] = {0x07};
    port.push(request(1, status, sizeof(status)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x42, port.tx[0].pdu[1]);

    const uint8_t diag[] = {0x08, 0x00, 0x0B, 0x00, 0x00};
    port.push(request(1, diag, sizeof(diag)));
    server.task();
    TEST_ASSERT_EQUAL_HEX16(2, readU16(port.tx[1].pdu + 3));  // bus message count

    const uint8_t id[] = {0x11};
    port.push(request(1, id, sizeof(id)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x11, port.tx[2].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(4, port.tx[2].pdu[1]);
    TEST_ASSERT_EQUAL_UINT8('D', port.tx[2].pdu[2]);
}

// APP V1.1b3, 6.9: FC08/0A resets the event counter that FC11 reads.  6.10: the
// FC12 message count is the FC08/0B bus message count (fifth external review).
static void test_fc08_clear_resets_event_counter_and_fc12_matches_0b() {
    FakePort port(false, true);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    StartedServer server(port, bank, 1);
    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    for (int i = 0; i < 3; ++i) { port.push(request(1, read, sizeof(read))); server.task(); }
    const uint8_t fc11[] = {0x0B};
    port.push(request(1, fc11, sizeof(fc11)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(3, readU16(port.tx.back().pdu + 3));
    const uint8_t clear[] = {0x08, 0x00, 0x0A, 0x00, 0x00};
    port.push(request(1, clear, sizeof(clear)));
    server.task();
    port.push(request(1, fc11, sizeof(fc11)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(0, readU16(port.tx.back().pdu + 3));   // was 4

    const uint8_t busCount[] = {0x08, 0x00, 0x0B, 0x00, 0x00};
    port.push(request(1, busCount, sizeof(busCount)));
    server.task();
    const uint16_t fc08Count = readU16(port.tx.back().pdu + 3);
    const uint8_t fc12[] = {0x0C};
    port.push(request(1, fc12, sizeof(fc12)));
    server.task();
    // FC12 counts one more message than FC08/0B saw: the FC12 request itself.
    TEST_ASSERT_EQUAL_UINT16(static_cast<uint16_t>(fc08Count + 1), readU16(port.tx.back().pdu + 6));
}

// APP V1.1b3, 6.8.1: a diagnostics answer echoes the sub-function, and 00, 01,
// 03, 0A and 14 echo the data too.  6.18: the FC24 byte count is 2 + 2 x count
// and nothing follows the values (fifth external review).
static void test_client_checks_fc08_echo_and_fc24_byte_count() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint16_t result = 0;

    g_called = false;
    TEST_ASSERT_TRUE(client.diagnostics(1, 0x0B, 0, &result, &onResponse, nullptr));
    const uint8_t wrongSub[] = {0x08, 0x00, 0x0C, 0x00, 0x07};
    port.push(response(1, port.tx.back().transactionId, wrongSub, sizeof(wrongSub)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);

    g_called = false;
    TEST_ASSERT_TRUE(client.diagnostics(1, 0x00, 0xA55A, &result, &onResponse, nullptr));
    const uint8_t wrongData[] = {0x08, 0x00, 0x00, 0xA5, 0x5B};
    port.push(response(1, port.tx.back().transactionId, wrongData, sizeof(wrongData)));
    client.task();
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);

    g_called = false;
    TEST_ASSERT_TRUE(client.diagnostics(1, 0x00, 0xA55A, &result, &onResponse, nullptr));
    const uint8_t goodEcho[] = {0x08, 0x00, 0x00, 0xA5, 0x5A};
    port.push(response(1, port.tx.back().transactionId, goodEcho, sizeof(goodEcho)));
    client.task();
    TEST_ASSERT_TRUE(g_result == Result::Ok);

    uint16_t fifo[4] = {0};
    uint16_t fifoCount = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readFifo(1, 0, fifo, 4, &fifoCount, &onResponse, nullptr));
    const uint8_t wrongByteCount[] = {0x18, 0x00, 0x08, 0x00, 0x02, 0x12, 0x34, 0x56, 0x78};
    port.push(response(1, port.tx.back().transactionId, wrongByteCount, sizeof(wrongByteCount)));
    client.task();
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);

    g_called = false;
    TEST_ASSERT_TRUE(client.readFifo(1, 0, fifo, 4, &fifoCount, &onResponse, nullptr));
    const uint8_t trailing[] = {0x18, 0x00, 0x06, 0x00, 0x02, 0x12, 0x34, 0x56, 0x78, 0x00, 0x00};
    port.push(response(1, port.tx.back().transactionId, trailing, sizeof(trailing)));
    client.task();
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
}

// The client refuses bytes after an FC12 or FC17 answer and an FC12 byte count
// below 6 (APP 6.10, 6.13; verifier request 0010, N1).
static void test_client_checks_fc12_and_fc17_lengths() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint8_t buf[16] = {0};
    uint16_t length = 0;

    g_called = false;
    TEST_ASSERT_TRUE(client.readCommEventLog(1, buf, sizeof(buf), &length, &onResponse, nullptr));
    const uint8_t logTrailing[] = {0x0C, 0x06, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0xEE};
    port.push(response(1, port.tx.back().transactionId, logTrailing, sizeof(logTrailing)));
    client.task();
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);

    g_called = false;
    TEST_ASSERT_TRUE(client.readCommEventLog(1, buf, sizeof(buf), &length, &onResponse, nullptr));
    const uint8_t logShort[] = {0x0C, 0x04, 0x00, 0x00, 0x00, 0x01};
    port.push(response(1, port.tx.back().transactionId, logShort, sizeof(logShort)));
    client.task();
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);

    g_called = false;
    TEST_ASSERT_TRUE(client.reportServerId(1, buf, sizeof(buf), &length, &onResponse, nullptr));
    const uint8_t idTrailing[] = {0x11, 0x04, 'D', 'E', 'V', 0xFF, 0x00};
    port.push(response(1, port.tx.back().transactionId, idTrailing, sizeof(idTrailing)));
    client.task();
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
}

static void test_fc08_validates_subfunctions() {
    FakePort port;
    StaticBank<128, 32> bank;
    StartedServer server(port, bank, 1);

    const uint8_t extraData[] = {0x08, 0x00, 0x0B, 0x00, 0x00, 0x00, 0x00};
    port.push(request(1, extraData, sizeof(extraData)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x88, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[0].pdu[1]);

    const uint8_t badRestart[] = {0x08, 0x00, 0x01, 0x12, 0x34};
    port.push(request(1, badRestart, sizeof(badRestart)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x88, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[1].pdu[1]);

    const uint8_t badDelimiter[] = {0x08, 0x00, 0x03, ':', 0x00};
    port.push(request(1, badDelimiter, sizeof(badDelimiter)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x88, port.tx[2].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[2].pdu[1]);  // not ASCII in this fake
}

static void test_fc08_restart_clears_event_log_with_ff00() {
    FakePort port;
    StaticBank<128, 32> bank;
    StartedServer server(port, bank, 1);
    const uint8_t listen[] = {0x08, 0x00, 0x04, 0x00, 0x00};
    port.push(request(1, listen, sizeof(listen)));
    server.task();
    const uint8_t restart[] = {0x08, 0x00, 0x01, 0xFF, 0x00};
    port.push(request(1, restart, sizeof(restart)));
    server.task();
    TEST_ASSERT_EQUAL_UINT16(0, server.state().eventCount);
    TEST_ASSERT_EQUAL_UINT8(1, server.state().eventLogLength);
    TEST_ASSERT_EQUAL_UINT8(0x00, server.state().eventLog[0]);
}

static void test_fc08_ascii_delimiter_validation() {
    AsciiFakePort port;
    StaticBank<128, 32> bank;
    StartedServer server(port, bank, 1);
    const uint8_t bad[] = {0x08, 0x00, 0x03, ':', 0x00};
    port.push(request(1, bad, sizeof(bad)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x88, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[0].pdu[1]);

    const uint8_t good[] = {0x08, 0x00, 0x03, ';', 0x00};
    port.push(request(1, good, sizeof(good)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x08, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(';', port.tx[1].pdu[3]);
}




static void test_client_read_discrete_and_input_registers() {
    FakePort port(true);
    Client client(port, &now, 1000);
    bool bits[10] = {false};
    g_called = false;
    TEST_ASSERT_TRUE(client.readDiscreteInputs(1, 0, 10, bits, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[0]);
    const uint8_t bitPdu[] = {0x02, 0x02, 0x49, 0x02};
    port.push(response(1, port.tx[0].transactionId, bitPdu, sizeof(bitPdu)));
    client.task();
    TEST_ASSERT_TRUE(bits[0]);
    TEST_ASSERT_TRUE(bits[9]);

    uint16_t words[1] = {0};
    g_called = false;
    TEST_ASSERT_TRUE(client.readInputRegisters(1, 0, 1, words, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x04, port.tx[1].pdu[0]);
    const uint8_t wordPdu[] = {0x04, 0x02, 0x12, 0x34};
    port.push(response(1, port.tx[1].transactionId, wordPdu, sizeof(wordPdu)));
    client.task();
    TEST_ASSERT_EQUAL_HEX16(0x1234, words[0]);
}

static void test_client_write_operations() {
    FakePort port(true);
    Client client(port, &now, 1000);

    g_called = false;
    TEST_ASSERT_TRUE(client.writeCoil(1, 2, true, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x05, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_HEX16(0xFF00, readU16(port.tx[0].pdu + 3));
    port.push(response(1, port.tx[0].transactionId, port.tx[0].pdu, port.tx[0].size));
    client.task();
    TEST_ASSERT_TRUE(g_called);

    const bool coils[] = {true, false, true};
    g_called = false;
    TEST_ASSERT_TRUE(client.writeCoils(1, 0, coils, 3, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x0F, port.tx[1].pdu[0]);
    port.push(response(1, port.tx[1].transactionId, port.tx[1].pdu, 5));
    client.task();
    TEST_ASSERT_TRUE(g_called);

    const uint16_t regs[] = {0x1111, 0x2222};
    g_called = false;
    TEST_ASSERT_TRUE(client.writeHolding(1, 0, regs, 2, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x10, port.tx[2].pdu[0]);
    port.push(response(1, port.tx[2].transactionId, port.tx[2].pdu, 5));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
}

static void test_client_mask_write() {
    FakePort port(true);
    Client client(port, &now, 1000);
    g_called = false;
    TEST_ASSERT_TRUE(client.maskWrite(1, 0, 0x00FF, 0x0F00, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x16, port.tx[0].pdu[0]);
    const uint8_t pdu[] = {0x16, 0x00, 0x00, 0x00, 0xFF, 0x0F, 0x00};
    port.push(response(1, port.tx[0].transactionId, pdu, sizeof(pdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
}

static void test_client_read_write_holding() {
    FakePort port(true);
    Client client(port, &now, 1000);
    const uint16_t writeValues[] = {0xBEEF};
    uint16_t readValue = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readWriteHolding(1, 0, 1, 2, writeValues, 1, &readValue, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x17, port.tx[0].pdu[0]);
    const uint8_t pdu[] = {0x17, 0x02, 0x12, 0x34};
    port.push(response(1, port.tx[0].transactionId, pdu, sizeof(pdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_HEX16(0x1234, readValue);
}

static void test_client_file_records() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint16_t values[2] = {0};
    g_called = false;
    TEST_ASSERT_TRUE(client.readFileRecord(1, 1, 0, 2, values, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x14, port.tx[0].pdu[0]);
    const uint8_t readPdu[] = {0x14, 0x06, 0x05, 0x06, 0x11, 0x11, 0x22, 0x22};
    port.push(response(1, port.tx[0].transactionId, readPdu, sizeof(readPdu)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_HEX16(0x1111, values[0]);
    TEST_ASSERT_EQUAL_HEX16(0x2222, values[1]);

    g_called = false;
    TEST_ASSERT_TRUE(client.writeFileRecord(1, 1, 0, 2, values, &onResponse, nullptr));
    TEST_ASSERT_EQUAL_UINT8(0x15, port.tx[1].pdu[0]);
    // APP 6.15: the normal response is an echo of the whole request.
    port.push(response(1, port.tx[1].transactionId, port.tx[1].pdu, port.tx[1].size));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
}

// FC21: a response that is not the echo of the request (shorter, or with one data
// byte changed) is a bad frame (APP 6.15).  FC20: the global byte count must match
// the response (APP 6.14).
static void test_client_file_record_echo_and_byte_count() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint16_t values[2] = {0x1111, 0x2222};
    g_called = false;
    TEST_ASSERT_TRUE(client.writeFileRecord(1, 1, 0, 2, values, &onResponse, nullptr));
    port.push(response(1, port.tx[0].transactionId, port.tx[0].pdu, 5));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
    g_called = false;
    TEST_ASSERT_TRUE(client.writeFileRecord(1, 1, 0, 2, values, &onResponse, nullptr));
    Frame changed = response(1, port.tx[1].transactionId, port.tx[1].pdu, port.tx[1].size);
    changed.pdu[changed.size - 1] ^= 0x01;
    port.push(changed);
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
    g_called = false;
    uint16_t read[2] = {0};
    TEST_ASSERT_TRUE(client.readFileRecord(1, 1, 0, 2, read, &onResponse, nullptr));
    const uint8_t badCount[] = {0x14, 0x07, 0x05, 0x06, 0x11, 0x11, 0x22, 0x22};
    port.push(response(1, port.tx[2].transactionId, badCount, sizeof(badCount)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
}


static void test_client_reports_disconnect() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    port.setConnected(false);
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::ConnectionLost);
    TEST_ASSERT_EQUAL_UINT32(1, client.stats().transportErrors);
}


static void test_gateway_queues_tcp_to_rtu() {
    FakePort down(true);
    FakePort up(false);
    Gateway gateway(down, up, &now, 1000);
    TEST_ASSERT_TRUE(gateway.addRoute(1, 1));
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};

    Frame first = request(1, pdu, sizeof(pdu));
    first.transactionId = 0x10;
    down.push(first);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, up.tx.size());

    Frame second = request(1, pdu, sizeof(pdu));
    second.transactionId = 0x11;
    down.push(second);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, up.tx.size());  // queued

    const uint8_t answer[] = {0x03, 0x02, 0x11, 0x11};
    up.push(response(1, 0, answer, sizeof(answer)));
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(2, up.tx.size());
    TEST_ASSERT_EQUAL_UINT32(1, down.tx.size());
    TEST_ASSERT_EQUAL_UINT16(0x10, down.tx[0].transactionId);

    up.push(response(1, 0, answer, sizeof(answer)));
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(2, down.tx.size());
    TEST_ASSERT_EQUAL_UINT16(0x11, down.tx[1].transactionId);
}

static void test_gateway_forwards_upstream_exception() {
    FakePort down(true);
    FakePort up(false);
    Gateway gateway(down, up, &now, 1000);
    TEST_ASSERT_TRUE(gateway.addRoute(1, 1));
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    down.push(request(1, pdu, sizeof(pdu)));
    gateway.task();
    const uint8_t exception[] = {0x83, 0x06};
    up.push(response(1, 0, exception, sizeof(exception)));
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, down.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x83, down.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x06, down.tx[0].pdu[1]);
}

static void test_gateway_broadcast_uses_client_guards() {
    FakePort down(false, true);
    FakePort up(false, true);
    Gateway gateway(down, up, &now, 1000);
    TEST_ASSERT_TRUE(gateway.begin());
    TEST_ASSERT_TRUE(gateway.addRoute(0, 0));

    Frame broadcast = request(0, nullptr, 0);
    broadcast.size = 5;
    broadcast.pdu[0] = 0x06;
    broadcast.pdu[1] = 0;
    broadcast.pdu[2] = 1;
    broadcast.pdu[3] = 0;
    broadcast.pdu[4] = 5;
    broadcast.broadcast = true;
    down.push(broadcast);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, up.tx.size());

    down.push(broadcast);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, up.tx.size());  // turnaround / queued
    g_now += 150;
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(2, up.tx.size());

    Frame readBroadcast = broadcast;
    readBroadcast.pdu[0] = 0x03;
    down.push(readBroadcast);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(2, up.tx.size());  // Client rejects a broadcast read
}

static void test_integration_rtu_to_rtu() {
    LoopbackPort master(false);
    LoopbackPort slave(false);
    master.peer = &slave;
    slave.peer = &master;

    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    StartedServer server(slave, bank, 1);
    Client client(master, &now, 1000);

    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    server.task();   // RTU slave receives
    client.task();   // RTU master receives answer
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);
}

static void test_integration_tcp_to_tcp() {
    LoopbackPort master(true);
    LoopbackPort slave(true);
    master.peer = &slave;
    slave.peer = &master;

    StaticBank<128, 32> bank;
    bank.add(holding(7), 0xBEEF);
    StartedServer server(slave, bank, 1);
    Client client(master, &now, 1000);

    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 7, 1, &value, &onResponse, nullptr));
    server.task();
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, value);
}

// TCP Implementation Guide V1.0b, 4.4.1.3: for a server directly on TCP/IP
// (request unit 0xFF) the Unit Identifier of the response is not significant;
// through a gateway (any other unit) it must still match.
static void test_client_tcp_unit_ff_is_not_significant() {
    FakePort port(true, false);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(0xFF, 0, 1, &value, &onResponse, nullptr));
    const uint8_t answer[] = {0x03, 0x02, 0x12, 0x34};
    port.push(response(0x01, port.tx[0].transactionId, answer, sizeof(answer)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);

    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(5, 0, 1, &value, &onResponse, nullptr));
    port.push(response(6, port.tx[1].transactionId, answer, sizeof(answer)));
    client.task();
    TEST_ASSERT_FALSE(g_called);  // gateway: another unit is not this answer
    port.push(response(5, port.tx[1].transactionId, answer, sizeof(answer)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
}

// APP V1.1b3, 7: an exception response is exactly function code + code.
static void test_client_exception_response_is_two_bytes() {
    FakePort port(false, true);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    const uint8_t longer[] = {0x83, 0x02, 0x00};
    port.push(response(1, 0, longer, sizeof(longer)));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::BadFrame);
}

// MODBUS over Serial Line V1.02, 2.2: 248-255 are reserved; a serial master
// sends no request to them.  TCP has no such rule (unit 0xFF is common).
static void test_client_serial_rejects_reserved_units() {
    FakePort serial(false, true);
    Client client(serial, &now, 1000);
    uint16_t value = 0;
    TEST_ASSERT_FALSE(client.readHolding(248, 0, 1, &value));
    TEST_ASSERT_TRUE(client.lastError() == Result::InvalidArgument);
    TEST_ASSERT_FALSE(client.writeSingle(255, 0, 1));
    TEST_ASSERT_TRUE(client.lastError() == Result::InvalidArgument);
    TEST_ASSERT_EQUAL_UINT32(0, serial.tx.size());
    TEST_ASSERT_TRUE(client.readHolding(247, 0, 1, &value));
    TEST_ASSERT_EQUAL_UINT32(1, serial.tx.size());

    FakePort tcp(true, false);
    Client tcpClient(tcp, &now, 1000);
    TEST_ASSERT_TRUE(tcpClient.readHolding(255, 0, 1, &value));
    TEST_ASSERT_EQUAL_UINT32(1, tcp.tx.size());
}

// A queued request that the upstream client refuses for good (not Busy) is
// answered and dropped; before, it stayed at the head of the queue for ever.
static void test_gateway_queue_does_not_stall() {
    FakePort down(true);
    FakePort up(false, true);
    Gateway gateway(down, up, &now, 1000);
    TEST_ASSERT_TRUE(gateway.addRoute(1, 1));
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    Frame a = request(1, pdu, sizeof(pdu));
    a.transactionId = 0x31;
    down.push(a);
    gateway.task();
    Frame b = request(1, pdu, sizeof(pdu));
    b.transactionId = 0x32;
    down.push(b);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, up.tx.size());   // b is queued
    up.setConnected(false);                       // the serial side is lost
    up.setFailSend(true);
    gateway.task();
    gateway.task();
    bool answeredB = false;
    for (const Frame& f : down.tx) {
        if (f.transactionId == 0x32) answeredB = (f.pdu[0] == 0x83);
    }
    TEST_ASSERT_TRUE(answeredB);
}

static void test_gateway_forwards_tcp_to_rtu() {
    FakePort down(true);
    FakePort up(false);
    Gateway gateway(down, up, &now, 1000);
    TEST_ASSERT_TRUE(gateway.addRoute(1, 1));
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    Frame req = request(1, pdu, sizeof(pdu));
    req.transactionId = 0x77;
    down.push(req);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, up.tx.size());
    TEST_ASSERT_EQUAL_UINT8(1, up.tx[0].unit);
    TEST_ASSERT_EQUAL_UINT16(0, up.tx[0].transactionId);
    const uint8_t resp[] = {0x03, 0x02, 0x11, 0x22};
    up.push(response(1, 0, resp, sizeof(resp)));
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, down.tx.size());
    TEST_ASSERT_EQUAL_UINT8(1, down.tx[0].unit);
    TEST_ASSERT_EQUAL_UINT16(0x77, down.tx[0].transactionId);
    TEST_ASSERT_EQUAL_HEX16(0x1122, readU16(down.tx[0].pdu + 2));
}

static void test_gateway_forwards_rtu_to_tcp() {
    FakePort down(false, true);
    FakePort up(true);
    Gateway gateway(down, up, &now, 1000);
    TEST_ASSERT_TRUE(gateway.addRoute(1, 2));
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    Frame req = request(1, pdu, sizeof(pdu));
    req.transactionId = 0x55;
    down.push(req);
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, up.tx.size());
    TEST_ASSERT_EQUAL_UINT8(2, up.tx[0].unit);
    const uint16_t tid = up.tx[0].transactionId;
    const uint8_t resp[] = {0x03, 0x02, 0xAB, 0xCD};
    up.push(response(2, tid, resp, sizeof(resp)));
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, down.tx.size());
    TEST_ASSERT_EQUAL_UINT8(1, down.tx[0].unit);
    TEST_ASSERT_EQUAL_UINT16(0x55, down.tx[0].transactionId);
    TEST_ASSERT_EQUAL_HEX16(0xABCD, readU16(down.tx[0].pdu + 2));
}

static void test_gateway_admits_pending_concurrency() {
    FakePort down(false, true);
    FakePort up(true);
    Gateway gateway(down, up, &now, 1000);
    TEST_ASSERT_TRUE(gateway.addRoute(1, 2));
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    for (uint8_t i = 0; i < MODBUS_MAX_PENDING; ++i) {
        Frame req = request(1, pdu, sizeof(pdu));
        req.transactionId = static_cast<uint16_t>(0x100 + i);
        down.push(req);
        gateway.task();
    }
    // One context per simultaneous upstream request: the gateway is no longer
    // capped at MODBUS_MAX_ROUTES when the client allows more.
    TEST_ASSERT_EQUAL_UINT32(MODBUS_MAX_PENDING, up.tx.size());
}

static void test_gateway_unknown_unit_exception() {
    FakePort down(false, true);
    FakePort up(true);
    Gateway gateway(down, up, &now, 1000);
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    down.push(request(9, pdu, sizeof(pdu)));
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(0, up.tx.size());
    TEST_ASSERT_EQUAL_UINT32(0, down.tx.size());  // serial: silence, do not collide with real slaves
}

static void test_gateway_tcp_unknown_unit_is_0a() {
    FakePort down(true);
    FakePort up(false);
    Gateway gateway(down, up, &now, 1000);
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    down.push(request(9, pdu, sizeof(pdu)));
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(1, down.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x83, down.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x0A, down.tx[0].pdu[1]);
}

static void test_aggregator_multi_slave_into_server_bank() {
    FakePort localPort;
    StaticBank<128, 32> bank;
    StartedServer local(localPort, bank, 0);
    FakePort up1(true), up2(true);
    Client c1(up1, &now, 1000);
    Client c2(up2, &now, 1000);
    Aggregator agg(local, &now);
    bank.add(holding(10), 0, 2);
    bank.add(holding(20), 0, 1);
    TEST_ASSERT_TRUE(agg.addHolding(c1, 1, 0, 10, 2, 1000));
    TEST_ASSERT_TRUE(agg.addHolding(c2, 7, 0, 20, 1, 1000));
    agg.task();
    TEST_ASSERT_EQUAL_UINT32(1, up1.tx.size());
    TEST_ASSERT_EQUAL_UINT32(1, up2.tx.size());
    const uint8_t r1[] = {0x03, 0x04, 0x11, 0x11, 0x22, 0x22};
    const uint8_t r2[] = {0x03, 0x02, 0x33, 0x33};
    up1.push(response(1, up1.tx[0].transactionId, r1, sizeof(r1)));
    up2.push(response(7, up2.tx[0].transactionId, r2, sizeof(r2)));
    agg.task();
    uint16_t v = 0;
    TEST_ASSERT_TRUE(bank.read(holding(10), v));
    TEST_ASSERT_EQUAL_HEX16(0x1111, v);
    TEST_ASSERT_TRUE(bank.read(holding(11), v));
    TEST_ASSERT_EQUAL_HEX16(0x2222, v);
    TEST_ASSERT_TRUE(bank.read(holding(20), v));
    TEST_ASSERT_EQUAL_HEX16(0x3333, v);
}

// addInput() reads input registers of the slave (FC04) into input registers
// of the local map, the same table (APP V1.1b3, 4.3); a SCADA reads them with
// FC04.  The destination must be an input-register block.
static void test_aggregator_input_registers_into_input_registers() {
    FakePort localPort;
    StaticBank<16, 4> bank;
    bank.add(input(30), 0, 2);
    bank.add(holding(40), 0, 2);
    StartedServer local(localPort, bank, 0);
    FakePort upstream(true);
    Client client(upstream, &now, 1000);
    Aggregator agg(local, &now);
    TEST_ASSERT_FALSE(agg.addInput(client, 5, 4, 40, 2, 1000));   // 40 is a holding block
    TEST_ASSERT_TRUE(agg.addInput(client, 5, 4, 30, 2, 1000));
    TEST_ASSERT_TRUE(agg.begin());
    agg.task();
    TEST_ASSERT_EQUAL_UINT32(1, upstream.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x04, upstream.tx[0].pdu[0]);          // FC04 to the slave
    TEST_ASSERT_EQUAL_HEX16(4, readU16(upstream.tx[0].pdu + 1));
    const uint8_t answer[] = {0x04, 0x04, 0x0A, 0x0B, 0x0C, 0x0D};
    upstream.push(response(5, upstream.tx[0].transactionId, answer, sizeof(answer)));
    agg.task();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(input(30), value));
    TEST_ASSERT_EQUAL_HEX16(0x0A0B, value);
    TEST_ASSERT_TRUE(bank.read(input(31), value));
    TEST_ASSERT_EQUAL_HEX16(0x0C0D, value);

    const uint8_t read[] = {0x04, 0x00, 0x1E, 0x00, 0x02};          // SCADA: FC04 30..31
    localPort.push(request(1, read, sizeof(read)));
    local.task();
    TEST_ASSERT_EQUAL_UINT8(0x04, localPort.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_HEX16(0x0A0B, readU16(localPort.tx[0].pdu + 2));
}

static void test_aggregator_rejects_address_wrap() {
    FakePort localPort;
    StaticBank<16, 4> bank;
    StartedServer local(localPort, bank, 0);
    FakePort upstream(true);
    Client client(upstream, &now, 1000);
    Aggregator agg(local, &now);
    // A destination or source block that runs past 0xFFFF is refused: to+count
    // would wrap and the check would look at the wrong registers.
    TEST_ASSERT_FALSE(agg.addHolding(client, 5, 0, 0xFFFF, 2, 1000));
    TEST_ASSERT_FALSE(agg.addHolding(client, 5, 0xFFFF, 0, 2, 1000));
    // Ending exactly at 0xFFFF is valid.
    bank.add(holding(0xFFFE), 0, 2);
    TEST_ASSERT_TRUE(agg.addHolding(client, 5, 0, 0xFFFE, 2, 1000));
}

static void test_aggregator_updates_read_only_map() {
    FakePort localPort;
    StaticBank<16, 4> bank;
    bank.add(holding(10), 0, 2, BlockAccess::ReadOnly);
    StartedServer local(localPort, bank, 0);
    FakePort upstream(true);
    Client client(upstream, &now, 1000);
    Aggregator agg(local, &now);
    TEST_ASSERT_TRUE(agg.begin());
    TEST_ASSERT_TRUE(agg.addHolding(client, 5, 0, 10, 2, 1000));
    agg.task();
    TEST_ASSERT_EQUAL_UINT32(1, upstream.tx.size());
    const uint8_t answer[] = {0x03, 0x04, 0x12, 0x34, 0x56, 0x78};
    upstream.push(response(5, upstream.tx[0].transactionId, answer, sizeof(answer)));
    agg.task();
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(10), value));
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);
    TEST_ASSERT_TRUE(bank.read(holding(11), value));
    TEST_ASSERT_EQUAL_HEX16(0x5678, value);

    // Remote writes to the published map are rejected with 02 (APP 7).
    const uint8_t write[] = {0x06, 0x00, 0x0A, 0xBE, 0xEF};
    localPort.push(request(0, write, sizeof(write)));
    local.task();
    TEST_ASSERT_EQUAL_UINT8(0x86, localPort.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, localPort.tx[0].pdu[1]);
}

static void test_write_protection_and_global_lock() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111, 2);
    bank.add(holding(20), 0x2222, 2, BlockAccess::ReadOnly);
    bank.add(coil(0), 1, 2, BlockAccess::ReadOnly);
    StartedServer server(port, bank, 1);

    const uint8_t single[] = {0x06, 0x00, 0x14, 0xBE, 0xEF};
    port.push(request(1, single, sizeof(single)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x86, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(20), value));
    TEST_ASSERT_EQUAL_HEX16(0x2222, value);

    const uint8_t multi[] = {0x10, 0x00, 0x14, 0x00, 0x02, 0x04, 0x11, 0x11, 0x22, 0x22};
    port.push(request(1, multi, sizeof(multi)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x90, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[1].pdu[1]);
    TEST_ASSERT_TRUE(bank.read(holding(21), value));
    TEST_ASSERT_EQUAL_HEX16(0x2222, value);  // atomic rejection

    const uint8_t coil[] = {0x05, 0x00, 0x00, 0xFF, 0x00};
    port.push(request(1, coil, sizeof(coil)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x85, port.tx[2].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[2].pdu[1]);

    bank.setReadOnly(true);
    const uint8_t write[] = {0x06, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, write, sizeof(write)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x86, port.tx[3].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[3].pdu[1]);
    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[4].pdu[0]);
}

static Result rejectOverLimit(void*, Area, uint16_t, uint16_t value) {
    if (value == 0x00FF) return Result::ServerBusy;
    return value > 0x0100 ? Result::IllegalValue : Result::Ok;
}

#if MODBUS_ENABLE_ON_WRITE
static int g_writeCalls = 0;
static Area g_writeArea = Area::Holding;
static uint16_t g_writeAddress = 0;
static uint16_t g_writeCount = 0;
static uint16_t g_writeValue = 0;
static bool g_writeHadResponse = false;
static FakePort* g_writePort = nullptr;
static void onMasterWrite(void* context, Area area, uint16_t address, uint16_t count) {
    ++g_writeCalls;
    g_writeArea = area;
    g_writeAddress = address;
    g_writeCount = count;
    g_writeValue = 0;
    RegisterBank* bank = static_cast<RegisterBank*>(context);
    if (bank) bank->read(Address{area, address}, g_writeValue);
    g_writeHadResponse = g_writePort && !g_writePort->tx.empty();
}
static void resetWriteSpy(FakePort& port) {
    g_writeCalls = 0;
    g_writeArea = Area::Holding;
    g_writeAddress = 0;
    g_writeCount = 0;
    g_writeValue = 0;
    g_writeHadResponse = false;
    g_writePort = &port;
}
#endif

static void test_write_validator_maps_exceptions() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0);
    bank.setWriteValidator(&rejectOverLimit);
    StartedServer server(port, bank, 1);

    const uint8_t invalid[] = {0x06, 0x00, 0x00, 0x01, 0x01};
    port.push(request(1, invalid, sizeof(invalid)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x86, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[0].pdu[1]);

    const uint8_t busy[] = {0x06, 0x00, 0x00, 0x00, 0xFF};
    port.push(request(1, busy, sizeof(busy)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x86, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x06, port.tx[1].pdu[1]);

    const uint8_t ok[] = {0x06, 0x00, 0x00, 0x00, 0x10};
    port.push(request(1, ok, sizeof(ok)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x06, port.tx[2].pdu[0]);
}

#if MODBUS_ENABLE_ON_WRITE
static void test_on_write_fc06_after_response() {
    FakePort port;
    StaticBank<32, 4> bank;
    bank.add(holding(5), 0x1111, 3);
    StartedServer server(port, bank, 1);
    resetWriteSpy(port);
    server.onWrite(&onMasterWrite, &bank);
    const uint8_t pdu[] = {0x06, 0x00, 0x05, 0x22, 0x22};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);
    TEST_ASSERT_TRUE(g_writeArea == Area::Holding);
    TEST_ASSERT_EQUAL_UINT16(5, g_writeAddress);
    TEST_ASSERT_EQUAL_UINT16(1, g_writeCount);
    TEST_ASSERT_EQUAL_HEX16(0x2222, g_writeValue);
    TEST_ASSERT_TRUE(g_writeHadResponse);
}

static void test_on_write_fc10_one_call_with_count() {
    FakePort port;
    StaticBank<32, 4> bank;
    bank.add(holding(5), 0, 3);
    StartedServer server(port, bank, 1);
    resetWriteSpy(port);
    server.onWrite(&onMasterWrite, &bank);
    const uint8_t pdu[] = {0x10, 0x00, 0x05, 0x00, 0x03, 0x06,
                           0x11, 0x11, 0x22, 0x22, 0x33, 0x33};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);
    TEST_ASSERT_EQUAL_UINT16(5, g_writeAddress);
    TEST_ASSERT_EQUAL_UINT16(3, g_writeCount);
    TEST_ASSERT_EQUAL_HEX16(0x1111, g_writeValue);
}

static void test_on_write_coils() {
    FakePort port;
    StaticBank<32, 4> bank;
    bank.add(coil(0), 0, 4);
    StartedServer server(port, bank, 1);
    resetWriteSpy(port);
    server.onWrite(&onMasterWrite, &bank);
    const uint8_t single[] = {0x05, 0x00, 0x01, 0xFF, 0x00};
    port.push(request(1, single, sizeof(single)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);
    TEST_ASSERT_TRUE(g_writeArea == Area::Coil);
    TEST_ASSERT_EQUAL_UINT16(1, g_writeAddress);
    TEST_ASSERT_EQUAL_UINT16(1, g_writeCount);

    const uint8_t multi[] = {0x0F, 0x00, 0x00, 0x00, 0x02, 0x01, 0x03};
    port.push(request(1, multi, sizeof(multi)));
    server.task();
    TEST_ASSERT_EQUAL_INT(2, g_writeCalls);
    TEST_ASSERT_TRUE(g_writeArea == Area::Coil);
    TEST_ASSERT_EQUAL_UINT16(0, g_writeAddress);
    TEST_ASSERT_EQUAL_UINT16(2, g_writeCount);
}

static void test_on_write_fc16_and_fc17_ranges() {
    FakePort port;
    StaticBank<32, 4> bank;
    bank.add(holding(0), 0x1111, 4);
    StartedServer server(port, bank, 1);
    resetWriteSpy(port);
    server.onWrite(&onMasterWrite, &bank);
    const uint8_t mask[] = {0x16, 0x00, 0x00, 0x00, 0xFF, 0x0F, 0x00};
    port.push(request(1, mask, sizeof(mask)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);
    TEST_ASSERT_TRUE(g_writeArea == Area::Holding);
    TEST_ASSERT_EQUAL_UINT16(0, g_writeAddress);
    TEST_ASSERT_EQUAL_UINT16(1, g_writeCount);

    const uint8_t rw[] = {
        0x17, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x01, 0x02, 0xBE, 0xEF
    };
    port.push(request(1, rw, sizeof(rw)));
    server.task();
    TEST_ASSERT_EQUAL_INT(2, g_writeCalls);
    TEST_ASSERT_EQUAL_UINT16(2, g_writeAddress);  // write range, not read range
    TEST_ASSERT_EQUAL_UINT16(1, g_writeCount);
}

static void test_on_write_same_value_and_rejections() {
    FakePort port;
    StaticBank<32, 4> bank;
    bank.add(holding(0), 0x1234, 3);
    bank.add(holding(10), 0, 1, BlockAccess::ReadOnly);
    StartedServer server(port, bank, 1);
    resetWriteSpy(port);
    server.onWrite(&onMasterWrite, &bank);
    const uint8_t same[] = {0x06, 0x00, 0x00, 0x12, 0x34};
    port.push(request(1, same, sizeof(same)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);  // same value still notifies

    const uint8_t readonly[] = {0x06, 0x00, 0x0A, 0x00, 0x01};
    port.push(request(1, readonly, sizeof(readonly)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);

    const uint8_t missing[] = {0x10, 0x00, 0x01, 0x00, 0x03, 0x06,
                               0x01, 0x01, 0x02, 0x02, 0x03, 0x03};
    port.push(request(1, missing, sizeof(missing)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(1), value));
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);

    bank.setWriteValidator(&rejectOverLimit);
    const uint8_t rejected[] = {0x06, 0x00, 0x00, 0x01, 0x01};
    port.push(request(1, rejected, sizeof(rejected)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);
    bank.setWriteValidator(nullptr);

    server.onAuthorize(&denyAll);
    const uint8_t denied[] = {0x06, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, denied, sizeof(denied)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);

    const uint8_t malformed[] = {0x06, 0x00, 0x00};
    port.push(request(1, malformed, sizeof(malformed)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);

    const uint8_t fileWrite[] = {0x15, 0x09, 0x06, 0x00, 0x01, 0x00, 0x00,
                                 0x00, 0x01, 0x11, 0x11};
    port.push(request(1, fileWrite, sizeof(fileWrite)));
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);  // FC15 has its own hook
}

static void test_on_write_broadcast_notifies_once() {
    FakePort port(false, true);
    StaticBank<32, 4> bank;
    bank.add(holding(0), 0, 2);
    StartedServer server(port, bank, 1);
    resetWriteSpy(port);
    server.onWrite(&onMasterWrite, &bank);
    Frame broadcast = request(0, nullptr, 0);
    broadcast.size = 5;
    broadcast.pdu[0] = 0x06;
    broadcast.pdu[1] = 0;
    broadcast.pdu[2] = 1;
    broadcast.pdu[3] = 0;
    broadcast.pdu[4] = 9;
    broadcast.broadcast = true;
    port.push(broadcast);
    server.task();
    TEST_ASSERT_EQUAL_INT(1, g_writeCalls);
    TEST_ASSERT_TRUE(port.tx.empty());
}

static void test_on_write_not_for_application_or_listen_only() {
    FakePort port;
    StaticBank<32, 4> bank;
    bank.add(holding(0), 0, 2);
    StartedServer server(port, bank, 1);
    resetWriteSpy(port);
    server.onWrite(&onMasterWrite, &bank);
    TEST_ASSERT_TRUE(bank.write(holding(0), 1));
    TEST_ASSERT_TRUE(bank.update(holding(1), 2));
    TEST_ASSERT_EQUAL_INT(0, g_writeCalls);

    const uint8_t listen[] = {0x08, 0x00, 0x04, 0x00, 0x00};
    port.push(request(1, listen, sizeof(listen)));
    server.task();
    const uint8_t write[] = {0x06, 0x00, 0x00, 0x00, 0x05};
    port.push(request(1, write, sizeof(write)));
    server.task();
    TEST_ASSERT_EQUAL_INT(0, g_writeCalls);
}

static void test_on_write_not_for_aggregator() {
    FakePort localPort;
    FakePort upstream(true);
    StaticBank<32, 4> bank;
    bank.add(holding(0), 0, 2);
    StartedServer local(localPort, bank, 0);
    resetWriteSpy(localPort);
    local.onWrite(&onMasterWrite, &bank);
    Client client(upstream, &now, 1000);
    Aggregator agg(local, &now);
    TEST_ASSERT_TRUE(agg.begin());
    TEST_ASSERT_TRUE(agg.addHolding(client, 5, 0, 0, 2, 1000));
    agg.task();
    const uint8_t answer[] = {0x03, 0x04, 0x11, 0x11, 0x22, 0x22};
    upstream.push(response(5, upstream.tx[0].transactionId, answer, sizeof(answer)));
    agg.task();
    TEST_ASSERT_EQUAL_INT(0, g_writeCalls);
}
#endif

static bool g_peerSeen = false;
static bool authPeer(void*, const PeerInfo& peer, uint8_t function, uint16_t address) {
    g_peerSeen = (strcmp(peer.address, "192.168.1.9") == 0 && peer.port == 1502 &&
                  peer.connection == 3 && peer.secure && peer.role == 7 &&
                  function == 0x03 && address == 0);
    return g_peerSeen;
}

static void test_authorization_receives_peer_info() {
    PeerPort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    StartedServer server(port, bank, 1);
    server.onAuthorizePeer(&authPeer);
    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_TRUE(g_peerSeen);
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[0].pdu[0]);
}

static bool authOnlyLowAddresses(void*, const PeerInfo&, uint8_t, uint16_t address) {
    return address < 10;
}

static void test_authorization_checks_fc17_write_range_with_legacy_hook() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111, 1);
    bank.add(holding(20), 0x2222, 1);
    StartedServer server(port, bank, 1);
    server.onAuthorizePeer(&authOnlyLowAddresses);
    const uint8_t pdu[] = {
        0x17, 0x00, 0x00, 0x00, 0x01, 0x00, 0x14, 0x00, 0x01, 0x02, 0xBE, 0xEF
    };
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x97, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[0].pdu[1]);
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(20), value));
    TEST_ASSERT_EQUAL_HEX16(0x2222, value);
}

static AuthRequest g_authRequest;
static bool authWriteRange(void*, const PeerInfo&, const AuthRequest& request) {
    g_authRequest = request;
    return !request.isWrite || (request.writeAddress + request.writeCount) <= 10;
}

static void test_authorization_request_checks_full_write_range() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0, 20);
    StartedServer server(port, bank, 1);
    server.onAuthorizeRequest(&authWriteRange);
    const uint8_t pdu[] = {
        0x10, 0x00, 0x09, 0x00, 0x05, 0x0A,
        0x11, 0x11, 0x22, 0x22, 0x33, 0x33, 0x44, 0x44, 0x55, 0x55
    };
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x90, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[0].pdu[1]);
    TEST_ASSERT_TRUE(g_authRequest.isWrite);
    TEST_ASSERT_EQUAL_UINT16(9, g_authRequest.writeAddress);
    TEST_ASSERT_EQUAL_UINT16(5, g_authRequest.writeCount);
}

static void test_rejected_begin_keeps_server_blocked() {
    FakePort port(false, true);
    StaticBank<128, 32> bank;
    Server server(port, bank, 0);
    TEST_ASSERT_FALSE(server.begin());
    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(77, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
}

static void test_server_does_not_serve_before_begin() {
    FakePort port;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    Server server(port, bank, 1);
    const uint8_t read[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
    TEST_ASSERT_TRUE(server.begin());
    port.rx.clear();
    port.push(request(1, read, sizeof(read)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
}

static void test_fc07_without_hooks_is_illegal_function() {
    FakePort port;
    StaticBank<128, 32> bank;
    StartedServer server(port, bank, 1);
    const uint8_t status[] = {0x07};
    port.push(request(1, status, sizeof(status)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x87, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[0].pdu[1]);
}

class IdOrderHooks : public DeviceHooks {
  public:
    Result serverId(uint8_t* data, uint16_t capacity, uint16_t& length) override {
        if (capacity < 3) return Result::ServerFailure;
        memcpy(data, "DEV", 3);
        length = 3;
        return Result::Ok;
    }
    uint8_t runIndicator() override { return 0x00; }
    Result additionalData(uint8_t* data, uint16_t capacity, uint16_t& length) override {
        if (capacity < 2) return Result::ServerFailure;
        memcpy(data, "XY", 2);
        length = 2;
        return Result::Ok;
    }
};

static void test_fc11_field_order_and_capacity() {
    FakePort port(false, true);   // 07/0B/0C/11 are serial-line functions
    StaticBank<128, 32> bank;
    IdOrderHooks hooks;
    StartedServer server(port, bank, 1, &hooks);
    const uint8_t id[] = {0x11};
    port.push(request(1, id, sizeof(id)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x11, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(6, port.tx[0].pdu[1]);
    TEST_ASSERT_EQUAL_UINT8('D', port.tx[0].pdu[2]);
    TEST_ASSERT_EQUAL_UINT8('E', port.tx[0].pdu[3]);
    TEST_ASSERT_EQUAL_UINT8('V', port.tx[0].pdu[4]);
    TEST_ASSERT_EQUAL_UINT8(0x00, port.tx[0].pdu[5]);
    TEST_ASSERT_EQUAL_UINT8('X', port.tx[0].pdu[6]);
    TEST_ASSERT_EQUAL_UINT8('Y', port.tx[0].pdu[7]);
    TEST_ASSERT_EQUAL_UINT16(8, port.tx[0].size);
}

class LongIdHooks : public DeviceHooks {
  public:
    const char* deviceId(uint8_t objectId) override {
        if (objectId == 0) return longName_;
        if (objectId == 1) return "P1";
        return nullptr;
    }
    char longName_[251] = {0};
    LongIdHooks() {
        for (uint16_t i = 0; i < 250; ++i) longName_[i] = 'A';
    }
};

class GapIdHooks : public DeviceHooks {
  public:
    const char* deviceId(uint8_t objectId) override {
        static const char* values[] = {"V", "P", "1", nullptr, "N", "M", "A"};
        if (objectId < 7) return values[objectId];
        if (objectId == 0x80 && private_) return "X";
        return nullptr;
    }
    uint8_t deviceIdConformity() override {
        return fixed_ ? fixed_ : DeviceHooks::deviceIdConformity();
    }
    bool private_ = false;
    uint8_t fixed_ = 0;
};

// APP V1.1b3 6.21: an Object Id that matches no known object restarts the
// stream at object 0.
static void test_fc2b_unknown_object_restarts_stream() {
    StaticBank<128, 32> bank;
    GapIdHooks hooks;
    const uint8_t pdu[] = {0x2B, 0x0E, 0x02, 0x03};  // object 3 does not exist
    Frame frame = request(1, pdu, sizeof(pdu));
    Pdu::process(frame, bank, &hooks);
    TEST_ASSERT_EQUAL_UINT8(0x2B, frame.pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, frame.pdu[2]);
    TEST_ASSERT_EQUAL_UINT8(6, frame.pdu[6]);     // objects 0,1,2,4,5,6
    TEST_ASSERT_EQUAL_UINT8(0x00, frame.pdu[7]);  // starts at object 0

    const uint8_t beyond[] = {0x2B, 0x0E, 0x01, 0x05};  // 5 is not a basic object
    Frame second = request(1, beyond, sizeof(beyond));
    Pdu::process(second, bank, &hooks);
    TEST_ASSERT_EQUAL_UINT8(3, second.pdu[6]);
    TEST_ASSERT_EQUAL_UINT8(0x00, second.pdu[7]);

    const uint8_t known[] = {0x2B, 0x0E, 0x02, 0x04};  // a known object starts there
    Frame third = request(1, known, sizeof(known));
    Pdu::process(third, bank, &hooks);
    TEST_ASSERT_EQUAL_UINT8(3, third.pdu[6]);
    TEST_ASSERT_EQUAL_UINT8(0x04, third.pdu[7]);

    const uint8_t single[] = {0x2B, 0x0E, 0x04, 0x03};  // individual access -> 02
    Frame fourth = request(1, single, sizeof(single));
    Pdu::process(fourth, bank, &hooks);
    TEST_ASSERT_EQUAL_UINT8(0xAB, fourth.pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, fourth.pdu[1]);
}

// APP V1.1b3 6.21: asked for a level above its conformity level, the device
// answers at its actual level; the default level follows the objects it has.
static void test_fc2b_answers_at_actual_conformity_level() {
    StaticBank<128, 32> bank;
    GapIdHooks hooks;
    const uint8_t extended[] = {0x2B, 0x0E, 0x03, 0x00};
    Frame frame = request(1, extended, sizeof(extended));
    Pdu::process(frame, bank, &hooks);
    TEST_ASSERT_EQUAL_UINT8(0x82, frame.pdu[3]);  // regular objects, no private ones
    TEST_ASSERT_EQUAL_UINT8(0x03, frame.pdu[2]);  // read code echoed
    TEST_ASSERT_EQUAL_UINT8(6, frame.pdu[6]);

    hooks.private_ = true;
    Frame withPrivate = request(1, extended, sizeof(extended));
    Pdu::process(withPrivate, bank, &hooks);
    TEST_ASSERT_EQUAL_UINT8(0x83, withPrivate.pdu[3]);
    TEST_ASSERT_EQUAL_UINT8(7, withPrivate.pdu[6]);

    hooks.fixed_ = 0x81;  // the device declares basic only
    const uint8_t regular[] = {0x2B, 0x0E, 0x02, 0x00};
    Frame basic = request(1, regular, sizeof(regular));
    Pdu::process(basic, bank, &hooks);
    TEST_ASSERT_EQUAL_UINT8(0x81, basic.pdu[3]);
    TEST_ASSERT_EQUAL_UINT8(3, basic.pdu[6]);  // objects 0,1,2 only
}

static void test_fc2b_conformity_stable_and_long_object() {
    FakePort port;
    StaticBank<128, 32> bank;
    LongIdHooks hooks;
    StartedServer server(port, bank, 1, &hooks);

    const uint8_t basic[] = {0x2B, 0x0E, 0x01, 0x00};
    port.push(request(1, basic, sizeof(basic)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x81, port.tx[0].pdu[3]);  // only basic objects -> 0x81
    TEST_ASSERT_EQUAL_UINT8(1, port.tx[0].pdu[6]);  // object 0 skipped, object 1 returned
    TEST_ASSERT_EQUAL_UINT8(1, port.tx[0].pdu[7]);

    const uint8_t regular[] = {0x2B, 0x0E, 0x02, 0x00};
    port.push(request(1, regular, sizeof(regular)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x81, port.tx[1].pdu[3]);

    const uint8_t specific[] = {0x2B, 0x0E, 0x04, 0x00};
    port.push(request(1, specific, sizeof(specific)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0xAB, port.tx[2].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x04, port.tx[2].pdu[1]);
}

static void test_file_record_address_validation() {
    FakePort port;
    StaticBank<128, 32> bank;
    TestHooks hooks;
    StartedServer server(port, bank, 1, &hooks);

    const uint8_t badFile[] = {0x14, 0x07, 0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, badFile, sizeof(badFile)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x94, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);

    const uint8_t badRecord[] = {0x15, 0x09, 0x06, 0x00, 0x01, 0x27, 0x10,
                                 0x00, 0x01, 0x12, 0x34};
    port.push(request(1, badRecord, sizeof(badRecord)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x95, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[1].pdu[1]);
}

static void test_client_send_failure_does_not_callback() {
    FailingPort port;
    Client client(port, &now, 1000);
    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    TEST_ASSERT_FALSE(g_called);
    TEST_ASSERT_TRUE(client.lastError() == Result::Busy);
}

static void test_client_next_request_timeout() {
    FakePort port(true);
    Client client(port, &now, 1000);
    uint16_t value = 0;
    client.setNextTimeout(100);
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    g_now += 150;
    g_called = false;
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Timeout);

    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    g_now += 150;
    client.task();
    TEST_ASSERT_FALSE(g_called);  // default 1000 ms still pending
    g_now += 1000;
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Timeout);
}

static void test_client_invalid_argument_sets_last_error() {
    FakePort port;
    Client client(port, &now, 1000);
    uint16_t values[2] = {0, 0};
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 200, values));
    TEST_ASSERT_TRUE(client.lastError() == Result::InvalidArgument);
    TEST_ASSERT_FALSE(client.readHolding(1, 0, 1, nullptr));
    TEST_ASSERT_TRUE(client.lastError() == Result::InvalidArgument);
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
}

static void test_register_bank_rejects_multiregister_wrap() {
    StaticBank<8, 2> bank;
    bank.add(holding(0xFFFF), 0, 1);
    const uint16_t values[2] = {1, 2};
    TEST_ASSERT_FALSE(bank.write(holding(0xFFFF), values, 2));
    uint16_t output[2] = {0, 0};
    TEST_ASSERT_FALSE(bank.read(holding(0xFFFF), output, 2));
    TEST_ASSERT_EQUAL_UINT32(1, bank.count());
}

// In host builds Text is const char*; on AVR it is a flash pointer that is
// only readable through Arduino printing, so this test runs on the host.
static void test_to_string_covers_every_code() {
    const Result results[] = {
        Result::Ok, Result::IllegalFunction, Result::IllegalAddress,
        Result::IllegalValue, Result::ServerFailure, Result::Acknowledge,
        Result::ServerBusy, Result::MemoryParity, Result::GatewayPathUnavailable,
        Result::GatewayTargetFailed, Result::NoResponse, Result::BadFrame,
        Result::Timeout, Result::Busy, Result::CrcError, Result::FrameError,
        Result::ConnectionLost, Result::ProtocolError, Result::InvalidArgument,
        Result::ExceptionReceived
    };
    for (Result r : results) {
        const Text text = toString(r);
        TEST_ASSERT_NOT_NULL(text);
        TEST_ASSERT_TRUE(strlen(text) > 0);
        TEST_ASSERT_TRUE(strcmp(text, "unknown") != 0);
    }
    const Exception exceptions[] = {
        Exception::None, Exception::IllegalFunction, Exception::IllegalAddress,
        Exception::IllegalValue, Exception::ServerFailure, Exception::Acknowledge,
        Exception::ServerBusy, Exception::MemoryParity,
        Exception::GatewayPathUnavailable, Exception::GatewayTargetFailed
    };
    for (Exception e : exceptions) {
        const Text text = toString(e);
        TEST_ASSERT_NOT_NULL(text);
        TEST_ASSERT_TRUE(strlen(text) > 0);
        TEST_ASSERT_TRUE(strcmp(text, "unknown exception") != 0);
    }
    // An unassigned code reports the unknown text instead of a null pointer.
    TEST_ASSERT_EQUAL_STRING("unknown", toString(static_cast<Result>(0x7F)));
    TEST_ASSERT_EQUAL_STRING("unknown exception", toString(static_cast<Exception>(0x7F)));
}

static void test_register_bank_area_shortcuts() {
    StaticBank<32, 4> bank;
    uint16_t holdingValues[2] = {0, 0};
    uint16_t coilValues[2] = {0, 0};
    uint16_t inputValues[1] = {7};
    uint16_t discreteValues[1] = {1};
    TEST_ASSERT_TRUE(bank.addHolding(5, holdingValues, 2));
    TEST_ASSERT_TRUE(bank.addCoils(0, coilValues, 2));
    TEST_ASSERT_TRUE(bank.addInputs(0, inputValues, 1));
    TEST_ASSERT_TRUE(bank.addDiscretes(0, discreteValues, 1));
    TEST_ASSERT_TRUE(bank.contains(holding(5)));
    TEST_ASSERT_TRUE(bank.contains(coil(1)));
    TEST_ASSERT_TRUE(bank.contains(input(0)));
    TEST_ASSERT_TRUE(bank.contains(discrete(0)));
    // Inputs and discrete inputs are never written by the master (FC04/FC02 only).
    FakePort port;
    StartedServer server(port, bank, 1);
    const uint8_t writeInput[] = {0x06, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, writeInput, sizeof(writeInput)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x86, port.tx[0].pdu[0]);
    const uint8_t readInput[] = {0x04, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, readInput, sizeof(readInput)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x04, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_HEX16(7, readU16(port.tx[1].pdu + 2));
}

static void test_register_bank_pointer() {
    StaticBank<16, 4> bank;
    uint16_t values[4] = {0, 0, 0, 0};
    TEST_ASSERT_TRUE(bank.addHolding(100, values, 4));
    uint16_t* first = bank.pointer(holding(100));
    uint16_t* last = bank.pointer(holding(103));
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_NOT_NULL(last);
    TEST_ASSERT_EQUAL_PTR(&values[0], first);
    TEST_ASSERT_EQUAL_PTR(&values[3], last);
    TEST_ASSERT_NULL(bank.pointer(holding(99)));
    TEST_ASSERT_NULL(bank.pointer(holding(104)));
    TEST_ASSERT_NULL(bank.pointer(coil(0)));
    *first = 0x1234;
    TEST_ASSERT_EQUAL_HEX16(0x1234, values[0]);
    // Works on a read-only block too: pointer() is owner-side access.
    uint16_t constant = 42;
    TEST_ASSERT_TRUE(bank.addHolding(200, &constant, 1, BlockAccess::ReadOnly));
    uint16_t* locked = bank.pointer(holding(200));
    TEST_ASSERT_NOT_NULL(locked);
    *locked = 43;
    TEST_ASSERT_EQUAL_HEX16(43, constant);
}

static void test_coil_bool_semantics() {
    uint16_t storage[2] = {5, 0};
    Coil first(storage[0]);
    Coil second(storage[1]);
    TEST_ASSERT_TRUE(static_cast<bool>(first));   // any non-zero reads as true
    TEST_ASSERT_FALSE(static_cast<bool>(second));
    first = false;
    TEST_ASSERT_EQUAL_HEX16(0, storage[0]);
    first = true;
    TEST_ASSERT_EQUAL_HEX16(1, storage[0]);       // exactly 1, like the server
    storage[1] = 7;
    second = first;                               // copies the value, not the binding
    TEST_ASSERT_EQUAL_HEX16(1, storage[1]);
    second = false;
    TEST_ASSERT_EQUAL_HEX16(1, storage[0]);       // still bound to its own element
    TEST_ASSERT_EQUAL_HEX16(0, storage[1]);
}

static void test_coil_with_master_writes() {
    FakePort port;
    StaticBank<16, 4> bank;
    uint16_t holdingValues[1] = {0};
    uint16_t coilValues[1] = {0};
    TEST_ASSERT_TRUE(bank.addHolding(0, holdingValues, 1));
    TEST_ASSERT_TRUE(bank.addCoils(0, coilValues, 1));
    Coil led(coilValues[0]);
    StartedServer server(port, bank, 1);
    const uint8_t writeCoil[] = {0x05, 0x00, 0x00, 0xFF, 0x00};
    port.push(request(1, writeCoil, sizeof(writeCoil)));
    server.task();
    TEST_ASSERT_TRUE(static_cast<bool>(led));     // FC05 reaches the Coil
    led = false;                                  // sketch side
    const uint8_t readCoil[] = {0x01, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, readCoil, sizeof(readCoil)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x01, port.tx[1].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x00, port.tx[1].pdu[2] & 0x01);
}

static void test_named_reference_and_pointer_binding() {
    StaticBank<8, 2> bank;
    TEST_ASSERT_TRUE(bank.add(holding(3), 0, 2));
    uint16_t& setpoint = *bank.pointer(holding(3));
    uint16_t& measured = *bank.pointer(holding(4));
    setpoint = 235;
    uint16_t value = 0;
    TEST_ASSERT_TRUE(bank.read(holding(3), value));
    TEST_ASSERT_EQUAL_HEX16(235, value);
    measured = 220;
    TEST_ASSERT_TRUE(bank.read(holding(4), value));
    TEST_ASSERT_EQUAL_HEX16(220, value);
    uint16_t rawCoil = 0;
    Coil spare(rawCoil);
    spare = true;
    TEST_ASSERT_EQUAL_HEX16(1, rawCoil);
}

// ---- PollTable (easy layer) ------------------------------------------------

static void pollAnswerHolding(FakePort& port, uint8_t unit, uint16_t first,
                              std::initializer_list<uint16_t> values) {
    Frame response = request(unit, nullptr, 0);
    response.transactionId = 0;
    response.size = static_cast<uint16_t>(2 + values.size() * 2);
    response.pdu[0] = 0x03;
    response.pdu[1] = static_cast<uint8_t>(values.size() * 2);
    uint16_t index = 0;
    for (uint16_t value : values) {
        writeU16(response.pdu + 2 + index * 2, value);
        ++index;
    }
    (void)first;
    response.response = true;
    port.push(response);
}

static void test_poll_schedule_respects_intervals() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t fast[1] = {0};
    uint16_t slow[1] = {0};
    TEST_ASSERT_EQUAL_INT8(0, table.readHolding(1, 0, 1, fast, 100));
    TEST_ASSERT_EQUAL_INT8(1, table.readHolding(1, 10, 1, slow, 500));
    g_now = 1000;
    table.task();                       // starts line 0
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    pollAnswerHolding(port, 1, 0, {0xAAAA});
    table.task();                       // completes 0, starts 1
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());
    pollAnswerHolding(port, 1, 10, {0xBBBB});
    table.task();                       // completes 1
    g_now += 100;                       // line 0 due again (line 1 still not)
    table.task();
    TEST_ASSERT_EQUAL_UINT32(3, port.tx.size());
    TEST_ASSERT_EQUAL_HEX16(0, readU16(port.tx[2].pdu + 1));  // line 0, address 0
    g_now += 50;                        // line 1 is not due (500 ms)
    pollAnswerHolding(port, 1, 0, {0x1111});
    table.task();
    TEST_ASSERT_EQUAL_UINT32(3, port.tx.size());
    TEST_ASSERT_EQUAL_HEX16(0x1111, fast[0]);
    TEST_ASSERT_EQUAL_HEX16(0xBBBB, slow[0]);
}

static void test_poll_single_transaction_in_flight() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t a[1] = {0};
    uint16_t b[1] = {0};
    TEST_ASSERT_EQUAL_INT8(0, table.readHolding(1, 0, 1, a, 10));
    TEST_ASSERT_EQUAL_INT8(1, table.readHolding(1, 1, 1, b, 10));
    table.task();
    table.task();
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());  // never two in flight
}

static void test_poll_fair_rotation_serves_slow_line() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t fast[1] = {0};
    uint16_t slow[1] = {0};
    TEST_ASSERT_EQUAL_INT8(0, table.readHolding(1, 0, 1, fast, 1));
    TEST_ASSERT_EQUAL_INT8(1, table.readHolding(2, 0, 1, slow, 100));
    for (uint8_t i = 0; i < 4; ++i) {
        table.task();
        pollAnswerHolding(port, 1, 0, {0x1111});
        table.task();
        g_now += 1;
    }
    bool sawSlow = false;
    for (const Frame& frame : port.tx) {
        if (frame.unit == 2) sawSlow = true;
    }
    TEST_ASSERT_TRUE(sawSlow);
}

static void test_poll_success_updates_values_and_status() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t values[2] = {0, 0};
    const int8_t line = table.readHolding(3, 0, 2, values, 100);
    TEST_ASSERT_EQUAL_INT8(0, line);
    TEST_ASSERT_FALSE(table.ok(line));          // not ok before the first answer
    table.task();
    pollAnswerHolding(port, 3, 0, {0x1234, 0x5678});
    table.task();
    TEST_ASSERT_TRUE(table.ok(line));
    TEST_ASSERT_EQUAL_UINT8(0, table.fails(line));
    TEST_ASSERT_EQUAL_HEX16(0x1234, values[0]);
    TEST_ASSERT_EQUAL_HEX16(0x5678, values[1]);
    TEST_ASSERT_TRUE(table.lastResult(line) == Result::Ok);
}

static void test_poll_timeout_keeps_previous_values() {
    FakePort port;
    Client client(port, &now, 100);
    PollTable table(client, &now);
    uint16_t values[1] = {0xBEEF};
    const int8_t line = table.readHolding(1, 0, 1, values, 50);
    table.task();
    g_now += 200;                               // no answer
    table.task();
    TEST_ASSERT_FALSE(table.ok(line));
    TEST_ASSERT_EQUAL_UINT8(1, table.fails(line));
    TEST_ASSERT_TRUE(table.lastResult(line) == Result::Timeout);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, values[0]);
}

static void test_poll_slave_exception_is_reported() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    const int8_t line = table.readHolding(1, 0, 1, values, 100);
    table.task();
    const uint8_t exception[] = {0x83, 0x02};
    port.push(response(1, 0, exception, sizeof(exception)));
    table.task();
    TEST_ASSERT_TRUE(table.lastResult(line) == Result::ExceptionReceived);
    TEST_ASSERT_FALSE(table.ok(line));
    TEST_ASSERT_EQUAL_UINT8(1, table.fails(line));
}

static void test_poll_slow_down_and_recover() {
    FakePort port;
    Client client(port, &now, 50);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    const int8_t line = table.readHolding(1, 0, 1, values, 100);
    // Three consecutive timeouts push the line to the slow period.
    for (uint8_t i = 0; i < MODBUS_EASY_SLOW_AFTER; ++i) {
        table.task();
        g_now += 200;
        table.task();
        g_now += 100;
    }
    TEST_ASSERT_EQUAL_UINT8(MODBUS_EASY_SLOW_AFTER, table.fails(line));
    const uint32_t attempts = static_cast<uint32_t>(port.tx.size());
    g_now += 200;                                  // normal interval, still slowed
    table.task();
    TEST_ASSERT_EQUAL_UINT32(attempts, port.tx.size());
    g_now += MODBUS_EASY_SLOW_MS;                  // slow period reached
    table.task();
    TEST_ASSERT_EQUAL_UINT32(attempts + 1, port.tx.size());
    pollAnswerHolding(port, 1, 0, {0x0001});
    table.task();                                  // recovery
    TEST_ASSERT_EQUAL_UINT8(0, table.fails(line));
    TEST_ASSERT_TRUE(table.ok(line));
    g_now += 100;                                  // normal cadence again
    table.task();
    TEST_ASSERT_EQUAL_UINT32(attempts + 2, port.tx.size());
}

static void test_poll_other_line_keeps_cadence_while_one_fails() {
    FakePort port;
    Client client(port, &now, 50);
    PollTable table(client, &now);
    uint16_t failing[1] = {0};
    uint16_t healthy[1] = {0};
    TEST_ASSERT_EQUAL_INT8(0, table.readHolding(1, 0, 1, failing, 100));
    TEST_ASSERT_EQUAL_INT8(1, table.readHolding(2, 0, 1, healthy, 100));
    // Unit 1 never answers; unit 2 always does.  Answer whatever is pending.
    for (uint8_t i = 0; i < 16; ++i) {
        table.task();
        if (!port.tx.empty() && port.tx.back().unit == 2) {
            pollAnswerHolding(port, 2, 0, {0x0002});
        }
        table.task();
        g_now += 60;   // longer than the 50 ms timeout of the dead line
    }
    TEST_ASSERT_TRUE(table.fails(0) >= MODBUS_EASY_SLOW_AFTER);
    TEST_ASSERT_TRUE(table.ok(1));
    TEST_ASSERT_EQUAL_UINT8(0, table.fails(1));
    TEST_ASSERT_EQUAL_HEX16(0x0002, healthy[0]);
}

static void test_poll_busy_is_not_a_failure() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t first[1] = {0};
    uint16_t second[1] = {0};
    // Fill the pending table by hand so Client answers Busy to the table.
    TEST_ASSERT_TRUE(client.readHolding(9, 0, 1, first, &onResponse, nullptr));
    const int8_t line = table.readHolding(1, 0, 1, second, 100);
    table.task();
    TEST_ASSERT_EQUAL_UINT8(0, table.fails(line));
    g_called = false;
    client.task();
    pollAnswerHolding(port, 9, 0, {0x0009});
    client.task();
    table.task();                        // bus free again: line 0 is sent
    TEST_ASSERT_EQUAL_UINT8(0, table.fails(line));
    TEST_ASSERT_TRUE(table.lastResult(line) == Result::Ok);
}

static void test_poll_broadcast_write_once() {
    FakePort port(false, true);                 // serial line: broadcast applies
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t command[1] = {5};
    const int8_t line = table.writeHolding(0, 7, 1, command, 0);  // on demand
    TEST_ASSERT_EQUAL_INT8(0, line);
    TEST_ASSERT_TRUE(table.request(line));
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0, port.tx[0].unit);
    TEST_ASSERT_EQUAL_HEX16(7, readU16(port.tx[0].pdu + 1));
    TEST_ASSERT_TRUE(table.ok(line));    // sent once, no answer expected
    // Must not block the table: a normal line still runs after the turnaround.
    uint16_t values[1] = {0};
    const int8_t normal = table.readHolding(1, 0, 1, values, 100);
    g_now += 150;                        // past the 100 ms broadcast turnaround
    table.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(1, port.tx[1].unit);
    TEST_ASSERT_TRUE(table.fails(normal) == 0);
}

// A broadcast that fails locally for good (link lost) ends that request: it is not
// queued again on every pass, pending() turns false and the failure counts once.
static void test_poll_broadcast_definitive_failure_ends_request() {
    FakePort port(false, true);
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t command[1] = {5};
    const int8_t line = table.writeHolding(0, 7, 1, command, 0);  // on demand
    port.setConnected(false);
    port.setFailSend(true);
    TEST_ASSERT_TRUE(table.request(line));
    table.task();
    table.task();
    table.task();
    table.task();
    TEST_ASSERT_FALSE(table.pending(line));
    TEST_ASSERT_FALSE(table.ok(line));
    TEST_ASSERT_TRUE(table.lastResult(line) == Result::ConnectionLost);
    TEST_ASSERT_EQUAL_UINT8(1, table.fails(line));
    // Only a new request() sends it again.
    port.setConnected(true);
    port.setFailSend(false);
    table.task();
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());
    TEST_ASSERT_TRUE(table.request(line));
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_TRUE(table.ok(line));
}

// During the turnaround the client answers Busy: the broadcast request stays queued,
// no failure is counted, and it goes out once when the turnaround ends.
static void test_poll_broadcast_busy_keeps_request() {
    FakePort port(false, true);
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t a[1] = {1};
    uint16_t b[1] = {2};
    const int8_t first = table.writeHolding(0, 1, 1, a, 0);
    const int8_t second = table.writeHolding(0, 2, 1, b, 0);
    g_now = 7000;
    TEST_ASSERT_TRUE(table.request(first));
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_TRUE(table.request(second));
    table.task();                          // turnaround: Busy
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_TRUE(table.pending(second));
    TEST_ASSERT_EQUAL_UINT8(0, table.fails(second));
    g_now += 100;
    table.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());
    TEST_ASSERT_FALSE(table.pending(second));
    TEST_ASSERT_TRUE(table.ok(second));
    table.task();
    g_now += 200;
    table.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());   // sent exactly once
    g_now = 1000;
}

static void test_poll_rejects_bad_lines() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    TEST_ASSERT_EQUAL_INT8(-1, table.readHolding(0, 0, 1, values, 100));  // read to unit 0
    TEST_ASSERT_EQUAL_INT8(-1, table.readCoils(1, 0, 1, nullptr, 100));   // no buffer
    for (uint8_t i = 0; i < MODBUS_EASY_POLLS; ++i) {
        TEST_ASSERT_EQUAL_INT8(static_cast<int8_t>(i), table.readHolding(1, i, 1, values, 100));
    }
    TEST_ASSERT_EQUAL_INT8(-1, table.readHolding(1, 0, 1, values, 100));  // full
}

static void test_poll_rejects_out_of_range_counts() {
    FakePort port;
    Client client(port, &now, 1000);
    static uint16_t words[kMaxReadWords];
    static bool bits[kMaxReadBits];
    PollTable limits(client, &now);
    // One count above the protocol limit of each operation is refused.
    TEST_ASSERT_EQUAL_INT8(-1, limits.readHolding(1, 0, kMaxReadWords + 1, words, 100));
    TEST_ASSERT_EQUAL_INT8(-1, limits.readInputs(1, 0, kMaxReadWords + 1, words, 100));
    TEST_ASSERT_EQUAL_INT8(-1, limits.readCoils(1, 0, kMaxReadBits + 1, bits, 100));
    TEST_ASSERT_EQUAL_INT8(-1, limits.readDiscretes(1, 0, kMaxReadBits + 1, bits, 100));
    TEST_ASSERT_EQUAL_INT8(-1, limits.writeHolding(1, 0, kMaxWriteWords + 1, words, 100));
    TEST_ASSERT_EQUAL_INT8(-1, limits.writeCoils(1, 0, kMaxWriteBits + 1, bits, 100));
    // A block that would end past register 0xFFFF is refused (address wrap).
    TEST_ASSERT_EQUAL_INT8(-1, limits.readHolding(1, 0xFFFF, 2, words, 100));
    TEST_ASSERT_EQUAL_INT8(-1, limits.readCoils(1, 0xFFF0, 32, bits, 100));
    TEST_ASSERT_EQUAL_INT8(-1, limits.writeHolding(0, 0xFFFF, 2, words, 0));
    TEST_ASSERT_EQUAL_UINT8(0, limits.lineCount());  // nothing was consumed

    // The exact limits are accepted, in every operation.
    TEST_ASSERT_EQUAL_INT8(0, limits.readHolding(1, 0, kMaxReadWords, words, 100));
    TEST_ASSERT_EQUAL_INT8(1, limits.readCoils(1, 0, kMaxReadBits, bits, 100));
    TEST_ASSERT_EQUAL_INT8(2, limits.writeHolding(1, 0, kMaxWriteWords, words, 0));
    TEST_ASSERT_EQUAL_INT8(3, limits.writeCoils(1, 0, kMaxWriteBits, bits, 0));
    // 0xFF85 + 123 == 0x10000: the last register of the block is 0xFFFF.
    PollTable edge(client, &now);
    TEST_ASSERT_EQUAL_INT8(0, edge.writeHolding(1, 0xFF85, kMaxWriteWords, words, 0));
    TEST_ASSERT_EQUAL_INT8(-1, edge.writeHolding(1, 0xFF86, kMaxWriteWords, words, 0));
}

static void test_poll_broadcast_max_frame() {
    FakePort port(false, true);  // serial line: broadcast applies
    Client client(port, &now, 1000);
    static uint16_t words[kMaxWriteWords];
    for (uint16_t i = 0; i < kMaxWriteWords; ++i) words[i] = i;
    PollTable table(client, &now);
    const int8_t line = table.writeHolding(0, 0, kMaxWriteWords, words, 0);
    TEST_ASSERT_EQUAL_INT8(0, line);
    TEST_ASSERT_TRUE(table.request(line));
    table.task();  // built and sent under ASan: the widest legal FC10 PDU
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x10, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT16(static_cast<uint16_t>(6 + kMaxWriteWords * 2), port.tx[0].size);
    TEST_ASSERT_TRUE(table.ok(line));

    // The widest coil broadcast too: 1968 bits are 246 data bytes.
    g_now += 150;  // past the broadcast turnaround
    static bool bits[kMaxWriteBits];
    for (uint16_t i = 0; i < kMaxWriteBits; ++i) bits[i] = (i % 2) == 0;
    PollTable coilTable(client, &now);
    const int8_t coilLine = coilTable.writeCoils(0, 0, kMaxWriteBits, bits, 0);
    TEST_ASSERT_EQUAL_INT8(0, coilLine);
    TEST_ASSERT_TRUE(coilTable.request(coilLine));
    coilTable.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x0F, port.tx[1].pdu[0]);
    const uint16_t coilBytes = static_cast<uint16_t>((kMaxWriteBits + 7) / 8);
    TEST_ASSERT_EQUAL_UINT16(static_cast<uint16_t>(6 + coilBytes), port.tx[1].size);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(coilBytes), port.tx[1].pdu[5]);
}

static void test_poll_on_demand_line() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    const int8_t line = table.readHolding(1, 0, 1, values, 0);  // on demand
    for (uint8_t i = 0; i < 5; ++i) {
        g_now += 1000;
        table.task();
    }
    TEST_ASSERT_EQUAL_UINT32(0, port.tx.size());  // never runs by itself
    TEST_ASSERT_TRUE(table.request(line));
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    pollAnswerHolding(port, 1, 0, {0x0042});
    table.task();
    TEST_ASSERT_EQUAL_HEX16(0x42, values[0]);
}

// A request() on a periodic line is one extra turn, sent as soon as the bus is free.
// Before, it returned true and nothing left until the period ran out: the demand of the
// application got neither a request nor a confirmation (Messaging Implementation Guide
// V1.0b, 4.4.1, figure 11).
static void test_poll_request_runs_a_periodic_line_now() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    const int8_t line = table.readHolding(1, 0, 1, values, 1000);
    table.task();                                  // first turn
    pollAnswerHolding(port, 1, 0, {0x0001});
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    g_now += 10;                                   // the period is far away
    TEST_ASSERT_TRUE(table.request(line));
    table.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());   // sent now, not in 990 ms
    pollAnswerHolding(port, 1, 0, {0x0002});
    table.task();
    TEST_ASSERT_EQUAL_HEX16(0x0002, values[0]);
    g_now += 10;
    table.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());   // then the period goes on
    g_now += 1000;
    table.task();
    TEST_ASSERT_EQUAL_UINT32(3, port.tx.size());
}

// A line slowed down after failures still answers a request of the application at once:
// the slow period throttles automatic retries, not the user's demands.
static void test_poll_request_runs_a_slowed_line_now() {
    FakePort port;
    Client client(port, &now, 50);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    const int8_t line = table.readHolding(1, 0, 1, values, 100);
    for (uint8_t i = 0; i < MODBUS_EASY_SLOW_AFTER; ++i) {
        table.task();
        g_now += 200;
        table.task();
        g_now += 100;
    }
    const uint32_t attempts = static_cast<uint32_t>(port.tx.size());
    table.task();
    TEST_ASSERT_EQUAL_UINT32(attempts, port.tx.size());   // slowed
    TEST_ASSERT_TRUE(table.request(line));
    table.task();
    TEST_ASSERT_EQUAL_UINT32(attempts + 1, port.tx.size());
}

// pending() is true from request() until the confirmation arrives, answer or time-out.
static void test_poll_pending_until_the_confirmation() {
    FakePort port;
    Client client(port, &now, 100);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    const int8_t line = table.writeHolding(1, 0, 1, values, 0);   // on demand
    TEST_ASSERT_FALSE(table.pending(line));
    TEST_ASSERT_TRUE(table.request(line));
    TEST_ASSERT_TRUE(table.pending(line));        // asked, not sent yet
    table.task();
    TEST_ASSERT_TRUE(table.pending(line));        // on the wire
    const uint8_t echo[] = {0x06, 0x00, 0x00, 0x00, 0x00};   // FC06 echo: one register
    port.push(response(1, 0, echo, sizeof(echo)));
    table.task();
    TEST_ASSERT_FALSE(table.pending(line));
    TEST_ASSERT_TRUE(table.ok(line));
    TEST_ASSERT_TRUE(table.request(line));        // again, and this time nobody answers
    table.task();
    TEST_ASSERT_TRUE(table.pending(line));
    g_now += 200;
    table.task();
    TEST_ASSERT_FALSE(table.pending(line));
    TEST_ASSERT_FALSE(table.ok(line));
    TEST_ASSERT_TRUE(table.lastResult(line) == Result::Timeout);
    TEST_ASSERT_FALSE(table.pending(5));          // no such line
    TEST_ASSERT_FALSE(table.request(5));
}

// request() does not count: calls before the line goes out merge into one turn;
// a call while the line is on the bus adds exactly one more turn.
static void test_poll_requests_merge_until_sent() {
    FakePort port;
    Client client(port, &now, 100);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    const int8_t line = table.writeHolding(1, 0, 1, values, 0);   // on demand
    const uint8_t echo[] = {0x06, 0x00, 0x00, 0x00, 0x00};
    table.request(line);
    table.request(line);
    table.request(line);
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    table.request(line);                          // while on the bus
    port.push(response(1, 0, echo, sizeof(echo)));
    table.task();
    table.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());  // one more turn
    port.push(response(1, 0, echo, sizeof(echo)));
    table.task();
    table.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());  // and no more
    TEST_ASSERT_FALSE(table.pending(line));
}

static void test_poll_clock_wrap() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    uint16_t values[1] = {0};
    g_now = 0xFFFFFF00UL;               // 256 ms before millis() wraps
    const int8_t line = table.readHolding(1, 0, 1, values, 100);
    table.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    pollAnswerHolding(port, 1, 0, {0x0001});
    table.task();
    TEST_ASSERT_TRUE(table.ok(line));
    g_now = 0x00000010UL;               // wrapped past the maximum
    table.task();
    TEST_ASSERT_EQUAL_UINT32(2, port.tx.size());
    TEST_ASSERT_TRUE(table.fails(line) == 0);
}

static uint32_t g_now2 = 1000;
static unsigned long now2() { return g_now2; }

static void test_poll_each_table_has_its_own_clock() {
    FakePort portA;
    FakePort portB;
    Client clientA(portA, &now, 1000);
    Client clientB(portB, &now2, 1000);
    PollTable tableA(clientA, &now);
    PollTable tableB(clientB, &now2);
    uint16_t a[1] = {0};
    uint16_t b[1] = {0};
    TEST_ASSERT_TRUE(tableA.readHolding(1, 0, 1, a, 1000) >= 0);
    TEST_ASSERT_TRUE(tableB.readHolding(1, 0, 1, b, 1000) >= 0);
    // The first pass runs at once for both tables.
    tableA.task();
    TEST_ASSERT_EQUAL_UINT32(1, portA.tx.size());
    tableB.task();
    TEST_ASSERT_EQUAL_UINT32(1, portB.tx.size());
    pollAnswerHolding(portA, 1, 0, {0x0001});
    tableA.task();
    pollAnswerHolding(portB, 1, 0, {0x0002});
    tableB.task();
    // Only the first clock moves past the 1000 ms period.
    g_now += 2000;
    tableA.task();
    TEST_ASSERT_EQUAL_UINT32(2, portA.tx.size());
    tableB.task();
    TEST_ASSERT_EQUAL_UINT32(1, portB.tx.size());
    g_now2 += 2000;
    tableB.task();
    TEST_ASSERT_EQUAL_UINT32(2, portB.tx.size());
}

static void test_poll_coils_and_discretes() {
    FakePort port;
    Client client(port, &now, 1000);
    PollTable table(client, &now);
    bool coils[10] = {false};
    bool discretes[10] = {false};
    const int8_t coilLine = table.readCoils(1, 0, 10, coils, 100);
    TEST_ASSERT_EQUAL_INT8(0, coilLine);
    table.task();
    const uint8_t coilAnswer[] = {0x01, 0x02, 0x49, 0x02};
    port.push(response(1, 0, coilAnswer, sizeof(coilAnswer)));
    table.task();
    TEST_ASSERT_TRUE(coils[0]);
    TEST_ASSERT_TRUE(coils[9]);
    const int8_t discreteLine = table.readDiscretes(1, 0, 10, discretes, 100);
    TEST_ASSERT_EQUAL_INT8(1, discreteLine);
    table.task();
    const uint8_t discreteAnswer[] = {0x02, 0x02, 0x01, 0x00};
    port.push(response(1, 0, discreteAnswer, sizeof(discreteAnswer)));
    table.task();
    TEST_ASSERT_TRUE(discretes[0]);
    TEST_ASSERT_FALSE(discretes[1]);
    // Writing coils from a bool array uses FC0F.
    bool commands[3] = {true, false, true};
    const int8_t writeLine = table.writeCoils(1, 0, 3, commands, 0);
    TEST_ASSERT_TRUE(writeLine >= 0);
    TEST_ASSERT_TRUE(table.request(writeLine));
    table.task();
    const Frame& last = port.tx.back();
    TEST_ASSERT_EQUAL_UINT8(0x0F, last.pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x01, last.pdu[5]);   // one data byte
    TEST_ASSERT_EQUAL_UINT8(0x05, last.pdu[6]);   // coils 0 and 2 on
}

// bank(blocks) takes the capacity from the array, so the two numbers cannot
// disagree.  Found on the bench: blocks[4] with bank(blocks, 5) crashed an
// ESP32-S3 at begin().
static void test_bank_capacity_comes_from_the_array() {
    uint16_t a = 1, b = 2, c = 3, d = 4;
    RegisterBank::Block blocks[3];
    RegisterBank bank(blocks);
    TEST_ASSERT_TRUE(bank.addHolding(0, &a, 1));
    TEST_ASSERT_TRUE(bank.addHolding(10, &b, 1));
    TEST_ASSERT_TRUE(bank.addHolding(20, &c, 1));
    TEST_ASSERT_FALSE(bank.addHolding(30, &d, 1));   // the array is full: refused, not overrun
    RegisterBank empty;
    TEST_ASSERT_FALSE(empty.addHolding(0, &a, 1));
}

#if defined(ARDUINO)
void setup() {}
void loop() {}
#else
int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_bank_capacity_comes_from_the_array);
    RUN_TEST(test_server_read_holding);
    RUN_TEST(test_server_set_unit_validation);
    RUN_TEST(test_server_write_single);
    RUN_TEST(test_server_missing_register_is_exception);
    RUN_TEST(test_server_read_coils);
    RUN_TEST(test_server_write_multiple_registers);
    RUN_TEST(test_client_read_coils_tcp);
    RUN_TEST(test_client_write_single);
    RUN_TEST(test_client_read_holding_tcp);
    RUN_TEST(test_client_read_holding_rtu);
    RUN_TEST(test_client_timeout);
    RUN_TEST(test_client_reports_disconnect);
    RUN_TEST(test_gateway_forwards_rtu_to_tcp);
    RUN_TEST(test_gateway_admits_pending_concurrency);
    RUN_TEST(test_gateway_unknown_unit_exception);
    RUN_TEST(test_gateway_tcp_unknown_unit_is_0a);
    RUN_TEST(test_fc2b_object_ff_does_not_hang);
    RUN_TEST(test_client_read_device_id_all_stops_without_progress);
    RUN_TEST(test_client_read_device_id_all_requires_advance);
    RUN_TEST(test_client_read_device_id_all_two_pages);
    RUN_TEST(test_client_broadcast_turnaround_and_pending);
    RUN_TEST(test_client_broadcast_turnaround_counts_from_end_of_send);
    RUN_TEST(test_client_turnaround_survives_millis_wrap);
    RUN_TEST(test_client_read_device_id_all_object_ids);
    RUN_TEST(test_client_transaction_id_skips_pending_after_wrap);
    RUN_TEST(test_client_timeout_starts_after_send);
    RUN_TEST(test_client_turnaround_at_clock_zero);
    RUN_TEST(test_client_file_and_fc17_limits);
    RUN_TEST(test_fc10_atomic_on_missing_register);
    RUN_TEST(test_fc17_atomic_on_invalid_read_range);
    RUN_TEST(test_client_exception_and_echo_validation);
    RUN_TEST(test_client_broadcast_serial);
    RUN_TEST(test_conf_section9_tcp_unit_255);
    RUN_TEST(test_pdu_fuzz_deterministic);
    RUN_TEST(test_server_conformance_boundaries);
    RUN_TEST(test_server_fc05_invalid_value);
    RUN_TEST(test_counters_busy_overrun);
    RUN_TEST(test_server_overrun_counter_not_restored);
    RUN_TEST(test_hook_exception_codes_and_invalid_fc);
    RUN_TEST(test_comm_event_counter_counts_success_only);
    RUN_TEST(test_authorization_broadcast_is_silent);
    RUN_TEST(test_server_broadcast_only_executes_writes);
    RUN_TEST(test_serial_server_rejects_unit_zero);
    RUN_TEST(test_server_serial_unit_filter);
    RUN_TEST(test_server_authorization_hook);
    RUN_TEST(test_server_mask_write);
    RUN_TEST(test_server_read_write_registers);
    RUN_TEST(test_server_file_records);
    RUN_TEST(test_fc15_validates_all_subrequests_before_writing);
    RUN_TEST(test_fc14_wrong_reference_type_is_exception_02);
    RUN_TEST(test_client_device_id_pagination);
    RUN_TEST(test_client_multi_file_records);
    RUN_TEST(test_client_diagnostic_and_device_helpers);
    RUN_TEST(test_server_comm_event_counter_and_log);
    RUN_TEST(test_server_device_id_start_object);
    RUN_TEST(test_server_fifo_and_device_id);
    RUN_TEST(test_server_fc08_listen_only_and_restart);
    RUN_TEST(test_fc08_clear_resets_event_counter_and_fc12_matches_0b);
    RUN_TEST(test_client_checks_fc08_echo_and_fc24_byte_count);
    RUN_TEST(test_client_checks_fc12_and_fc17_lengths);
    RUN_TEST(test_fc08_validates_subfunctions);
    RUN_TEST(test_fc08_restart_clears_event_log_with_ff00);
    RUN_TEST(test_fc08_ascii_delimiter_validation);
    RUN_TEST(test_server_diagnostics_and_server_id);
    RUN_TEST(test_serial_line_only_functions_over_tcp);
    RUN_TEST(test_client_read_discrete_and_input_registers);
    RUN_TEST(test_client_write_operations);
    RUN_TEST(test_client_mask_write);
    RUN_TEST(test_client_read_write_holding);
    RUN_TEST(test_client_file_records);
    RUN_TEST(test_client_file_record_echo_and_byte_count);
    RUN_TEST(test_gateway_queues_tcp_to_rtu);
    RUN_TEST(test_gateway_forwards_upstream_exception);
    RUN_TEST(test_gateway_broadcast_uses_client_guards);
    RUN_TEST(test_integration_rtu_to_rtu);
    RUN_TEST(test_integration_tcp_to_tcp);
    RUN_TEST(test_gateway_forwards_tcp_to_rtu);
    RUN_TEST(test_gateway_queue_does_not_stall);
    RUN_TEST(test_client_serial_rejects_reserved_units);
    RUN_TEST(test_client_tcp_unit_ff_is_not_significant);
    RUN_TEST(test_client_exception_response_is_two_bytes);
    RUN_TEST(test_aggregator_multi_slave_into_server_bank);
    RUN_TEST(test_aggregator_rejects_address_wrap);
    RUN_TEST(test_aggregator_updates_read_only_map);
    RUN_TEST(test_aggregator_input_registers_into_input_registers);
    RUN_TEST(test_write_protection_and_global_lock);
    RUN_TEST(test_write_validator_maps_exceptions);
#if MODBUS_ENABLE_ON_WRITE
    RUN_TEST(test_on_write_fc06_after_response);
    RUN_TEST(test_on_write_fc10_one_call_with_count);
    RUN_TEST(test_on_write_coils);
    RUN_TEST(test_on_write_fc16_and_fc17_ranges);
    RUN_TEST(test_on_write_same_value_and_rejections);
    RUN_TEST(test_on_write_broadcast_notifies_once);
    RUN_TEST(test_on_write_not_for_application_or_listen_only);
    RUN_TEST(test_on_write_not_for_aggregator);
#endif
    RUN_TEST(test_authorization_receives_peer_info);
    RUN_TEST(test_authorization_checks_fc17_write_range_with_legacy_hook);
    RUN_TEST(test_authorization_request_checks_full_write_range);
    RUN_TEST(test_rejected_begin_keeps_server_blocked);
    RUN_TEST(test_server_does_not_serve_before_begin);
    RUN_TEST(test_fc07_without_hooks_is_illegal_function);
    RUN_TEST(test_fc11_field_order_and_capacity);
    RUN_TEST(test_fc2b_conformity_stable_and_long_object);
    RUN_TEST(test_fc2b_unknown_object_restarts_stream);
    RUN_TEST(test_fc2b_answers_at_actual_conformity_level);
    RUN_TEST(test_file_record_address_validation);
    RUN_TEST(test_client_send_failure_does_not_callback);
    RUN_TEST(test_client_next_request_timeout);
    RUN_TEST(test_client_invalid_argument_sets_last_error);
    RUN_TEST(test_register_bank_rejects_multiregister_wrap);
    RUN_TEST(test_to_string_covers_every_code);
    RUN_TEST(test_register_bank_area_shortcuts);
    RUN_TEST(test_register_bank_pointer);
    RUN_TEST(test_coil_bool_semantics);
    RUN_TEST(test_coil_with_master_writes);
    RUN_TEST(test_named_reference_and_pointer_binding);
    RUN_TEST(test_poll_schedule_respects_intervals);
    RUN_TEST(test_poll_single_transaction_in_flight);
    RUN_TEST(test_poll_fair_rotation_serves_slow_line);
    RUN_TEST(test_poll_success_updates_values_and_status);
    RUN_TEST(test_poll_timeout_keeps_previous_values);
    RUN_TEST(test_poll_slave_exception_is_reported);
    RUN_TEST(test_poll_slow_down_and_recover);
    RUN_TEST(test_poll_other_line_keeps_cadence_while_one_fails);
    RUN_TEST(test_poll_busy_is_not_a_failure);
    RUN_TEST(test_poll_broadcast_write_once);
    RUN_TEST(test_poll_broadcast_definitive_failure_ends_request);
    RUN_TEST(test_poll_broadcast_busy_keeps_request);
    RUN_TEST(test_poll_rejects_bad_lines);
    RUN_TEST(test_poll_rejects_out_of_range_counts);
    RUN_TEST(test_poll_broadcast_max_frame);
    RUN_TEST(test_poll_on_demand_line);
    RUN_TEST(test_poll_request_runs_a_periodic_line_now);
    RUN_TEST(test_poll_request_runs_a_slowed_line_now);
    RUN_TEST(test_poll_pending_until_the_confirmation);
    RUN_TEST(test_poll_requests_merge_until_sent);
    RUN_TEST(test_poll_clock_wrap);
    RUN_TEST(test_poll_each_table_has_its_own_clock);
    RUN_TEST(test_poll_coils_and_discretes);
    return UNITY_END();
}
#endif
