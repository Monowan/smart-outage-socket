#include <math.h>
#include <stdio.h>
#include <string.h>
#include "OutageAdvisor.h"
#include "ThermalCalibrator.h"
#include "../include/DataModels.h"

namespace {

// Отримати стан комірки за абсолютною хвилиною (0..2879 для сьогодні+завтра)
int8_t getCell(const OutageData& outages, int absMin) {
    if (absMin < 0) return PWR_UNKNOWN;
    if (absMin < 1440) return outages.today[absMin / 30];
    if (absMin < 2880) return outages.tomorrow[(absMin - 1440) / 30];
    return PWR_UNKNOWN;
}

// Поточний або найближчий майбутній слот термостата у горизонті 360 хв
bool findSlot(const ScheduleSlot slots[8], uint8_t todayWday, uint16_t nowMin,
              int& outStartAbs, int& outEndAbs, float& outTargetTemp)
{
    int bestIdx = -1;
    int bestDelta = 361;

    for (int i = 0; i < 8; i++) {
        const ScheduleSlot& s = slots[i];
        if (!s.enabled || s.mode != 1) continue;
        if ((s.daysMask & (1 << todayWday)) == 0) continue;

        int startAbs = (int)s.startMin;
        int endAbs = (int)s.endMin;
        if (startAbs >= endAbs) continue; // пропускаємо порожні/перехідні

        int delta;
        if (nowMin >= (uint16_t)startAbs && nowMin < (uint16_t)endAbs) {
            // Слот активний зараз
            delta = 0;
        } else if (nowMin < (uint16_t)startAbs) {
            delta = startAbs - (int)nowMin;
            if (delta > 360) continue;
        } else {
            // Слот вже пройшов сьогодні — спробуємо завтра
            uint8_t tomorrowWday = (todayWday + 1) % 7;
            if ((s.daysMask & (1 << tomorrowWday)) == 0) continue;
            delta = (1440 - (int)nowMin) + startAbs;
            if (delta > 360) continue;
            startAbs += 1440;
            endAbs += 1440;
        }

        if (delta < bestDelta) {
            bestIdx = i;
            bestDelta = delta;
            outStartAbs = startAbs;
            outEndAbs = endAbs;
            outTargetTemp = s.targetTempC;
        }
    }

    return bestIdx >= 0;
}

// Знайти першу комірку з відключенням (PWR_OFF або PWR_POSSIBLE) при або після nowMin
// у діапазоні [fromAbs, toAbs). Повертає абсолютну хвилину початку відключення або -1.
int findNextOutage(const OutageData& outages, int fromAbs, int toAbs, int16_t& outDurMin) {
    outDurMin = 0;
    int m = fromAbs;
    while (m < toAbs) {
        int8_t c = getCell(outages, m);
        if (c == PWR_OFF || c == PWR_POSSIBLE) {
            // Рахуємо тривалість послідовних відключених комірок
            int dur = 0;
            int mm = m;
            while (mm < toAbs) {
                int8_t cc = getCell(outages, mm);
                if (cc == PWR_OFF || cc == PWR_POSSIBLE) {
                    dur += 30;
                    mm += 30;
                } else {
                    break;
                }
            }
            outDurMin = (int16_t)dur;
            return m;
        }
        m += 30;
    }
    return -1;
}

} // namespace

