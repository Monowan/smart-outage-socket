#include <unity.h>
#include <string.h>
#include "../lib/SmartCore/ThermalCalibrator.h"
#include "../include/DataModels.h"

// ============================================================================
// ThermalCalibrator tests
// ============================================================================

void test_calibrator_dht_invalid_sets_error(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    RuntimeStatus st;
    memset(&st, 0, sizeof(st));

    ThermalCalibrator::startCalibration(tm, st, 20.0f, false, 30);
    TEST_ASSERT_EQUAL(CALIB_ERROR, st.calibPhase);
    TEST_ASSERT_FALSE(tm.calibrated);
}

void test_calibrator_heating_20min_success(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    RuntimeStatus st;
    memset(&st, 0, sizeof(st));

    // Початок калібрування
    ThermalCalibrator::startCalibration(tm, st, 20.0f, true, 30);
    TEST_ASSERT_EQUAL(CALIB_HEATING, st.calibPhase);
    TEST_ASSERT_EQUAL(1, tm.pointCount);
    TEST_ASSERT_EQUAL(0, tm.points[0].elapsedMin);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, tm.points[0].tempC);

    // Симулюємо 20 хвилин нагріву:
    // хвилі 0..4: температура 20.0..20.2 (лаг)
    // хвилі 5..20: ріст 0.15°C/хв
    uint32_t baseSec = 100000;
    for (uint16_t m = 1; m <= 20; m++) {
        float temp;
        if (m <= 4) {
            temp = 20.0f + 0.05f * m;  // 20.05, 20.10, 20.15, 20.20
        } else {
            temp = 20.2f + 0.15f * (m - 4);  // 20.35, 20.50, ..., 22.40
        }

        ModuleDecision d = ThermalCalibrator::tick(tm, st, temp, true, 32.0f,
                                                    baseSec + m * 60, baseSec + m * 60);
        // Поки триває нагрів — CALIB_HEAT
        if (st.calibPhase == CALIB_HEATING) {
            TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
            TEST_ASSERT_EQUAL_STRING("CALIB_HEAT", d.reason);
            TEST_ASSERT_TRUE(d.relayOn);
        } else {
            break; // калібрування завершилось
        }
    }

    // Після 20 хвилин нагрівуtemperature = 20.2 + 0.15*16 = 22.6°C
    // Виріст від старту: 22.6 - 20.0 = 2.6°C >= 4.0f? Ні, але elapsedMin = 20 < 30
    // Тому calibration буде CALIB_HEATING (не завершено за 20 хв)
    // Але давайте продовжимо до 25 хвилин (temp = 20.2 + 0.15*21 = 23.35, diff = 3.35)
    // До 27 хвилин: temp = 20.2 + 0.15*23 = 23.65, diff = 3.65
    // До 28 хвилин: temp = 20.2 + 0.15*24 = 23.8, diff = 3.8
    // До 29 хвилин: temp = 20.2 + 0.15*25 = 23.95, diff = 3.95
    // До 30 хвилин: temp = 20.2 + 0.15*26 = 24.1, diff = 4.1 >= 4.0f -> CALIB_DONE

    // Продовжуємо до 30 хвилин
    for (uint16_t m = 21; m <= 30; m++) {
        float temp = 20.2f + 0.15f * (m - 4);
        ModuleDecision d = ThermalCalibrator::tick(tm, st, temp, true, 32.0f,
                                                    baseSec + m * 60, baseSec + m * 60);
        if (st.calibPhase == CALIB_HEATING) {
            TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
        } else {
            break;
        }
    }

    // Після 30 хвилин calibration має завершитися успішно
    TEST_ASSERT_EQUAL(CALIB_DONE, st.calibPhase);
    TEST_ASSERT_TRUE(tm.calibrated);

    // lagMinutes: перша точка де temp - 20.0 >= 0.3
    // хвилина 4: temp = 20.35, diff = 0.35 >= 0.3 -> lagIdx = 4, lagMinutes = 4
    TEST_ASSERT_EQUAL_FLOAT(4.0f, tm.lagMinutes);

    // heatingRate: (T_end - T_lag) / (t_end - t_lag)
    // T_end = 24.1, t_end = 30, T_lag = 20.35, t_lag = 5
    // rate = (24.1 - 20.35) / 25 = 3.75 / 25 = 0.15
    TEST_ASSERT_EQUAL_FLOAT(0.15f, tm.heatingRateCPerMin);
}

void test_calibrator_overheat_abort(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    RuntimeStatus st;
    memset(&st, 0, sizeof(st));

    ThermalCalibrator::startCalibration(tm, st, 20.0f, true, 30);

    // Перевищуємо maxSafeTemp на початку
    ModuleDecision d = ThermalCalibrator::tick(tm, st, 35.0f, true, 32.0f, 100000, 100000);
    TEST_ASSERT_EQUAL(ACTION_FORCE_OFF, d.action);
    TEST_ASSERT_EQUAL_STRING("CALIB_ABORT", d.reason);
    // Немає достатньо точок для успішного завершення
    TEST_ASSERT_EQUAL(CALIB_ERROR, st.calibPhase);
}

void test_calibrator_stop_returns_idle(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    RuntimeStatus st;
    memset(&st, 0, sizeof(st));
    st.calibPhase = CALIB_HEATING;

    ThermalCalibrator::stopCalibration(st);
    TEST_ASSERT_EQUAL(CALIB_IDLE, st.calibPhase);
}

void test_calculate_preheat_minutes_current_above_target(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    tm.calibrated = true;
    tm.heatingRateCPerMin = 0.15f;
    tm.lagMinutes = 5.0f;

    uint16_t min = ThermalCalibrator::calculatePreheatMinutes(tm, 23.0f, 22.0f, 15);
    TEST_ASSERT_EQUAL(0, min);
}

