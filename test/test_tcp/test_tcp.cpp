#include <unity.h>
#include <cstdio>
#include <stdint.h>
#include <memory>
#include <deque>
#include <vector>
#include <modbus/Modbus.h>
#include <modbus/TcpPort.h>

using namespace modbus;

extern unsigned long g_modbusMicros;

struct Link;
static std::deque<std::shared_ptr<Link>>& pendingLinks();

struct Link {
    std::vector<uint8_t> c2s;
    std::vector<uint8_t> s2c;
    size_t cpos = 0;
    size_t spos = 0;
    IPAddress ip;
    bool connected = true;
    long writeBudget = -1;
    std::vector<uint8_t>& in(bool server) { return server ? c2s : s2c; }
    std::vector<uint8_t>& out(bool server) { return server ? s2c : c2s; }
    size_t& pos(bool server) { return server ? cpos : spos; }
};

class FakeClient {
  public:
    FakeClient() = default;
    explicit FakeClient(std::shared_ptr<Link> link, bool server = false)
        : link_(link), server_(server) {}
    bool connected() const { return link_ && link_->connected; }
    int available() const {
        if (!link_) return 0;
        return static_cast<int>(link_->in(server_).size() - link_->pos(server_));
    }
    int read() {
        if (!link_ || link_->pos(server_) >= link_->in(server_).size()) return -1;
        return link_->in(server_)[link_->pos(server_)++];
    }
    int read(uint8_t* data, size_t size) {
        if (!link_) return 0;
        size_t n = 0;
        while (n < size && link_->pos(server_) < link_->in(server_).size()) {
            data[n++] = link_->in(server_)[link_->pos(server_)++];
        }
        return static_cast<int>(n);
    }
    size_t write(uint8_t value) {
        if (!link_) return 0;
        if (link_->writeBudget == 0) return 0;
        if (link_->writeBudget > 0) --link_->writeBudget;
        link_->out(server_).push_back(value);
        return 1;
    }
    size_t write(const uint8_t* data, size_t size) {
        if (!link_) return 0;
        size_t accepted = size;
        if (link_->writeBudget >= 0 && static_cast<size_t>(link_->writeBudget) < accepted) {
            accepted = static_cast<size_t>(link_->writeBudget);
        }
        if (link_->writeBudget >= 0) link_->writeBudget -= static_cast<long>(accepted);
        link_->out(server_).insert(link_->out(server_).end(), data, data + accepted);
        return accepted;
    }
    void stop() { if (link_) link_->connected = false; }
    void flush() {}
    IPAddress remoteIP() const { return link_ ? link_->ip : IPAddress(); }
    int connect(IPAddress ip, uint16_t) {
        link_ = std::make_shared<Link>();
        link_->ip = ip;
        server_ = false;
        pendingLinks().push_back(link_);
        return 1;
    }
    operator bool() const { return connected(); }
    std::shared_ptr<Link> link_;
    bool server_ = false;
};

class FakeServer {
  public:
    explicit FakeServer(uint16_t) {}
    void begin() {}
    FakeClient accept() {
        if (pendingLinks().empty()) return FakeClient();
        std::shared_ptr<Link> link = pendingLinks().front();
        pendingLinks().pop_front();
        return FakeClient(link, true);
    }
};

static std::deque<std::shared_ptr<Link>>& pendingLinks() {
    static std::deque<std::shared_ptr<Link>> queue;
    return queue;
}

using TestTcpServer = TcpServerPort<FakeServer, FakeClient>;
using TestTcpClient = TcpClientPort<FakeClient>;

static uint32_t g_now = 1000;
static unsigned long clockNow() { return g_now; }
static bool g_called = false;
static Result g_result = Result::Ok;
static bool g_accepted = false;
static void onAccept(void*, uint8_t, FakeClient&) { g_accepted = true; }
static uint8_t g_acceptCount = 0;
static void onAcceptCount(void*, uint8_t, FakeClient&) { ++g_acceptCount; }
static void onResponse(void*, Result result, const Frame&) {
    g_called = true;
    g_result = result;
}

void setUp() {
    g_now = 1000;
    g_called = false;
    g_result = Result::Ok;
    g_accepted = false;
    g_acceptCount = 0;
    pendingLinks().clear();
}
void tearDown() {}

