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
    explicit FakePort(bool transactional = false) : transactional_(transactional) {}
    bool begin() override { return true; }
    void task() override {}
    bool receive(Frame& frame) override {
        if (rx.empty()) return false;
        frame = rx.front();
        rx.erase(rx.begin());
        return true;
    }
    bool send(const Frame& frame) override {
        tx.push_back(frame);
        return true;
    }
    bool usesTransactionIds() const override { return transactional_; }
    void push(const Frame& frame) { rx.push_back(frame); }
    std::vector<Frame> rx;
    std::vector<Frame> tx;
  private:
    bool transactional_;
};


class LoopbackPort : public Port {
  public:
    explicit LoopbackPort(bool transactional = false) : transactional_(transactional) {}
    bool begin() override { return true; }
    void task() override {}
    bool receive(Frame& frame) override {
        if (queue.empty()) return false;
        frame = queue.front();
        queue.pop_front();
        return true;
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
};

static Frame request(uint8_t unit, const uint8_t* pdu, uint16_t size) {
    Frame f;
    f.unit = unit;
    f.size = size;
    memcpy(f.pdu, pdu, size);
    return f;
}

static Frame response(uint8_t unit, uint16_t tid, const uint8_t* pdu, uint16_t size) {
    Frame f;
    f.unit = unit;
    f.transactionId = tid;
    f.size = size;
    memcpy(f.pdu, pdu, size);
    f.response = true;
    return f;
}

static bool g_called = false;
static Result g_result = Result::Ok;
static uint16_t g_read = 0;
static void onResponse(void*, Result result, const Frame&) {
    g_called = true;
    g_result = result;
}

void setUp() {
    g_now = 1000;
    g_called = false;
    g_result = Result::Ok;
    g_read = 0;
}
void tearDown() {}

static void test_server_read_holding() {
    FakePort port;
    RegisterBank bank;
    bank.add(holding(0), 0x1234);
    Server server(port, bank, 1);
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, port.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x03, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);
    TEST_ASSERT_EQUAL_HEX16(0x1234, readU16(port.tx[0].pdu + 2));
    TEST_ASSERT_EQUAL_UINT16(4, port.tx[0].size);
}

static void test_server_write_single() {
    FakePort port;
    RegisterBank bank;
    bank.add(holding(5), 0);
    Server server(port, bank, 1);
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
    RegisterBank bank;
    for (uint16_t i = 0; i < 10; ++i) bank.add(coil(i), (i % 3 == 0) ? 1 : 0);
    Server server(port, bank, 1);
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
    RegisterBank bank;
    bank.add(holding(0), 0, 2);
    Server server(port, bank, 1);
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
    RegisterBank bank;
    Server server(port, bank, 1);
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    port.push(request(1, pdu, sizeof(pdu)));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(0x83, port.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, port.tx[0].pdu[1]);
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
}


static void test_integration_rtu_to_rtu() {
    LoopbackPort master(false);
    LoopbackPort slave(false);
    master.peer = &slave;
    slave.peer = &master;

    RegisterBank bank;
    bank.add(holding(0), 0x1234);
    Server server(slave, bank, 1);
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

    RegisterBank bank;
    bank.add(holding(7), 0xBEEF);
    Server server(slave, bank, 1);
    Client client(master, &now, 1000);

    uint16_t value = 0;
    g_called = false;
    TEST_ASSERT_TRUE(client.readHolding(1, 7, 1, &value, &onResponse, nullptr));
    server.task();
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_EQUAL_HEX16(0xBEEF, value);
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
    FakePort down(false);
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

static void test_gateway_unknown_unit_exception() {
    FakePort down(false);
    FakePort up(true);
    Gateway gateway(down, up, &now, 1000);
    const uint8_t pdu[] = {0x03, 0x00, 0x00, 0x00, 0x01};
    down.push(request(9, pdu, sizeof(pdu)));
    gateway.task();
    TEST_ASSERT_EQUAL_UINT32(0, up.tx.size());
    TEST_ASSERT_EQUAL_UINT32(1, down.tx.size());
    TEST_ASSERT_EQUAL_UINT8(0x83, down.tx[0].pdu[0]);
    TEST_ASSERT_EQUAL_UINT8(0x02, down.tx[0].pdu[1]);
}

static void test_aggregator_multi_slave_into_server_bank() {
    FakePort localPort;
    RegisterBank bank;
    Server local(localPort, bank, 0);
    FakePort up1(true), up2(true);
    Client c1(up1, &now, 1000);
    Client c2(up2, &now, 1000);
    Aggregator agg(local, &now);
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

#if defined(ARDUINO)
void setup() {}
void loop() {}
#else
int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_server_read_holding);
    RUN_TEST(test_server_write_single);
    RUN_TEST(test_server_missing_register_is_exception);
    RUN_TEST(test_server_read_coils);
    RUN_TEST(test_server_write_multiple_registers);
    RUN_TEST(test_client_read_coils_tcp);
    RUN_TEST(test_client_write_single);
    RUN_TEST(test_client_read_holding_tcp);
    RUN_TEST(test_client_read_holding_rtu);
    RUN_TEST(test_client_timeout);
    RUN_TEST(test_gateway_forwards_rtu_to_tcp);
    RUN_TEST(test_gateway_unknown_unit_exception);
    RUN_TEST(test_integration_rtu_to_rtu);
    RUN_TEST(test_integration_tcp_to_tcp);
    RUN_TEST(test_gateway_forwards_tcp_to_rtu);
    RUN_TEST(test_aggregator_multi_slave_into_server_bank);
    return UNITY_END();
}
#endif