ModuleDecision OutageAdvisor::evaluate(const AppConfig& cfg, const OutageData& outages,
                                       const ThermalModel& tm, const ScheduleSlot slots[8],
                                       uint8_t todayWday, uint16_t nowMin,
                                       float currentTemp, bool dhtValid,
                                       RuntimeStatus& st)
{
    ModuleDecision neutral;
    neutral.action = ACTION_NEUTRAL;
    neutral.priority = 0;
    neutral.relayOn = false;
    neutral.tempC = currentTemp;
    neutral.heating = false;
    memset(neutral.reason, 0, sizeof(neutral.reason));

    // Крок 1: рані виходи
    if (!cfg.outageEnabled || !outages.validToday || !dhtValid) {
        st.outageBoostActive = false;
        st.outageConflictDetected = false;
        st.effectiveTargetTempC = cfg.targetTempC;
        st.advisorNote[0] = '\0';
        return neutral;
    }

    // Крок 2: знайти слот розкладу
    int slotStartAbs = 0, slotEndAbs = 0;
    float targetTemp = 0.0f;
    if (!findSlot(slots, todayWday, nowMin, slotStartAbs, slotEndAbs, targetTemp)) {
        st.outageBoostActive = false;
        st.outageConflictDetected = false;
        st.effectiveTargetTempC = cfg.targetTempC;
        st.advisorNote[0] = '\0';
        return neutral;
    }

    // Крок 3: попередній прогрів
    uint16_t preheatMin = ThermalCalibrator::calculatePreheatMinutes(tm, currentTemp, targetTemp,
                                                                     (uint8_t)cfg.safetyMarginPct);

    // Крок 4: перевірка комірок відключень
    int blockedPreheatMin = 0;

    // Вікно попереднього прогріву: [slotStartAbs - preheatMin, slotStartAbs]
    int preheatStart = slotStartAbs - (int)preheatMin;
    if (preheatStart < 0) preheatStart = 0;

    for (int absMin = preheatStart; absMin < slotStartAbs; absMin += 30) {
        int8_t cell = getCell(outages, absMin);
        if (cell == PWR_OFF) {
            blockedPreheatMin += 30; // кожна комірка = 30 хв
        }
    }

    // Вікно конфлікту: [slotStartAbs, min(slotEndAbs, nowMin + 240)]
    int conflictEnd = slotEndAbs;
    int nowPlus240 = (int)nowMin + 240;
    if (conflictEnd > nowPlus240) conflictEnd = nowPlus240;

    int16_t outageDurMin = 0;
    int nextOutageAbs = findNextOutage(outages, slotStartAbs, conflictEnd, outageDurMin);
    bool outageAhead = (nextOutageAbs >= 0);

    if (outageAhead) {
        st.outageConflictDetected = true;
    } else {
        st.outageConflictDetected = false;
    }

    // Крок 5: вибраний сценарій
    int scenario = cfg.outageScenario;

    // SCENARIO_SKIP_USELESS: якщо за < 15 хв почнеться відключення > 60 хв
    if (scenario == SCENARIO_SKIP_USELESS || scenario == SCENARIO_EARLIER_AND_BOOST) {
        if (outageAhead && outageDurMin > 60) {
            int timeToOutage = nextOutageAbs - (int)nowMin;
            if (timeToOutage > 0 && timeToOutage < 15) {
                st.outageBoostActive = false;
                st.effectiveTargetTempC = cfg.targetTempC;
                snprintf(st.advisorNote, sizeof(st.advisorNote), "OUT_SKIP: skip useless heating");
                ModuleDecision d;
                d.action = ACTION_REQUEST_OFF;
                d.priority = 45;
                d.relayOn = false;
                d.tempC = currentTemp;
                d.heating = false;
                strncpy(d.reason, "OUT_SKIP", sizeof(d.reason) - 1);
                d.reason[sizeof(d.reason) - 1] = '\0';
                return d;
            }
        }
    }

    // SCENARIO_START_EARLIER / EARLIER_AND_BOOST: зсунути старт прогріву раніше
    if (scenario == SCENARIO_START_EARLIER || scenario == SCENARIO_EARLIER_AND_BOOST) {
        int shiftedStart = slotStartAbs - (int)preheatMin - blockedPreheatMin;
        if (shiftedStart < 0) shiftedStart = 0;

        if ((int)nowMin >= shiftedStart && (int)nowMin < slotStartAbs) {
            // Настав зсунутий час старту прогріву
            st.outageBoostActive = false;
            st.effectiveTargetTempC = targetTemp;
            snprintf(st.advisorNote, sizeof(st.advisorNote), "OUT_EARLY: start preheat early");
            ModuleDecision d;
            d.action = ACTION_REQUEST_ON;
            d.priority = 45;
            d.relayOn = true;
            d.tempC = currentTemp;
            d.heating = true;
            strncpy(d.reason, "OUT_EARLY", sizeof(d.reason) - 1);
            d.reason[sizeof(d.reason) - 1] = '\0';
            return d;
        }
    }

    // SCENARIO_OVERHEAT_BOOST / EARLIER_AND_BOOST: перегрів перед відключенням
    if (scenario == SCENARIO_OVERHEAT_BOOST || scenario == SCENARIO_EARLIER_AND_BOOST) {
        if (outageAhead && outageDurMin > 0) {
            int timeToOutage = nextOutageAbs - (int)nowMin;
            if (timeToOutage > 0 && timeToOutage <= 60) {
                // Чи є світло зараз (поточна комірка PWR_ON)?
                int8_t nowCell = getCell(outages, (int)nowMin);
                if (nowCell == PWR_ON || nowCell == PWR_UNKNOWN) {
                    float autoBoost;
                    if (tm.coolingRateCPerMin > 0.003f) {
                        autoBoost = tm.coolingRateCPerMin * (float)outageDurMin * 0.8f;
                    } else {
                        autoBoost = cfg.boostDeltaC;
                    }
                    float boost = fminf(cfg.boostDeltaC, autoBoost);
                    st.effectiveTargetTempC = fminf(cfg.maxSafeTempC, targetTemp + boost);
                    st.outageBoostActive = true;
                    snprintf(st.advisorNote, sizeof(st.advisorNote),
                             "OUT_BOOST: boost=%.1fC effTarget=%.1fC", boost, st.effectiveTargetTempC);

                    ModuleDecision d;
                    d.action = (currentTemp < st.effectiveTargetTempC) ? ACTION_REQUEST_ON : ACTION_REQUEST_OFF;
                    d.priority = 45;
                    d.relayOn = (currentTemp < st.effectiveTargetTempC);
                    d.tempC = currentTemp;
                    d.heating = (currentTemp < st.effectiveTargetTempC);
                    strncpy(d.reason, "OUT_BOOST", sizeof(d.reason) - 1);
                    d.reason[sizeof(d.reason) - 1] = '\0';
                    return d;
                }
            }
        }
    }

    // SCENARIO_NOTIFY_ONLY: лише прапор і нотатка, реле не чіпаємо
    if (scenario == SCENARIO_NOTIFY_ONLY) {
        if (outageAhead) {
            st.outageConflictDetected = true;
            snprintf(st.advisorNote, sizeof(st.advisorNote), "OUT_NOTIFY: conflict detected");
        }
        st.outageBoostActive = false;
        st.effectiveTargetTempC = cfg.targetTempC;
        return neutral;
    }

    // За замовчуванням: не чіпаємо реле, але оновлюємо прапори
    st.outageBoostActive = false;
    st.effectiveTargetTempC = cfg.targetTempC;
    return neutral;
}
