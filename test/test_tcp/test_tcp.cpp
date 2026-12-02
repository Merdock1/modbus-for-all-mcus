#include <unity.h>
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
        link_->out(server_).push_back(value);
        return 1;
    }
    size_t write(const uint8_t* data, size_t size) {
        if (!link_) return 0;
        link_->out(server_).insert(link_->out(server_).end(), data, data + size);
        return size;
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
static void onResponse(void*, Result result, const Frame&) {
    g_called = true;
    g_result = result;
}

void setUp() {
    g_now = 1000;
    g_called = false;
    g_result = Result::Ok;
    g_accepted = false;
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

    serverPort.begin();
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
    serverPort.begin();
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
    serverPort.begin();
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

static void test_tcp_peer_info_and_role() {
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

static void test_tcp_partial_pdu_times_out() {
    TestTcpServer serverPort(502, 100);
    TestTcpClient clientPort;
    StaticBank<128, 32> bank;
    bank.add(holding(0), 0x1111);
    Server server(serverPort, bank, 1);
    serverPort.begin();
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

#if defined(ARDUINO)
void setup() {}
void loop() {}
#else
int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_tcp_to_tcp_read_holding);
    RUN_TEST(test_tcp_partial_header_waits);
    RUN_TEST(test_tcp_partial_pdu_times_out);
    RUN_TEST(test_tcp_idle_timeout_closes_connection);
    RUN_TEST(test_tcp_peer_info_and_role);
    return UNITY_END();
}
#endif
