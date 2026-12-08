// Configuration guards.
//
// MODBUS_SMALL_RAM decides whether the optional function groups are compiled in,
// and it is computed from RAMEND - RAMSTART instead of a chip name.  A name test
// silently skipped every clone: an LGT8F328P has the same 2 KB of RAM as an
// ATmega328P but does not define __AVR_ATmega328P__, so MODBUS_ENABLE_FILE_RECORDS
// stayed on in a board that cannot afford it (found 2026-12-08).
#include <unity.h>
#include <modbus/Config.h>

void setUp() {}
void tearDown() {}

static void test_config_defines_the_ram_based_switch() {
#ifdef MODBUS_SMALL_RAM
    const int defined = 1;
#else
    const int defined = 0;
#endif
    TEST_ASSERT_EQUAL_INT(1, defined);
}

static void test_config_host_is_not_small_ram() {
    // The host build is not an AVR: it keeps the full feature set, so the optional
    // groups cannot be compiled out by accident there.
    TEST_ASSERT_EQUAL_INT(0, MODBUS_SMALL_RAM);
#if !MODBUS_ENABLE_FILE_RECORDS
    TEST_FAIL_MESSAGE("file records must stay enabled on a non-AVR target");
#endif
}

static void test_config_optionals_are_independent_switches() {
#ifdef MODBUS_ENABLE_DEVICE_ID
    const int deviceId = 1;
#else
    const int deviceId = 0;
#endif
#ifdef MODBUS_ENABLE_DIAGNOSTICS
    const int diagnostics = 1;
#else
    const int diagnostics = 0;
#endif
    TEST_ASSERT_EQUAL_INT(1, deviceId);
    TEST_ASSERT_EQUAL_INT(1, diagnostics);
}

int main(int, char**) {
    UNITY_BEGIN();
    RUN_TEST(test_config_defines_the_ram_based_switch);
    RUN_TEST(test_config_host_is_not_small_ram);
    RUN_TEST(test_config_optionals_are_independent_switches);
    return UNITY_END();
}
