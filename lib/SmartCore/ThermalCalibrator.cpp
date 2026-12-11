#include <math.h>
#include <string.h>
#include "ThermalCalibrator.h"
#include "DataModels.h"

// Static state
float ThermalCalibrator::_startTemp = 0.0f;
uint16_t ThermalCalibrator::_durationMin = 30;
uint32_t ThermalCalibrator::_startSec = 0;
bool ThermalCalibrator::_started = false;
uint32_t ThermalCalibrator::_lastPointSec = 0;
uint32_t ThermalCalibrator::_relayOffSinceSec = 0;
float ThermalCalibrator::_relayOffTempC = 0.0f;
bool ThermalCalibrator::_relayOffTracked = false;

void ThermalCalibrator::startCalibration(ThermalModel& tm, RuntimeStatus& st, float currentTemp,
                                         bool dhtValid, uint16_t durationMin)
{
    if (!dhtValid) {
        st.calibPhase = CALIB_ERROR;
        return;
    }

    tm.pointCount = 0;
    st.calibPhase = CALIB_HEATING;
    st.calibElapsedMin = 0;

    _startTemp = currentTemp;
    _durationMin = (durationMin < 10) ? 10 : (durationMin > 60) ? 60 : durationMin;
    _startSec = 0;
    _started = false;
    _lastPointSec = 0;
    _relayOffTracked = false;

    // Записуємо точку 0
    if (tm.pointCount < 60) {
        tm.points[tm.pointCount].elapsedMin = 0;
        tm.points[tm.pointCount].tempC = currentTemp;
        tm.pointCount++;
    }
}

void ThermalCalibrator::stopCalibration(RuntimeStatus& st) {
    st.calibPhase = CALIB_IDLE;
    _relayOffTracked = false;
}

void ThermalCalibrator::finishHeating(ThermalModel& tm, RuntimeStatus& st, uint32_t nowEpoch) {
    // Знайти першу точку і где temp rose by >= 0.3°C (lag point)
    int8_t lagIdx = -1;
    for (uint8_t i = 1; i < tm.pointCount; i++) {
        if (tm.points[i].tempC - tm.points[0].tempC >= 0.3f) {
            lagIdx = (int8_t)i;
            break;
        }
    }

    if (lagIdx < 0) {
        // Lag не знайдено — використовуємо значення за замовчуванням
        tm.lagMinutes = 2.0f;
        st.calibPhase = CALIB_ERROR;
        return;
    }

    // Точка після лагу (lagIdx) і остання точка (pointCount - 1)
    if (tm.pointCount == 0) {
        st.calibPhase = CALIB_ERROR;
        return;
    }
    uint8_t lastIdx = tm.pointCount - 1;
    if (lastIdx <= (uint8_t)lagIdx) {
        st.calibPhase = CALIB_ERROR;
        return;
    }

    uint16_t t_lag = tm.points[lagIdx].elapsedMin;
    float T_lag = tm.points[lagIdx].tempC;
    uint16_t t_end = tm.points[lastIdx].elapsedMin;
    float T_end = tm.points[lastIdx].tempC;

    if (t_end > t_lag && T_end > T_lag) {
        float rate = (T_end - T_lag) / (float)(t_end - t_lag);
        if (rate < 0.005f) rate = 0.005f;
        if (rate > 3.0f) rate = 3.0f;
        tm.heatingRateCPerMin = rate;

        // lagMinutes = час від start до lagIdx
        tm.lagMinutes = (float)t_lag;
        if (tm.lagMinutes < 0.5f) tm.lagMinutes = 0.5f;

        tm.calibrated = true;
        tm.lastCalibEpoch = nowEpoch;
        st.calibPhase = CALIB_DONE;
    } else {
        st.calibPhase = CALIB_ERROR;
    }
}

