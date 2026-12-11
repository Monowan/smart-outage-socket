#include <unity.h>

void setUp() {}
void tearDown() {}

void test_sanity_passes() {
    TEST_ASSERT_EQUAL(1, 1);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_sanity_passes);
    return UNITY_END();
}
