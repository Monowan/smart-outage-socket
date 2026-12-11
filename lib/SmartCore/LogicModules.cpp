#include <string.h>
#include <math.h>
#include "LogicModules.h"
#include "DataModels.h"

// ============================================================================
// ThermostatModule
// ============================================================================

ModuleDecision ThermostatModule::evaluate(bool enabled, float currentTemp, bool dhtValid,
                                          float targetTemp, float hysteresis, bool coolingMode,
                                          bool currentRelayOn, float maxSafeTemp)
{
    ModuleDecision neutral;
    neutral.action = ACTION_NEUTRAL;
    neutral.priority = 0;
    neutral.relayOn = false;
    neutral.tempC = 0.0f;
    neutral.heating = false;
    memset(neutral.reason, 0, sizeof(neutral.reason));

    if (!enabled) {
        return neutral;
    }

    if (!dhtValid) {
        ModuleDecision d;
        d.action = ACTION_FORCE_OFF;
        d.priority = 100;
        d.relayOn = false;
        d.tempC = currentTemp;
        d.heating = false;
        strncpy(d.reason, "DHT_FAULT", sizeof(d.reason) - 1);
        d.reason[sizeof(d.reason) - 1] = '\0';
        return d;
    }

    if (!coolingMode && currentTemp >= maxSafeTemp) {
        ModuleDecision d;
        d.action = ACTION_FORCE_OFF;
        d.priority = 100;
        d.relayOn = false;
        d.tempC = currentTemp;
        d.heating = false;
        strncpy(d.reason, "OVERHEAT", sizeof(d.reason) - 1);
        d.reason[sizeof(d.reason) - 1] = '\0';
        return d;
    }

    float low = targetTemp - hysteresis * 0.5f;
    float high = targetTemp + hysteresis * 0.5f;

    ModuleDecision d;
    d.tempC = currentTemp;
    d.heating = !coolingMode;
    memset(d.reason, 0, sizeof(d.reason));

    if (!coolingMode) {
        // Обігрів
        if (currentTemp <= low) {
            d.action = ACTION_REQUEST_ON;
            d.priority = 30;
            d.relayOn = true;
            strncpy(d.reason, "THM_HEAT", sizeof(d.reason) - 1);
        } else if (currentTemp >= high) {
            d.action = ACTION_REQUEST_OFF;
            d.priority = 30;
            d.relayOn = false;
            strncpy(d.reason, "THM_OK", sizeof(d.reason) - 1);
        } else {
            // У зоні гістерезису — тримати поточний стан
            d.action = currentRelayOn ? ACTION_REQUEST_ON : ACTION_REQUEST_OFF;
            d.priority = 30;
            d.relayOn = currentRelayOn;
            strncpy(d.reason, "THM_HOLD", sizeof(d.reason) - 1);
        }
    } else {
        // Охолодження — симетрична інверсія
        if (currentTemp >= high) {
            d.action = ACTION_REQUEST_ON;
            d.priority = 30;
            d.relayOn = true;
            strncpy(d.reason, "CLR_COOL", sizeof(d.reason) - 1);
        } else if (currentTemp <= low) {
            d.action = ACTION_REQUEST_OFF;
            d.priority = 30;
            d.relayOn = false;
            strncpy(d.reason, "CLR_OK", sizeof(d.reason) - 1);
        } else {
            d.action = currentRelayOn ? ACTION_REQUEST_ON : ACTION_REQUEST_OFF;
            d.priority = 30;
            d.relayOn = currentRelayOn;
            strncpy(d.reason, "CLR_HOLD", sizeof(d.reason) - 1);
        }
    }

    d.reason[sizeof(d.reason) - 1] = '\0';
    return d;
}

// ============================================================================
// TimerModule
// ============================================================================