void test_calculate_preheat_minutes_default_rate(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    tm.calibrated = true;
    tm.heatingRateCPerMin = 0.001f;  // дуже низький -> використовується 0.05f
    tm.lagMinutes = 5.0f;

    uint16_t min = ThermalCalibrator::calculatePreheatMinutes(tm, 20.0f, 22.0f, 0);
    // rate = 0.05, rawMin = 5 + (2/0.05) * 1.0 = 5 + 40 = 45
    TEST_ASSERT_EQUAL(45, min);
}

void test_calculate_preheat_minutes_with_safety_margin(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    tm.calibrated = true;
    tm.heatingRateCPerMin = 0.15f;
    tm.lagMinutes = 5.0f;

    // rawMin = 5 + (3/0.15) * 1.15 = 5 + 20 * 1.15 = 5 + 23 = 28
    uint16_t min = ThermalCalibrator::calculatePreheatMinutes(tm, 19.0f, 22.0f, 15);
    TEST_ASSERT_EQUAL(28, min);
}

void test_evaluate_optimal_start_not_calibrated(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    tm.calibrated = false;

    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].mode = 1;
    slots[0].daysMask = 0x7F;
    slots[0].startMin = 7 * 60;
    slots[0].targetTempC = 22.0f;

    ModuleDecision d = ThermalCalibrator::evaluateOptimalStart(
        true, tm, slots, 2, 6 * 60 + 35, 19.0f, true, 15);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
}

void test_evaluate_optimal_start_neutral_when_too_early(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    tm.calibrated = true;
    tm.heatingRateCPerMin = 0.15f;
    tm.lagMinutes = 5.0f;

    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].mode = 1;
    slots[0].daysMask = 0x7F;
    slots[0].startMin = 7 * 60;   // 07:00
    slots[0].targetTempC = 22.0f;

    // Зараз 06:20, deltaMin = 40, needMin = 28 -> 40 > 28 -> NEUTRAL
    ModuleDecision d = ThermalCalibrator::evaluateOptimalStart(
        true, tm, slots, 2, 6 * 60 + 20, 19.0f, true, 15);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
}

void test_evaluate_optimal_start_preheat_when_close(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    tm.calibrated = true;
    tm.heatingRateCPerMin = 0.15f;
    tm.lagMinutes = 5.0f;

    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].mode = 1;
    slots[0].daysMask = 0x7F;
    slots[0].startMin = 7 * 60;   // 07:00
    slots[0].targetTempC = 22.0f;

    // Зараз 06:35, deltaMin = 25, needMin = 28 -> 25 <= 28 -> PREHEAT
    ModuleDecision d = ThermalCalibrator::evaluateOptimalStart(
        true, tm, slots, 2, 6 * 60 + 35, 19.0f, true, 15);
    TEST_ASSERT_EQUAL(ACTION_REQUEST_ON, d.action);
    TEST_ASSERT_EQUAL_STRING("PREHEAT", d.reason);
    TEST_ASSERT_TRUE(d.relayOn);
    TEST_ASSERT_EQUAL(40, d.priority);
}

void test_evaluate_optimal_start_slot_not_today(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    tm.calibrated = true;
    tm.heatingRateCPerMin = 0.15f;
    tm.lagMinutes = 5.0f;

    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].mode = 1;
    slots[0].daysMask = 0x01;  // лише понеділок
    slots[0].startMin = 7 * 60;
    slots[0].targetTempC = 22.0f;

    // Середа (2) — слот не активний
    ModuleDecision d = ThermalCalibrator::evaluateOptimalStart(
        true, tm, slots, 2, 6 * 60 + 35, 19.0f, true, 15);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
}

void test_evaluate_optimal_start_mode_not_thermostat(void) {
    ThermalModel tm;
    memset(&tm, 0, sizeof(tm));
    tm.calibrated = true;
    tm.heatingRateCPerMin = 0.15f;
    tm.lagMinutes = 5.0f;

    ScheduleSlot slots[8];
    memset(slots, 0, sizeof(slots));
    slots[0].enabled = true;
    slots[0].mode = 0;  // не термостат
    slots[0].daysMask = 0x7F;
    slots[0].startMin = 7 * 60;
    slots[0].targetTempC = 22.0f;

    ModuleDecision d = ThermalCalibrator::evaluateOptimalStart(
        true, tm, slots, 2, 6 * 60 + 35, 19.0f, true, 15);
    TEST_ASSERT_EQUAL(ACTION_NEUTRAL, d.action);
}

// ============================================================================
// Test runner
// ============================================================================

int main(void) {
    UNITY_BEGIN();

    RUN_TEST(test_calibrator_dht_invalid_sets_error);
    RUN_TEST(test_calibrator_heating_20min_success);
    RUN_TEST(test_calibrator_overheat_abort);
    RUN_TEST(test_calibrator_stop_returns_idle);
    RUN_TEST(test_calculate_preheat_minutes_current_above_target);
    RUN_TEST(test_calculate_preheat_minutes_default_rate);
    RUN_TEST(test_calculate_preheat_minutes_with_safety_margin);
    RUN_TEST(test_evaluate_optimal_start_not_calibrated);
    RUN_TEST(test_evaluate_optimal_start_neutral_when_too_early);
    RUN_TEST(test_evaluate_optimal_start_preheat_when_close);
    RUN_TEST(test_evaluate_optimal_start_slot_not_today);
    RUN_TEST(test_evaluate_optimal_start_mode_not_thermostat);

    return UNITY_END();
}
