#include <unity.h>
#include <string.h>
#include "../lib/SmartCore/RelayArbiter.h"
#include "../include/DataModels.h"

static char g_reason[64];

static void clearReason() {
    memset(g_reason, 0, sizeof(g_reason));
}

void setUp(void) {
    clearReason();
}

void tearDown(void) {
}

static ModuleDecision makeDecision(RelayAction action, uint8_t priority,
                                   bool relayOn, const char* reason)
{
    ModuleDecision d;
    d.action = action;
    d.priority = priority;
    d.relayOn = relayOn;
    d.tempC = 0.0f;
    d.heating = false;
    memset(d.reason, 0, sizeof(d.reason));
    if (reason != nullptr) {
        strncpy(d.reason, reason, sizeof(d.reason) - 1);
    }
    return d;
}

void test_all_neutral_returns_off(void) {
    ModuleDecision decisions[2] = {
        makeDecision(ACTION_NEUTRAL, 0, false, "NEUTRAL"),
        makeDecision(ACTION_NEUTRAL, 0, false, "NEUTRAL")
    };
    bool result = RelayArbiter::evaluate(decisions, 2, false, 10000, 0, 30,
                                         false, g_reason, sizeof(g_reason));
    TEST_ASSERT_FALSE(result);
    TEST_ASSERT_EQUAL_STRING("IDLE", g_reason);
}

void test_higher_priority_wins(void) {
    ModuleDecision decisions[2] = {
        makeDecision(ACTION_REQUEST_ON, 30, true, "Thermostat"),
        makeDecision(ACTION_REQUEST_OFF, 60, false, "ManualOverride")
    };
    bool result = RelayArbiter::evaluate(decisions, 2, false, 50000, 0, 30,
                                         false, g_reason, sizeof(g_reason));
    TEST_ASSERT_FALSE(result);
    TEST_ASSERT_EQUAL_STRING("ManualOverride", g_reason);
}

void test_force_off_overrides_everything_and_ignores_antichatter(void) {
    ModuleDecision decisions[2] = {
        makeDecision(ACTION_REQUEST_ON, 60, true, "Manual"),
        makeDecision(ACTION_FORCE_OFF, 100, false, "VoltAlert")
    };
    // nowMs - lastSwitchMs == 1000, minSwitchSec = 60 -> lock would block,
    // but FORCE_OFF ignores anti-chatter
    bool result = RelayArbiter::evaluate(decisions, 2, true, 1100, 100, 60,
                                         false, g_reason, sizeof(g_reason));
    TEST_ASSERT_FALSE(result);
    TEST_ASSERT_EQUAL_STRING("VoltAlert", g_reason);
}

void test_antichatter_blocks_fast_toggle(void) {
    ModuleDecision decisions[1] = {
        makeDecision(ACTION_REQUEST_ON, 30, true, "Thermostat")
    };
    // currentRelayOn = false, nowMs - lastSwitchMs == 5000, minSwitchSec = 30 (30000 ms lock)
    bool result = RelayArbiter::evaluate(decisions, 1, false, 5000, 0, 30,
                                         false, g_reason, sizeof(g_reason));
    TEST_ASSERT_FALSE(result);
    TEST_ASSERT_EQUAL_STRING("WAIT_LOCK", g_reason);
}

void test_antichatter_allows_after_timeout(void) {
    ModuleDecision decisions[1] = {
        makeDecision(ACTION_REQUEST_ON, 30, true, "Thermostat")
    };
    // currentRelayOn = false, nowMs - lastSwitchMs == 31000, minSwitchSec = 30 (30000 ms lock)
    bool result = RelayArbiter::evaluate(decisions, 1, false, 31000, 0, 30,
                                         false, g_reason, sizeof(g_reason));
    TEST_ASSERT_TRUE(result);
    TEST_ASSERT_EQUAL_STRING("Thermostat", g_reason);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_all_neutral_returns_off);
    RUN_TEST(test_higher_priority_wins);
    RUN_TEST(test_force_off_overrides_everything_and_ignores_antichatter);
    RUN_TEST(test_antichatter_blocks_fast_toggle);
    RUN_TEST(test_antichatter_allows_after_timeout);
    return UNITY_END();
}