ModuleDecision ThermalCalibrator::tick(ThermalModel& tm, RuntimeStatus& st, float currentTemp,
                                       bool dhtValid, float maxSafeTemp, uint32_t nowSec,
                                       uint32_t nowEpoch)
{
    ModuleDecision neutral;
    neutral.action = ACTION_NEUTRAL;
    neutral.priority = 0;
    neutral.relayOn = false;
    neutral.tempC = currentTemp;
    neutral.heating = false;
    memset(neutral.reason, 0, sizeof(neutral.reason));

    // ========================================================================
    // Пасивна оцінка охолодження (CALIB_IDLE)
    // ========================================================================
    if (st.calibPhase == CALIB_IDLE && !st.relayOn && dhtValid) {
        if (!_relayOffTracked) {
            _relayOffSinceSec = nowSec;
            _relayOffTempC = currentTemp;
            _relayOffTracked = true;
        } else {
            uint32_t offSec = nowSec - _relayOffSinceSec;
            float tempDrop = _relayOffTempC - currentTemp;
            if (offSec >= 20u * 60u && tempDrop >= 0.4f) {
                float newRate = tempDrop / (offSec / 60.0f);
                if (newRate < 0.003f) newRate = 0.003f;
                if (newRate > 1.0f) newRate = 1.0f;
                // EMA: 0.3 * newRate + 0.7 * oldRate
                tm.coolingRateCPerMin = 0.3f * newRate + 0.7f * tm.coolingRateCPerMin;
                if (tm.coolingRateCPerMin < 0.003f) tm.coolingRateCPerMin = 0.003f;
                if (tm.coolingRateCPerMin > 1.0f) tm.coolingRateCPerMin = 1.0f;
                // Скидаємо відлік після оновлення
                _relayOffSinceSec = nowSec;
                _relayOffTempC = currentTemp;
            }
        }
    } else if (st.calibPhase != CALIB_IDLE || st.relayOn || !dhtValid) {
        _relayOffTracked = false;
    }

    // ========================================================================
    // Фаза нагріву (CALIB_HEATING)
    // ========================================================================
    if (st.calibPhase == CALIB_HEATING) {
        // Аварійна зупинка
        if (!dhtValid || currentTemp >= maxSafeTemp) {
            bool success = (tm.pointCount >= 5) && ((currentTemp - _startTemp) >= 0.8f);
            if (success) {
                finishHeating(tm, st, nowEpoch);
            } else {
                st.calibPhase = CALIB_ERROR;
            }
            ModuleDecision d;
            d.action = ACTION_FORCE_OFF;
            d.priority = 100;
            d.relayOn = false;
            d.tempC = currentTemp;
            d.heating = false;
            strncpy(d.reason, "CALIB_ABORT", sizeof(d.reason) - 1);
            d.reason[sizeof(d.reason) - 1] = '\0';
            return d;
        }

        // Ініціалізуємо _startSec на першому тику (точка 0 вже записана startCalibration)
        if (!_started) {
            _startSec = nowSec;
            _started = true;

            ModuleDecision d;
            d.action = ACTION_REQUEST_ON;
            d.priority = 80;
            d.relayOn = true;
            d.tempC = currentTemp;
            d.heating = true;
            strncpy(d.reason, "CALIB_HEAT", sizeof(d.reason) - 1);
            d.reason[sizeof(d.reason) - 1] = '\0';
            return d;
        }

        // Запис точки кожні 60 секунд
        uint32_t elapsedSec = nowSec - _startSec;
        uint16_t elapsedMin = (uint16_t)(elapsedSec / 60);
        st.calibElapsedMin = elapsedMin;

        if (_lastPointSec == 0 || elapsedSec - _lastPointSec >= 60u) {
            if (tm.pointCount < 60) {
                tm.points[tm.pointCount].elapsedMin = elapsedMin;
                tm.points[tm.pointCount].tempC = currentTemp;
                tm.pointCount++;
            }
            _lastPointSec = elapsedSec;
        }

        // Перевірка умови завершення нагріву
        if (elapsedMin >= _durationMin || (currentTemp - _startTemp) >= 4.0f) {
            finishHeating(tm, st, nowEpoch);
            if (tm.calibrated) {
                st.calibPhase = CALIB_DONE;
            }
            // Якщо finishHeating поставив CALIB_ERROR — залишаємо як є
        }

        ModuleDecision d;
        d.action = ACTION_REQUEST_ON;
        d.priority = 80;
        d.relayOn = true;
        d.tempC = currentTemp;
        d.heating = true;
        strncpy(d.reason, "CALIB_HEAT", sizeof(d.reason) - 1);
        d.reason[sizeof(d.reason) - 1] = '\0';
        return d;
    }

    return neutral;
}