ModuleDecision TimerModule::tick(TimerConfig& cfg, uint32_t elapsedSec)
{
    ModuleDecision neutral;
    neutral.action = ACTION_NEUTRAL;
    neutral.priority = 0;
    neutral.relayOn = false;
    neutral.tempC = 0.0f;
    neutral.heating = false;
    memset(neutral.reason, 0, sizeof(neutral.reason));

    if (!cfg.enabled) {
        return neutral;
    }

    if (cfg.isCountdown) {
        // Зворотний відлік
        if (elapsedSec >= cfg.remainingSec) {
            cfg.remainingSec = 0;
        } else {
            cfg.remainingSec -= elapsedSec;
        }

        if (cfg.remainingSec == 0) {
            cfg.enabled = false;
            return neutral; // ACTION_NEUTRAL при завершенні
        }

        ModuleDecision d;
        d.action = cfg.targetOn ? ACTION_REQUEST_ON : ACTION_REQUEST_OFF;
        d.priority = 50;
        d.relayOn = cfg.targetOn;
        d.tempC = 0.0f;
        d.heating = cfg.targetOn;
        strncpy(d.reason, "TMR_RUN", sizeof(d.reason) - 1);
        d.reason[sizeof(d.reason) - 1] = '\0';
        return d;
    }

    if (cfg.cyclic && cfg.onMin > 0 && cfg.offMin > 0) {
        cfg.phaseElapsedSec += elapsedSec;

        if (cfg.currentPhaseOn) {
            uint32_t onSec = (uint32_t)cfg.onMin * 60UL;
            if (cfg.phaseElapsedSec >= onSec) {
                cfg.currentPhaseOn = false;
                cfg.phaseElapsedSec = 0;
            }
        } else {
            uint32_t offSec = (uint32_t)cfg.offMin * 60UL;
            if (cfg.phaseElapsedSec >= offSec) {
                cfg.currentPhaseOn = true;
                cfg.phaseElapsedSec = 0;
            }
        }

        ModuleDecision d;
        d.action = cfg.currentPhaseOn ? ACTION_REQUEST_ON : ACTION_REQUEST_OFF;
        d.priority = 50;
        d.relayOn = cfg.currentPhaseOn;
        d.tempC = 0.0f;
        d.heating = cfg.currentPhaseOn;
        strncpy(d.reason, "TMR_CYC", sizeof(d.reason) - 1);
        d.reason[sizeof(d.reason) - 1] = '\0';
        return d;
    }

    return neutral;
}

// ============================================================================
// ScheduleModule
// ============================================================================

bool ScheduleModule::findActiveSlot(bool schedulesEnabled, const ScheduleSlot slots[8],
                                    uint8_t tmWday, uint16_t minuteOfDay,
                                    ScheduleSlot& outSlot, int8_t& outIdx)
{
    if (!schedulesEnabled) {
        return false;
    }

    for (int i = 0; i < 8; i++) {
        const ScheduleSlot& s = slots[i];
        if (!s.enabled) {
            continue;
        }

        if ((s.daysMask & (1 << tmWday)) == 0) {
            continue;
        }

        if (s.startMin < s.endMin) {
            // Звичайний інтервал
            if (minuteOfDay >= s.startMin && minuteOfDay < s.endMin) {
                outSlot = s;
                outIdx = (int8_t)i;
                return true;
            }
        } else if (s.startMin > s.endMin) {
            // Перехід через північ (напр. 22:00 -> 06:00)
            if (minuteOfDay >= s.startMin) {
                // Частка поточного дня
                outSlot = s;
                outIdx = (int8_t)i;
                return true;
            }
            if (minuteOfDay < s.endMin) {
                // Частка наступного дня — перевіряємо маску вчорашнього дня
                uint8_t prevDay = (tmWday + 6) % 7;
                if ((s.daysMask & (1 << prevDay)) != 0) {
                    outSlot = s;
                    outIdx = (int8_t)i;
                    return true;
                }
            }
        }
        // startMin == endMin — слот вимкнений/порожній, пропускаємо
    }

    return false;
}