static void test_tcp_to_tcp_read_holding() {
    TestTcpServer serverPort(502);
    TestTcpClient clientPort;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0xCAFE);
    Server server(serverPort, bank, 1);
    Client client(clientPort, &clockNow, 1000);

    TEST_ASSERT_TRUE(server.begin());
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 1), 502));

    uint16_t value = 0;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    server.task();   // accept + parse MBAP request
    client.task();   // parse MBAP response
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_HEX16(0xCAFE, value);
}

static void test_tcp_partial_header_waits() {
    TestTcpServer serverPort(502);
    TestTcpClient clientPort;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 2), 502));

    std::shared_ptr<Link> link = pendingLinks().front();
    // No request yet; the server must not answer.
    server.task();
    TEST_ASSERT_TRUE(link->s2c.empty());

    // Feed a complete FC03 request manually, split across two task calls.
    const uint8_t request[] = {0x00, 0x01, 0x00, 0x00, 0x00, 0x06, 0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    link->c2s.insert(link->c2s.end(), request, request + 5);
    server.task();
    TEST_ASSERT_TRUE(link->s2c.empty());
    link->c2s.insert(link->c2s.end(), request + 5, request + sizeof(request));
    server.task();
    TEST_ASSERT_FALSE(link->s2c.empty());
}


static void test_tcp_idle_timeout_closes_connection() {
    TestTcpServer serverPort(502, 1000, 100);
    TestTcpClient clientPort;
    StaticBank<128, 32> bank;
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 4), 502));
    std::shared_ptr<Link> link = pendingLinks().front();
    server.task();  // accept
    TEST_ASSERT_TRUE(link->connected);
    g_modbusMicros += 200U * 1000UL;
    server.task();  // idle timeout
    TEST_ASSERT_FALSE(link->connected);
    TEST_ASSERT_EQUAL_UINT32(1, serverPort.stats().timeouts);
}

static void test_tcp_accept_is_bounded_per_task() {
    TestTcpServer serverPort(502);
    serverPort.onAccept(&onAcceptCount);
    StaticBank<128, 32> bank;
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    // A burst of connections waiting before one task() call.
    for (uint8_t i = 0; i < 20; ++i) {
        TestTcpClient client;
        client.begin();
        TEST_ASSERT_TRUE(client.connect(IPAddress(127, 0, 0, static_cast<uint8_t>(10 + i)), 502));
    }
    TEST_ASSERT_EQUAL_UINT32(20, pendingLinks().size());
    server.task();  // one pass accepts at most kMaxTcpClients
    TEST_ASSERT_EQUAL_UINT8(kMaxTcpClients, g_acceptCount);
    TEST_ASSERT_EQUAL_UINT32(static_cast<uint32_t>(20 - kMaxTcpClients), pendingLinks().size());
}

static void test_tcp_full_refuses_active_clients() {
    TestTcpServer serverPort(502);
    serverPort.onAccept(&onAcceptCount);
    StaticBank<128, 32> bank;
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
        TestTcpClient client;
        client.begin();
        TEST_ASSERT_TRUE(client.connect(IPAddress(127, 0, 0, static_cast<uint8_t>(20 + i)), 502));
    }
    server.task();
    TEST_ASSERT_EQUAL_UINT8(kMaxTcpClients, g_acceptCount);
    TEST_ASSERT_EQUAL_UINT32(0, pendingLinks().size());
    // A fifth connection while the four slots are active is refused instead of
    // pushing out a client that is talking to us.
    TestTcpClient extra;
    extra.begin();
    TEST_ASSERT_TRUE(extra.connect(IPAddress(127, 0, 0, 40), 502));
    std::shared_ptr<Link> extraLink = pendingLinks().front();
    server.task();
    TEST_ASSERT_EQUAL_UINT8(kMaxTcpClients, g_acceptCount);
    TEST_ASSERT_FALSE(extraLink->connected);
    TEST_ASSERT_EQUAL_UINT32(1, serverPort.stats().overrunErrors);
}