uint16_t ThermalCalibrator::calculatePreheatMinutes(const ThermalModel& tm, float currentTemp,
                                                    float targetTemp, uint8_t safetyMarginPct)
{
    if (currentTemp >= targetTemp) {
        return 0;
    }

    float rate = (tm.heatingRateCPerMin > 0.005f) ? tm.heatingRateCPerMin : 0.05f;
    float rawMin = tm.lagMinutes + ((targetTemp - currentTemp) / rate) *
                   (1.0f + (float)safetyMarginPct / 100.0f);

    // constrain(ceilf(rawMin), 1.0f, 360.0f)
    if (rawMin < 1.0f) rawMin = 1.0f;
    if (rawMin > 360.0f) rawMin = 360.0f;
    return (uint16_t)ceilf(rawMin);
}

ModuleDecision ThermalCalibrator::evaluateOptimalStart(bool enabled, const ThermalModel& tm,
        const ScheduleSlot slots[8], uint8_t todayWday, uint16_t nowMin,
        float currentTemp, bool dhtValid, uint8_t safetyMarginPct)
{
    ModuleDecision neutral;
    neutral.action = ACTION_NEUTRAL;
    neutral.priority = 0;
    neutral.relayOn = false;
    neutral.tempC = currentTemp;
    neutral.heating = false;
    memset(neutral.reason, 0, sizeof(neutral.reason));

    if (!enabled || !dhtValid || !tm.calibrated) {
        return neutral;
    }

    // Шукаємо найближчий слот термостата (mode == 1), що починається через 1..360 хв
    int8_t bestIdx = -1;
    uint16_t bestDelta = 0;
    float bestTargetTemp = 0.0f;

    for (int i = 0; i < 8; i++) {
        const ScheduleSlot& s = slots[i];
        if (!s.enabled || s.mode != 1) {
            continue;
        }

        // Перевіряємо поточний день
        if ((s.daysMask & (1 << todayWday)) == 0) {
            continue;
        }

        // Розраховуємо deltaMin до початку слоту
        uint16_t deltaMin;
        if (s.startMin > nowMin) {
            deltaMin = s.startMin - nowMin;
        } else if (s.startMin < nowMin) {
            // Слот вже пройшов сьогодні — перевіряємо на завтра
            uint8_t tomorrowWday = (todayWday + 1) % 7;
            if ((s.daysMask & (1 << tomorrowWday)) == 0) {
                continue;
            }
            deltaMin = (1440 - nowMin) + s.startMin;
        } else {
            // startMin == nowMin — слот починається зараз
            deltaMin = 0;
        }

        if (deltaMin < 1 || deltaMin > 360) {
            continue;
        }

        if (bestIdx < 0 || deltaMin < bestDelta) {
            bestIdx = i;
            bestDelta = deltaMin;
            bestTargetTemp = s.targetTempC;
        }
    }

    if (bestIdx < 0) {
        return neutral;
    }

    uint16_t needMin = calculatePreheatMinutes(tm, currentTemp, bestTargetTemp, safetyMarginPct);

    if (needMin > 0 && bestDelta <= needMin) {
        ModuleDecision d;
        d.action = ACTION_REQUEST_ON;
        d.priority = 40;
        d.relayOn = true;
        d.tempC = currentTemp;
        d.heating = true;
        strncpy(d.reason, "PREHEAT", sizeof(d.reason) - 1);
        d.reason[sizeof(d.reason) - 1] = '\0';
        return d;
    }

    return neutral;
}
