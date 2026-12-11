#include <unity.h>
#include <string.h>
#include "../lib/SmartCore/LogicModules.h"
#include "../include/DataModels.h"

// ============================================================================
// ThermostatModule tests
// ============================================================================

void test_thermostat_heating_below_low_turns_on(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        true, 20.0f, true, 22.0f, 1.0f, false, false, 32.0f);
    // low = 22 - 0.5 = 21.5, high = 22 + 0.5 = 22.5
    // 20.0 <= 21.5 -> REQUEST_ON
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
    TEST_ASSERT_EQUAL(30, d.priority);
    TEST_ASSERT_EQUAL_STRING("THM_HEAT", d.reason);
    TEST_ASSERT_TRUE(d.relayOn);
}

void test_thermostat_heating_above_high_turns_off(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        true, 23.0f, true, 22.0f, 1.0f, false, true, 32.0f);
    // 23.0 >= 22.5 -> REQUEST_OFF
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);
    TEST_ASSERT_EQUAL_STRING("THM_OK", d.reason);
    TEST_ASSERT_FALSE(d.relayOn);
}

void test_thermostat_heating_in_zone_holds_state_on(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        true, 22.0f, true, 22.0f, 1.0f, false, true, 32.0f);
    // 22.0 у зоні (21.5, 22.5), currentRelayOn=true -> REQUEST_ON (HOLD)
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
    TEST_ASSERT_EQUAL_STRING("THM_HOLD", d.reason);
    TEST_ASSERT_TRUE(d.relayOn);
}

void test_thermostat_heating_in_zone_holds_state_off(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        true, 22.0f, true, 22.0f, 1.0f, false, false, 32.0f);
    // 22.0 у зоні, currentRelayOn=false -> REQUEST_OFF (HOLD)
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);
    TEST_ASSERT_EQUAL_STRING("THM_HOLD", d.reason);
    TEST_ASSERT_FALSE(d.relayOn);
}

void test_thermostat_disabled_returns_neutral(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        false, 20.0f, true, 22.0f, 1.0f, false, false, 32.0f);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
    TEST_ASSERT_EQUAL(0, d.priority);
}

void test_thermostat_dht_invalid_force_off(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        true, 20.0f, false, 22.0f, 1.0f, false, false, 32.0f);
    TEST_ASSERT_EQUAL(ACTION_FORCE_OFF, d.action);
    TEST_ASSERT_EQUAL(100, d.priority);
    TEST_ASSERT_EQUAL_STRING("DHT_FAULT", d.reason);
    TEST_ASSERT_FALSE(d.relayOn);
}

void test_thermostat_overheat_force_off(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        true, 35.0f, true, 22.0f, 1.0f, false, true, 32.0f);
    // 35.0 >= 32.0 -> FORCE_OFF OVERHEAT
    TEST_ASSERT_EQUAL(ACTION_FORCE_OFF, d.action);
    TEST_ASSERT_EQUAL(100, d.priority);
    TEST_ASSERT_EQUAL_STRING("OVERHEAT", d.reason);
    TEST_ASSERT_FALSE(d.relayOn);
}

void test_thermostat_cooling_above_high_turns_on(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        true, 25.0f, true, 22.0f, 1.0f, true, false, 32.0f);
    // cooling: low=21.5, high=22.5; 25.0 >= 22.5 -> REQUEST_ON
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
    TEST_ASSERT_EQUAL_STRING("CLR_COOL", d.reason);
    TEST_ASSERT_TRUE(d.relayOn);
}

void test_thermostat_cooling_below_low_turns_off(void) {
    ModuleDecision d = ThermostatModule::evaluate(
        true, 20.0f, true, 22.0f, 1.0f, true, true, 32.0f);
    // cooling: 20.0 <= 21.5 -> REQUEST_OFF
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);
    TEST_ASSERT_EQUAL_STRING("CLR_OK", d.reason);
    TEST_ASSERT_FALSE(d.relayOn);
}

// ============================================================================
// TimerModule tests
// ============================================================================

void test_timer_countdown_running_returns_tmr_run(void) {
    TimerConfig cfg;
    cfg.enabled = true;
    cfg.isCountdown = true;
    cfg.remainingSec = 100;
    cfg.targetOn = true;
    cfg.cyclic = false;
    cfg.onMin = 0;
    cfg.offMin = 0;
    cfg.currentPhaseOn = false;
    cfg.phaseElapsedSec = 0;

    ModuleDecision d = TimerModule::tick(cfg, 10);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
    TEST_ASSERT_EQUAL(50, d.priority);
    TEST_ASSERT_EQUAL_STRING("TMR_RUN", d.reason);
    TEST_ASSERT_TRUE(d.relayOn);
    TEST_ASSERT_EQUAL(90, cfg.remainingSec);
}