static void test_tcp_full_evicts_idle_client() {
    TestTcpServer serverPort(502);
    serverPort.onAccept(&onAcceptCount);
    StaticBank<128, 32> bank;
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
        TestTcpClient client;
        client.begin();
        TEST_ASSERT_TRUE(client.connect(IPAddress(127, 0, 0, static_cast<uint8_t>(20 + i)), 502));
    }
    server.task();
    TEST_ASSERT_EQUAL_UINT8(kMaxTcpClients, g_acceptCount);
    // After the eviction window a new connection may reclaim the oldest slot.
    g_modbusMicros += 40000UL * 1000UL;
    TestTcpClient extra;
    extra.begin();
    TEST_ASSERT_TRUE(extra.connect(IPAddress(127, 0, 0, 41), 502));
    server.task();
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(kMaxTcpClients + 1), g_acceptCount);
    TEST_ASSERT_EQUAL_UINT32(0, pendingLinks().size());
    TEST_ASSERT_EQUAL_UINT32(0, serverPort.stats().overrunErrors);
}

static void test_tcp_peer_info_and_role() {
    char address[16];
    formatPeerAddress(IPAddress(192, 168, 1, 50), address);
    TEST_ASSERT_EQUAL_STRING("192.168.1.50", address);
    TestTcpServer serverPort(502);
    serverPort.onAccept(&onAccept);
    serverPort.begin();
    TestTcpClient clientPort;
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 3), 502));
    serverPort.task();
    TEST_ASSERT_TRUE(g_accepted);
    PeerInfo info;
    TEST_ASSERT_TRUE(serverPort.peerInfo(0x100, info));  // slot 0, generation 1
    TEST_ASSERT_EQUAL_STRING("127.0.0.3", info.address);
    TEST_ASSERT_EQUAL_UINT8(0, info.connection);
    TEST_ASSERT_FALSE(info.secure);
    serverPort.setPeerRole(0, 5);
    TEST_ASSERT_TRUE(serverPort.peerInfo(0x100, info));
    TEST_ASSERT_EQUAL_UINT8(5, info.role);
    TEST_ASSERT_NOT_NULL(serverPort.clientAt(0));
}

static void test_tcp_partial_write_closes_server_connection() {
    TestTcpServer serverPort(502);
    serverPort.begin();
    TestTcpClient clientPort;
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 5), 502));
    std::shared_ptr<Link> link = pendingLinks().front();
    serverPort.task();  // accept
    Frame response;
    response.peer = 0x100;
    response.size = 4;
    response.pdu[0] = 0x03;
    response.pdu[1] = 0x02;
    response.pdu[2] = 0x12;
    response.pdu[3] = 0x34;
    link->writeBudget = 3;
    TEST_ASSERT_FALSE(serverPort.send(response));
    TEST_ASSERT_FALSE(link->connected);
    TEST_ASSERT_TRUE(serverPort.stats().protocolErrors > 0);
    TEST_ASSERT_FALSE(serverPort.send(response));  // connection is gone
}

static void test_tcp_send_with_zero_peer_is_rejected() {
    TestTcpServer serverPort(502);
    serverPort.begin();
    TestTcpClient clientPort;
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 6), 502));
    serverPort.task();
    Frame response;
    response.peer = 0;
    response.size = 2;
    response.pdu[0] = 0x03;
    response.pdu[1] = 0x02;
    TEST_ASSERT_FALSE(serverPort.send(response));
}

static void test_tcp_client_partial_write_disconnects() {
    TestTcpClient clientPort;
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 7), 502));
    std::shared_ptr<Link> link = pendingLinks().front();
    Frame request;
    request.transactionId = 1;
    request.unit = 1;
    request.size = 5;
    request.pdu[0] = 0x03;
    link->writeBudget = 3;
    TEST_ASSERT_FALSE(clientPort.send(request));
    TEST_ASSERT_FALSE(link->connected);
    TEST_ASSERT_TRUE(clientPort.stats().protocolErrors > 0);
}

static void feedReadRequest(std::shared_ptr<Link> link, uint16_t tid) {
    const uint8_t request[] = {
        static_cast<uint8_t>(tid >> 8), static_cast<uint8_t>(tid),
        0x00, 0x00, 0x00, 0x06, 0x01, 0x03, 0x00, 0x00, 0x00, 0x01
    };
    link->c2s.insert(link->c2s.end(), request, request + sizeof(request));
}

