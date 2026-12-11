#ifndef THERMALCALIBRATOR_H
#define THERMALCALIBRATOR_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "DataModels.h"

class ThermalCalibrator {
public:
    static void startCalibration(ThermalModel& tm, RuntimeStatus& st, float currentTemp,
                                 bool dhtValid, uint16_t durationMin = 30);

    static void stopCalibration(RuntimeStatus& st);

    static ModuleDecision tick(ThermalModel& tm, RuntimeStatus& st, float currentTemp,
                               bool dhtValid, float maxSafeTemp, uint32_t nowSec,
                               uint32_t nowEpoch);

    static uint16_t calculatePreheatMinutes(const ThermalModel& tm, float currentTemp,
                                            float targetTemp, uint8_t safetyMarginPct);

    static ModuleDecision evaluateOptimalStart(bool enabled, const ThermalModel& tm,
            const ScheduleSlot slots[8], uint8_t todayWday, uint16_t nowMin,
            float currentTemp, bool dhtValid, uint8_t safetyMarginPct);

private:
    static void finishHeating(ThermalModel& tm, RuntimeStatus& st, uint32_t nowEpoch);

    static float _startTemp;
    static uint16_t _durationMin;
    static uint32_t _startSec;
    static uint32_t _lastPointSec;
    static bool _started;

    // Пасивний моніторинг охолодження (CALIB_IDLE)
    static uint32_t _relayOffSinceSec;
    static float _relayOffTempC;
    static bool _relayOffTracked;
};

#endif // THERMALCALIBRATOR_H
