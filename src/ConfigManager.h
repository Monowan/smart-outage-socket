#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "DataModels.h"
#include <vector>

class ConfigManager {
public:
    static void setDefaults(AppConfig& cfg, ThermalModel& tm);
    static bool begin(AppContext& ctx);

    static bool loadConfig(AppConfig& cfg);
    static bool saveConfig(const AppConfig& cfg);

    static bool saveThermal(const ThermalModel& tm);
    static bool loadThermal(ThermalModel& tm);
    static bool saveRuntimePersist(bool relayOn, double totalWh);

    static bool exportConfigJson(Print& out, bool maskPasswords);
    static bool importConfigJson(const char* rawJson, AppConfig& cfg);

    static bool loadAutomation(std::vector<RelayChannel>& relays, std::vector<InputChannel>& inputs, std::vector<RelayRule>& rules);
    static bool saveAutomation(const std::vector<RelayChannel>& relays, const std::vector<InputChannel>& inputs, const std::vector<RelayRule>& rules);

private:
    static AppContext* s_ctx;
    static bool loadState(AppContext& ctx);
    static bool saveState(const AppContext& ctx);
};

#endif // CONFIGMANAGER_H
