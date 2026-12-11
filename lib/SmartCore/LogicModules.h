#ifndef LOGICMODULES_H
#define LOGICMODULES_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "DataModels.h"

class ThermostatModule {
public:
    static ModuleDecision evaluate(bool enabled, float currentTemp, bool dhtValid,
                                   float targetTemp, float hysteresis, bool coolingMode,
                                   bool currentRelayOn, float maxSafeTemp);
};

class TimerModule {
public:
    static ModuleDecision tick(TimerConfig& cfg, uint32_t elapsedSec);
};

class ScheduleModule {
public:
    static bool findActiveSlot(bool schedulesEnabled, const ScheduleSlot slots[8],
                               uint8_t tmWday, uint16_t minuteOfDay,
                               ScheduleSlot& outSlot, int8_t& outIdx);
};

#endif // LOGICMODULES_H
