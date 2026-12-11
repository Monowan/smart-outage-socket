#ifndef APPCONTEXT_H
#define APPCONTEXT_H

#include "DataModels.h"
#include <vector>

// Глобальний контекст застосунку з динамічними каналами
struct AppContextEx {
    AppConfig config;
    ThermalModel thermal;
    RuntimeStatus status;
    SensorReadings sensors;
    TimerConfig timer;
    OutageData outage;
    std::vector<RelayChannel> relays;
    std::vector<InputChannel> inputs;
    std::vector<RelayRule> rules;
};

#endif // APPCONTEXT_H
