// Trivial smoke test for the host-side (env:native) Unity runner.
// Replaced by the real lib tests in slice 1.2.
#include <unity.h>

void test_smoke(void) { TEST_ASSERT_EQUAL_INT(1, 1); }

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    UNITY_BEGIN();
    RUN_TEST(test_smoke);
    return UNITY_END();
}