void test_timer_countdown_reaches_zero_disables(void) {
    TimerConfig cfg;
    cfg.enabled = true;
    cfg.isCountdown = true;
    cfg.remainingSec = 5;
    cfg.targetOn = true;
    cfg.cyclic = false;
    cfg.onMin = 0;
    cfg.offMin = 0;
    cfg.currentPhaseOn = false;
    cfg.phaseElapsedSec = 0;

    ModuleDecision d = TimerModule::tick(cfg, 5);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
    TEST_ASSERT_FALSE(cfg.enabled); // вимкнено після досягнення 0
    TEST_ASSERT_EQUAL(0, cfg.remainingSec);
}

void test_timer_countdown_no_underflow(void) {
    TimerConfig cfg;
    cfg.enabled = true;
    cfg.isCountdown = true;
    cfg.remainingSec = 3;
    cfg.targetOn = false;
    cfg.cyclic = false;
    cfg.onMin = 0;
    cfg.offMin = 0;
    cfg.currentPhaseOn = false;
    cfg.phaseElapsedSec = 0;

    ModuleDecision d = TimerModule::tick(cfg, 100); // більше ніж remainingSec
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
    TEST_ASSERT_FALSE(cfg.enabled);
    TEST_ASSERT_EQUAL(0, cfg.remainingSec);
}

void test_timer_disabled_returns_neutral(void) {
    TimerConfig cfg;
    cfg.enabled = false;
    cfg.isCountdown = true;
    cfg.remainingSec = 100;

    ModuleDecision d = TimerModule::tick(cfg, 10);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
}

void test_timer_cyclic_switches_on_to_off(void) {
    TimerConfig cfg;
    cfg.enabled = true;
    cfg.isCountdown = false;
    cfg.remainingSec = 0;
    cfg.targetOn = false;
    cfg.cyclic = true;
    cfg.onMin = 1;   // 60 сек у фазі ON
    cfg.offMin = 1;  // 60 сек у фазі OFF
    cfg.currentPhaseOn = true;
    cfg.phaseElapsedSec = 0;

    // Пропускаємо 60 сек -> має перемикнутись у OFF
    ModuleDecision d = TimerModule::tick(cfg, 60);
    TEST_ASSERT_FALSE(cfg.currentPhaseOn);
    TEST_ASSERT_EQUAL(0, cfg.phaseElapsedSec);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_OFF, d.action);
    TEST_ASSERT_EQUAL_STRING("TMR_CYC", d.reason);
}

void test_timer_cyclic_switches_off_to_on(void) {
    TimerConfig cfg;
    cfg.enabled = true;
    cfg.isCountdown = false;
    cfg.remainingSec = 0;
    cfg.targetOn = false;
    cfg.cyclic = true;
    cfg.onMin = 1;
    cfg.offMin = 1;
    cfg.currentPhaseOn = false;
    cfg.phaseElapsedSec = 0;

    ModuleDecision d = TimerModule::tick(cfg, 60);
    TEST_ASSERT_TRUE(cfg.currentPhaseOn);
    TEST_ASSERT_EQUAL(0, cfg.phaseElapsedSec);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
}

void test_timer_cyclic_stays_in_phase(void) {
    TimerConfig cfg;
    cfg.enabled = true;
    cfg.isCountdown = false;
    cfg.remainingSec = 0;
    cfg.targetOn = false;
    cfg.cyclic = true;
    cfg.onMin = 10;
    cfg.offMin = 10;
    cfg.currentPhaseOn = true;
    cfg.phaseElapsedSec = 30; // 30 сек у фазі ON (загалом 600)

    ModuleDecision d = TimerModule::tick(cfg, 10);
    TEST_ASSERT_TRUE(cfg.currentPhaseOn);
    TEST_ASSERT_EQUAL(40, cfg.phaseElapsedSec);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
}

// ============================================================================
// ScheduleModule tests
// ============================================================================

void test_schedule_normal_slot_active(void) {
    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].daysMask = 0x7F; // усі дні тижня
    slots[0].startMin = 8 * 60;   // 08:00
    slots[0].endMin = 17 * 60;    // 17:00

    ScheduleSlot out;
    int8_t idx = -1;
    bool found = ScheduleModule::findActiveSlot(
        true, slots, 2, 10 * 60 + 30, out, idx); // середа 10:30
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL(0, idx);
    TEST_ASSERT_EQUAL(8 * 60, out.startMin);
    TEST_ASSERT_EQUAL(17 * 60, out.endMin);
}