static void test_tcp_round_robin_does_not_starve_clients() {
    TestTcpServer serverPort(502);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1234);
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    TestTcpClient first;
    TestTcpClient second;
    first.begin();
    second.begin();
    TEST_ASSERT_TRUE(first.connect(IPAddress(127, 0, 0, 8), 502));
    TEST_ASSERT_TRUE(second.connect(IPAddress(127, 0, 0, 9), 502));
    std::shared_ptr<Link> firstLink = pendingLinks().front();
    std::shared_ptr<Link> secondLink = pendingLinks().back();
    server.task();  // accept both
    for (uint16_t i = 0; i < 2; ++i) {
        feedReadRequest(firstLink, static_cast<uint16_t>(0x100 + i));
        feedReadRequest(secondLink, static_cast<uint16_t>(0x200 + i));
        server.task();
    }
    TEST_ASSERT_FALSE(secondLink->s2c.empty());
}

static void test_tcp_partial_pdu_times_out() {
    TestTcpServer serverPort(502, 100);
    TestTcpClient clientPort;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 3), 502));
    std::shared_ptr<Link> link = pendingLinks().front();

    // Length announces 6 bytes; only the unit id is sent.
    const uint8_t partial[] = {0x00, 0x01, 0x00, 0x00, 0x00, 0x06, 0x01};
    link->c2s.insert(link->c2s.end(), partial, partial + sizeof(partial));
    server.task();
    TEST_ASSERT_TRUE(link->connected);
    g_modbusMicros += 200U * 1000UL;
    server.task();
    TEST_ASSERT_FALSE(link->connected);
    TEST_ASSERT_EQUAL_UINT32(1, serverPort.stats().timeouts);
}

// A client that sends part of the MBAP header and goes away must not keep its
// slot: the header gets the same deadline as the PDU.  Found on the bench with
// an ESP32-S3: connected() does not report that close while unread bytes are
// pending, so four such clients left the server refusing everybody.
static void test_tcp_partial_header_times_out() {
    TestTcpServer serverPort(502, 100);
    TestTcpClient clientPort;
    StaticBank<128, 32> bank;
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 4), 502));
    std::shared_ptr<Link> link = pendingLinks().front();

    const uint8_t partial[] = {0x00, 0x01, 0x00, 0x00};
    link->c2s.insert(link->c2s.end(), partial, partial + sizeof(partial));
    server.task();
    TEST_ASSERT_TRUE(link->connected);
    g_modbusMicros += 50U * 1000UL;      // inside the deadline: still waiting
    server.task();
    TEST_ASSERT_TRUE(link->connected);
    g_modbusMicros += 200U * 1000UL;     // past it: the slot is freed
    server.task();
    TEST_ASSERT_FALSE(link->connected);
    TEST_ASSERT_EQUAL_UINT32(1, serverPort.stats().timeouts);
}

