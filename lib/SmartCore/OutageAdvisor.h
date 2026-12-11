#ifndef OUTAGEADVISOR_H
#define OUTAGEADVISOR_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "DataModels.h"

// Чистий C++ модуль (без Arduino.h) — тестується через pio test -e native.
class OutageAdvisor {
public:
    // Головна оцінка. Повертає ModuleDecision для Реле Арбітра.
    static ModuleDecision evaluate(const AppConfig& cfg, const OutageData& outages,
                                   const ThermalModel& tm, const ScheduleSlot slots[8],
                                   uint8_t todayWday, uint16_t nowMin,
                                   float currentTemp, bool dhtValid,
                                   RuntimeStatus& st);
};

#endif // OUTAGEADVISOR_H