void test_schedule_normal_slot_outside_range(void) {
    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].daysMask = 0x7F;
    slots[0].startMin = 8 * 60;
    slots[0].endMin = 17 * 60;

    ScheduleSlot out;
    int8_t idx = -1;
    bool found = ScheduleModule::findActiveSlot(
        true, slots, 2, 20 * 60, out, idx); // 20:00 — поза діапазоном
    TEST_ASSERT_FALSE(found);
    TEST_ASSERT_EQUAL(-1, idx);
}

void test_schedule_midnight_crossing_active_after_midnight(void) {
    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].daysMask = 0x7F; // усередині поточного дня
    slots[0].startMin = 23 * 60;  // 23:00
    slots[0].endMin = 5 * 60;     // 05:00 (після півночі)

    ScheduleSlot out;
    int8_t idx = -1;
    bool found = ScheduleModule::findActiveSlot(
        true, slots, 2, 2 * 60, out, idx); // середа 02:00
    // 02:00 < 05:00, перевіряємо маску вчорашнього дня (вівторок = (2+6)%7 = 1)
    // bitsMask = 0x7F включає вівторок
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL(0, idx);
}

void test_schedule_midnight_crossing_active_before_midnight(void) {
    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].daysMask = 0x7F;
    slots[0].startMin = 23 * 60;  // 23:00
    slots[0].endMin = 5 * 60;     // 05:00

    ScheduleSlot out;
    int8_t idx = -1;
    bool found = ScheduleModule::findActiveSlot(
        true, slots, 2, 23 * 60 + 30, out, idx); // середа 23:30
    TEST_ASSERT_TRUE(found);
    TEST_ASSERT_EQUAL(0, idx);
}

void test_schedule_disabled_slot_ignored(void) {
    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = false;
    slots[0].daysMask = 0x7F;
    slots[0].startMin = 8 * 60;
    slots[0].endMin = 17 * 60;

    ScheduleSlot out;
    int8_t idx = -1;
    bool found = ScheduleModule::findActiveSlot(
        true, slots, 2, 10 * 60, out, idx);
    TEST_ASSERT_FALSE(found);
    TEST_ASSERT_EQUAL(-1, idx);
}

void test_schedule_schedules_disabled_returns_false(void) {
    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].daysMask = 0x7F;
    slots[0].startMin = 8 * 60;
    slots[0].endMin = 17 * 60;

    ScheduleSlot out;
    int8_t idx = -1;
    bool found = ScheduleModule::findActiveSlot(
        false, slots, 2, 10 * 60, out, idx);
    TEST_ASSERT_FALSE(found);
}

void test_schedule_wrong_day_ignored(void) {
    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].daysMask = 0x01; // лише понеділок (bit 0)
    slots[0].startMin = 8 * 60;
    slots[0].endMin = 17 * 60;

    ScheduleSlot out;
    int8_t idx = -1;
    bool found = ScheduleModule::findActiveSlot(
        true, slots, 2, 10 * 60, out, idx); // середа — не понеділок
    TEST_ASSERT_FALSE(found);
}

// ============================================================================
// Test runner
// ============================================================================

int main(void) {
    UNITY_BEGIN();

    // Thermostat
    RUN_TEST(test_thermostat_heating_below_low_turns_on);
    RUN_TEST(test_thermostat_heating_above_high_turns_off);
    RUN_TEST(test_thermostat_heating_in_zone_holds_state_on);
    RUN_TEST(test_thermostat_heating_in_zone_holds_state_off);
    RUN_TEST(test_thermostat_disabled_returns_neutral);
    RUN_TEST(test_thermostat_dht_invalid_force_off);
    RUN_TEST(test_thermostat_overheat_force_off);
    RUN_TEST(test_thermostat_cooling_above_high_turns_on);
    RUN_TEST(test_thermostat_cooling_below_low_turns_off);

    // Timer
    RUN_TEST(test_timer_countdown_running_returns_tmr_run);
    RUN_TEST(test_timer_countdown_reaches_zero_disables);
    RUN_TEST(test_timer_countdown_no_underflow);
    RUN_TEST(test_timer_disabled_returns_neutral);
    RUN_TEST(test_timer_cyclic_switches_on_to_off);
    RUN_TEST(test_timer_cyclic_switches_off_to_on);
    RUN_TEST(test_timer_cyclic_stays_in_phase);

    // Schedule
    RUN_TEST(test_schedule_normal_slot_active);
    RUN_TEST(test_schedule_normal_slot_outside_range);
    RUN_TEST(test_schedule_midnight_crossing_active_after_midnight);
    RUN_TEST(test_schedule_midnight_crossing_active_before_midnight);
    RUN_TEST(test_schedule_disabled_slot_ignored);
    RUN_TEST(test_schedule_schedules_disabled_returns_false);
    RUN_TEST(test_schedule_wrong_day_ignored);

    return UNITY_END();
}