// The deadline counts from the first byte of the header, not from the accept:
// a client that connects, stays quiet and later sends a whole request is served.
static void test_tcp_quiet_client_then_request_is_served() {
    TestTcpServer serverPort(502, 100);
    TestTcpClient clientPort;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    clientPort.begin();
    TEST_ASSERT_TRUE(clientPort.connect(IPAddress(127, 0, 0, 5), 502));
    std::shared_ptr<Link> link = pendingLinks().front();
    server.task();
    g_modbusMicros += 5000UL * 1000UL;   // five quiet seconds
    server.task();
    TEST_ASSERT_TRUE(link->connected);
    const uint8_t request[] = {0x00, 0x01, 0x00, 0x00, 0x00, 0x06, 0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    link->c2s.insert(link->c2s.end(), request, request + sizeof(request));
    server.task();
    TEST_ASSERT_FALSE(link->s2c.empty());
    TEST_ASSERT_EQUAL_UINT32(0, serverPort.stats().timeouts);
}

// Four clients that each leave half a header fill every slot.  After the
// deadline a fifth, well-behaved client is accepted and answered.
static void test_tcp_half_header_clients_do_not_lock_the_server() {
    TestTcpServer serverPort(502, 100);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());
    std::vector<std::shared_ptr<Link>> stale;
    for (uint8_t i = 0; i < kMaxTcpClients; ++i) {
        TestTcpClient client;
        client.begin();
        TEST_ASSERT_TRUE(client.connect(IPAddress(127, 0, 0, static_cast<uint8_t>(60 + i)), 502));
        stale.push_back(pendingLinks().back());
        const uint8_t partial[] = {0x00, 0x01, 0x00, 0x00};
        stale.back()->c2s.insert(stale.back()->c2s.end(), partial, partial + sizeof(partial));
    }
    server.task();   // accepts the four
    server.task();   // sees the half headers and starts their clocks
    g_modbusMicros += 200U * 1000UL;
    server.task();   // deadline passed: the four slots are free again
    for (size_t i = 0; i < stale.size(); ++i) TEST_ASSERT_FALSE(stale[i]->connected);

    TestTcpClient good;
    good.begin();
    TEST_ASSERT_TRUE(good.connect(IPAddress(127, 0, 0, 70), 502));
    std::shared_ptr<Link> link = pendingLinks().front();
    const uint8_t request[] = {0x00, 0x02, 0x00, 0x00, 0x00, 0x06, 0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    link->c2s.insert(link->c2s.end(), request, request + sizeof(request));
    server.task();
    TEST_ASSERT_TRUE(link->connected);
    TEST_ASSERT_FALSE(link->s2c.empty());
    TEST_ASSERT_EQUAL_UINT32(0, serverPort.stats().overrunErrors);
}

#if defined(ARDUINO)
void setup() {}
void loop() {}
#else

// A socket with a complete frame already buffered must be served even when
// connected() says otherwise.  On Arduino-ESP32 connected() reads errno after a
// zero-length recv(), and a recv() that returned data does not clear errno, so a
// connection carrying a frame could be reported closed because of an error that
// belongs to another connection.  Asking connected() only when the next piece has
// not arrived is the A9-2 fix; the first half of this test fails against the
// earlier order.
static void test_tcp_serves_buffered_frame_when_connected_reports_closed() {
    TestTcpServer serverPort(502);
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0xCAFE);
    Server server(serverPort, bank, 1);
    TEST_ASSERT_TRUE(server.begin());

    // Accept one client while it really is connected.
    std::shared_ptr<Link> link = std::make_shared<Link>();
    link->ip = IPAddress(127, 0, 0, 1);
    pendingLinks().push_back(link);
    server.task();
    TEST_ASSERT_EQUAL_UINT32(0, serverPort.disconnects());

    // A whole FC03 request arrives while the socket claims to be closed: what
    // ESP32 does when errno carries an error from another connection.  The bytes
    // are already here, so the frame must be consumed before the close is acted on.
    const uint8_t request[] = {0x00, 0x01, 0x00, 0x00, 0x00, 0x06, 0x01, 0x03, 0x00, 0x00, 0x00, 0x01};
    link->in(true).insert(link->in(true).end(), request, request + sizeof(request));
    link->connected = false;

    server.task();
    TEST_ASSERT_EQUAL_UINT32(12, link->pos(true));            // header AND PDU consumed
    TEST_ASSERT_GREATER_THAN_UINT32(0, serverPort.stats().rxBytes);
    TEST_ASSERT_EQUAL_UINT32(0, serverPort.disconnects());    // and nothing was dropped

    // Once the buffer is empty the close is honest: it is dropped and counted, so
    // the counter still means something.
    link->in(true).clear();
    link->pos(true) = 0;
    server.task();
    TEST_ASSERT_EQUAL_UINT32(1, serverPort.disconnects());
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_tcp_to_tcp_read_holding);
    RUN_TEST(test_tcp_partial_header_waits);
    RUN_TEST(test_tcp_partial_pdu_times_out);
    RUN_TEST(test_tcp_partial_header_times_out);
    RUN_TEST(test_tcp_quiet_client_then_request_is_served);
    RUN_TEST(test_tcp_half_header_clients_do_not_lock_the_server);
    RUN_TEST(test_tcp_idle_timeout_closes_connection);
    RUN_TEST(test_tcp_accept_is_bounded_per_task);
    RUN_TEST(test_tcp_full_refuses_active_clients);
    RUN_TEST(test_tcp_full_evicts_idle_client);
    RUN_TEST(test_tcp_peer_info_and_role);
    RUN_TEST(test_tcp_partial_write_closes_server_connection);
    RUN_TEST(test_tcp_send_with_zero_peer_is_rejected);
    RUN_TEST(test_tcp_client_partial_write_disconnects);
    RUN_TEST(test_tcp_round_robin_does_not_starve_clients);
    RUN_TEST(test_tcp_serves_buffered_frame_when_connected_reports_closed);
    return UNITY_END();
}
#endif
