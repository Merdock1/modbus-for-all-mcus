#include <unity.h>
#include <stdint.h>
#include <memory>
#include <vector>
#include <modbus/Modbus.h>
#include <modbus/TlsPort.h>

using namespace modbus;

struct Link {
    std::vector<uint8_t> c2s;
    std::vector<uint8_t> s2c;
    size_t pos = 0;
    bool up = true;
};

class FakeTlsClient {
  public:
    FakeTlsClient() = default;
    bool connected() const { return link_ && link_->up; }
    int available() const { return link_ ? static_cast<int>(link_->s2c.size() - link_->pos) : 0; }
    int read(uint8_t* data, size_t size) {
        if (!link_) return 0;
        size_t n = 0;
        while (n < size && link_->pos < link_->s2c.size()) data[n++] = link_->s2c[link_->pos++];
        return static_cast<int>(n);
    }
    size_t write(const uint8_t* data, size_t size) {
        if (!link_) return 0;
        link_->c2s.insert(link_->c2s.end(), data, data + size);
        return size;
    }
    void stop() { if (link_) link_->up = false; }
    int connect(IPAddress, uint16_t) { link_ = std::make_shared<Link>(); return 1; }
    IPAddress remoteIP() const { return IPAddress(10, 0, 0, 7); }
    std::shared_ptr<Link> link_;
};

static uint32_t g_now = 1000;
static unsigned long clockNow() { return g_now; }
static bool g_called = false;
static Result g_result = Result::Ok;
static void onResponse(void*, Result result, const Frame&) { g_called = true; g_result = result; }

void setUp() { g_called = false; g_result = Result::Ok; }
void tearDown() {}

static void test_tls_mbap_transaction() {
    TlsClientPort<FakeTlsClient> tls;
    Client client(tls, &clockNow, 1000);
    TEST_ASSERT_TRUE(tls.connect(IPAddress(127, 0, 0, 1), 802));
    uint16_t value = 0;
    TEST_ASSERT_TRUE(client.readHolding(1, 0, 1, &value, &onResponse, nullptr));
    std::shared_ptr<Link> link = tls.client().link_;
    TEST_ASSERT_TRUE(link != nullptr);
    TEST_ASSERT_EQUAL_UINT32(12, link->c2s.size());  // 7 MBAP + 5 PDU
    const uint16_t tid = static_cast<uint16_t>((link->c2s[0] << 8) | link->c2s[1]);
    const uint8_t response[] = {
        static_cast<uint8_t>(tid >> 8), static_cast<uint8_t>(tid & 0xFF),
        0x00, 0x00, 0x00, 0x05, 0x01,
        0x03, 0x02, 0x12, 0x34
    };
    link->s2c.insert(link->s2c.end(), response, response + sizeof(response));
    client.task();
    TEST_ASSERT_TRUE(g_called);
    TEST_ASSERT_TRUE(g_result == Result::Ok);
    TEST_ASSERT_EQUAL_HEX16(0x1234, value);
}

static void test_tls_peer_info_uses_real_port() {
    TlsClientPort<FakeTlsClient> tls;
    TEST_ASSERT_TRUE(tls.connect(IPAddress(10, 0, 0, 7), 1502));
    PeerInfo info;
    TEST_ASSERT_TRUE(tls.peerInfo(0, info));
    TEST_ASSERT_EQUAL_UINT16(1502, info.port);
    TEST_ASSERT_EQUAL_STRING("10.0.0.7", info.address);
    TEST_ASSERT_TRUE(info.secure);
}

#if defined(ARDUINO)
void setup() {}
void loop() {}
#else
int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_tls_mbap_transaction);
    RUN_TEST(test_tls_peer_info_uses_real_port);
    return UNITY_END();
}
#endif
