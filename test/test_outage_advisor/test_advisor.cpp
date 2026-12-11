#include <unity.h>
#include <string.h>
#include "../lib/SmartCore/OutageAdvisor.h"
#include "../include/DataModels.h"

static ScheduleSlot g_slots[8];
static OutageData g_outages;
static ThermalModel g_tm;
static RuntimeStatus g_st;
static AppConfig g_cfg;

void setUp(void) {
    memset(g_slots, 0, sizeof(g_slots));
    g_slots[0].enabled = true;
    g_slots[0].mode = 1;
    g_slots[0].daysMask = 1;      // Monday
    g_slots[0].startMin = 0;
    g_slots[0].endMin = 0;
    g_slots[0].targetTempC = 0.0f;

    memset(&g_outages, 0, sizeof(g_outages));
    g_outages.validToday = true;
    g_outages.validTomorrow = false;
    for (int i = 0; i < 48; i++) {
        g_outages.today[i] = PWR_ON;
        g_outages.tomorrow[i] = PWR_ON;
    }
    g_outages.lastError[0] = '\0';

    memset(&g_tm, 0, sizeof(g_tm));
    g_tm.calibrated = true;
    g_tm.heatingRateCPerMin = 0.06f;
    g_tm.coolingRateCPerMin = 0.01f;
    g_tm.lagMinutes = 2.0f;

    memset(&g_st, 0, sizeof(g_st));
    g_st.outageBoostActive = false;
    g_st.outageConflictDetected = false;
    g_st.effectiveTargetTempC = 0.0f;
    g_st.advisorNote[0] = '\0';

    memset(&g_cfg, 0, sizeof(g_cfg));
    g_cfg.outageEnabled = true;
    g_cfg.outageScenario = SCENARIO_START_EARLIER;
    g_cfg.safetyMarginPct = 15;
    g_cfg.boostDeltaC = 2.0f;
    g_cfg.maxSafeTempC = 32.0f;
    g_cfg.targetTempC = 22.0f;
}

void tearDown(void) {
}

void test_scenario_start_earlier(void) {
    // Розклад о 07:00 на 22°C, зараз 19°C (прогрів 60 хв -> старт о 06:00),
    // але о 06:00–07:00 PWR_OFF! О 05:35 має вийти OUT_EARLY.
    g_slots[0].startMin = 420;   // 07:00
    g_slots[0].endMin = 1080;    // 18:00
    g_slots[0].targetTempC = 22.0f;

    // 06:00–07:00 = комірки 12, 13 = PWR_OFF
    g_outages.today[12] = PWR_OFF;
    g_outages.today[13] = PWR_OFF;

    uint8_t todayWday = 0;
    uint16_t nowMin = 335;       // 05:35

    ModuleDecision d = OutageAdvisor::evaluate(g_cfg, g_outages, g_tm, g_slots,
                                                todayWday, nowMin, 19.0f, true, g_st);

    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
    TEST_ASSERT_EQUAL_STRING("OUT_EARLY", d.reason);
    TEST_ASSERT_TRUE(d.relayOn);
}

void test_scenario_overheat_boost(void) {
    // Світло є о 13:20, розклад 12:00–18:00 (22°C), о 14:00–17:00 PWR_OFF (180 хв).
    // Перевірити: outageBoostActive == true, effectiveTargetTempC > 22.0f.
    g_cfg.outageScenario = SCENARIO_OVERHEAT_BOOST;

    g_slots[0].startMin = 720;   // 12:00
    g_slots[0].endMin = 1080;    // 18:00
    g_slots[0].targetTempC = 22.0f;

    // 14:00–17:00 = комірки 28–33 = PWR_OFF
    for (int i = 28; i < 34; i++) {
        g_outages.today[i] = PWR_OFF;
    }

    uint8_t todayWday = 0;
    uint16_t nowMin = 800;       // 13:20

    ModuleDecision d = OutageAdvisor::evaluate(g_cfg, g_outages, g_tm, g_slots,
                                                todayWday, nowMin, 21.0f, true, g_st);

    TEST_ASSERT_TRUE(g_st.outageBoostActive);
    TEST_ASSERT_TRUE(g_st.effectiveTargetTempC > 22.0f);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
    TEST_ASSERT_EQUAL_STRING("OUT_BOOST", d.reason);
}

void test_scenario_notify_only(void) {
    // При конфлікті: outageConflictDetected == true, але action == ACTION_NEUTRAL.
    g_cfg.outageScenario = SCENARIO_NOTIFY_ONLY;

    g_slots[0].startMin = 720;   // 12:00
    g_slots[0].endMin = 1080;    // 18:00
    g_slots[0].targetTempC = 22.0f;

    // 14:00–17:00 = комірки 28–33 = PWR_OFF
    for (int i = 28; i < 34; i++) {
        g_outages.today[i] = PWR_OFF;
    }

    uint8_t todayWday = 0;
    uint16_t nowMin = 800;       // 13:20

    ModuleDecision d = OutageAdvisor::evaluate(g_cfg, g_outages, g_tm, g_slots,
                                                todayWday, nowMin, 21.0f, true, g_st);

    TEST_ASSERT_TRUE(g_st.outageConflictDetected);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
    TEST_ASSERT_FALSE(d.relayOn);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_scenario_start_earlier);
    RUN_TEST(test_scenario_overheat_boost);
    RUN_TEST(test_scenario_notify_only);
    return UNITY_END();
}
