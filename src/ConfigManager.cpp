#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "DataModels.h"
#include "ConfigPins.h"
#include "ConfigManager.h"

AppContext* ConfigManager::s_ctx = nullptr;

static float clampf(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int clampi(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void ConfigManager::setDefaults(AppConfig& cfg, ThermalModel& tm) {
    memset(&cfg, 0, sizeof(cfg));
    memset(&tm, 0, sizeof(tm));

    strlcpy(cfg.apPass, "12345678", sizeof(cfg.apPass));
    strlcpy(cfg.deviceName, "smart-socket", sizeof(cfg.deviceName));
    strlcpy(cfg.tzString, "EET-2EEST,M3.5.0/3,M10.5.0/4", sizeof(cfg.tzString));
    strlcpy(cfg.ntpServer1, "pool.ntp.org", sizeof(cfg.ntpServer1));
    strlcpy(cfg.ntpServer2, "time.google.com", sizeof(cfg.ntpServer2));
    cfg.ntpSyncIntervalMin = 60;
    cfg.relayActiveLow = false;
    cfg.powerRestoreMode = 0;
    cfg.minSwitchSec = 30;
    cfg.ratedPowerWatts = 1000;
    cfg.maxSafeTempC = 32.0f;
    cfg.dhtType = 11;
    cfg.voltCalibFactor = 118.0f;
    cfg.voltMinV = 185.0f;
    cfg.voltMaxV = 250.0f;
    cfg.voltProtectEnabled = true;
    cfg.targetTempC = 22.0f;
    cfg.hysteresisC = 0.5f;
    cfg.safetyMarginPct = 15;
    cfg.mqttPort = 1883;
    strlcpy(cfg.mqttPrefix, "smart_socket", sizeof(cfg.mqttPrefix));
    cfg.oledEnabled = false;
    cfg.oledAddr = DEFAULT_OLED_ADDR;
    cfg.oledTimeoutSec = 60;
    cfg.oledAutoRotate = true;
    cfg.dhtEnabled = true;
    cfg.thermostatEnabled = false;
    cfg.schedulesEnabled = false;
    cfg.mqttEnabled = false;
    cfg.mqttServer[0] = '\0';
    cfg.tgEnabled = false;
    cfg.tgToken[0] = '\0';
    cfg.tgChatId[0] = '\0';
    for (int i = 0; i < 8; i++) {
        cfg.schedules[i].startMin = 0;
        cfg.schedules[i].endMin = 0;
    }

    tm.calibrated = false;
    tm.heatingRateCPerMin = 0.1f;
    tm.coolingRateCPerMin = 0.03f;
    tm.lagMinutes = 5.0f;
}

bool ConfigManager::begin(AppContext& ctx) {
    s_ctx = &ctx;

    if (!LittleFS.begin()) {
        Serial.println(F("[CFG] LittleFS mount failed"));
        return false;
    }

    setDefaults(ctx.config, ctx.thermal);

    if (!loadConfig(ctx.config)) {
        Serial.println(F("[CFG] Using defaults (no /config.json)"));
    }

    loadThermal(ctx.thermal);

    loadState(ctx);

    return true;
}

bool ConfigManager::loadConfig(AppConfig& cfg) {
    File f = LittleFS.open("/config.json", "r");
    if (!f) {
        return saveConfig(cfg);
    }

    size_t size = f.size();
    if (size == 0 || size > 4096) {
        f.close();
        return false;
    }

    char buf[2048];
    size_t n = f.readBytes(buf, sizeof(buf) - 1);
    buf[n] = '\0';
    f.close();

    {
        DynamicJsonDocument doc(3584);
        DeserializationError err = deserializeJson(doc, buf);
        if (err) {
            Serial.print(F("[CFG] JSON parse error: "));
            Serial.println(err.c_str());
            return false;
        }

        strlcpy(cfg.apPass, doc["apPass"] | "12345678", sizeof(cfg.apPass));
        strlcpy(cfg.deviceName, doc["deviceName"] | "smart-socket", sizeof(cfg.deviceName));
        strlcpy(cfg.tzString, doc["tzString"] | "EET-2EEST,M3.5.0/3,M10.5.0/4", sizeof(cfg.tzString));
        strlcpy(cfg.ntpServer1, doc["ntpServer1"] | "pool.ntp.org", sizeof(cfg.ntpServer1));
        strlcpy(cfg.ntpServer2, doc["ntpServer2"] | "time.google.com", sizeof(cfg.ntpServer2));
        cfg.ntpSyncIntervalMin = clampi(doc["ntpSyncIntervalMin"] | 60, 1, 1440);
        cfg.relayActiveLow = doc["relayActiveLow"] | false;
        cfg.powerRestoreMode = doc["powerRestoreMode"] | 0;
        cfg.minSwitchSec = clampi(doc["minSwitchSec"] | 30, 0, 3600);
        cfg.ratedPowerWatts = doc["ratedPowerWatts"] | 1000;
        cfg.maxSafeTempC = clampf(doc["maxSafeTempC"] | 32.0f, 5.0f, 80.0f);
        cfg.dhtType = doc["dhtType"] | 11;
        cfg.voltCalibFactor = doc["voltCalibFactor"] | 118.0f;
        cfg.voltMinV = doc["voltMinV"] | 185.0f;
        cfg.voltMaxV = doc["voltMaxV"] | 250.0f;
        cfg.voltProtectEnabled = doc["voltProtectEnabled"] | true;
        cfg.targetTempC = doc["targetTempC"] | 22.0f;
        cfg.hysteresisC = clampf(doc["hysteresisC"] | 0.5f, 0.1f, 5.0f);
        cfg.safetyMarginPct = doc["safetyMarginPct"] | 15;
        cfg.mqttPort = doc["mqttPort"] | 1883;
        strlcpy(cfg.mqttPrefix, doc["mqttPrefix"] | "smart_socket", sizeof(cfg.mqttPrefix));
        cfg.oledEnabled = doc["oledEnabled"] | true;
        cfg.oledAddr = doc["oledAddr"] | DEFAULT_OLED_ADDR;
        cfg.oledTimeoutSec = doc["oledTimeoutSec"] | 60;
        cfg.oledAutoRotate = doc["oledAutoRotate"] | true;
        cfg.dhtEnabled = doc["dhtEnabled"] | true;
        cfg.tempOffsetC = doc["tempOffsetC"] | 0.0f;
        cfg.humOffset = doc["humOffset"] | 0.0f;
        cfg.thermostatEnabled = doc["thermostatEnabled"] | false;
        cfg.schedulesEnabled = doc["schedulesEnabled"] | false;
        cfg.mqttEnabled = doc["mqttEnabled"] | false;
        strlcpy(cfg.mqttServer, doc["mqttServer"] | "", sizeof(cfg.mqttServer));
        cfg.tgEnabled = doc["tgEnabled"] | false;
        strlcpy(cfg.tgToken, doc["tgToken"] | "", sizeof(cfg.tgToken));
        strlcpy(cfg.tgChatId, doc["tgChatId"] | "", sizeof(cfg.tgChatId));
        strlcpy(cfg.wifiSsid, doc["wifiSsid"] | "", sizeof(cfg.wifiSsid));
        strlcpy(cfg.wifiPass, doc["wifiPass"] | "", sizeof(cfg.wifiPass));

        if (doc["schedules"].is<JsonArray>()) {
            JsonArray sched = doc["schedules"].as<JsonArray>();
            for (int i = 0; i < 8 && i < (int)sched.size(); i++) {
                cfg.schedules[i].startMin = clampi(sched[i]["startMin"] | 0, 0, 1439);
                cfg.schedules[i].endMin   = clampi(sched[i]["endMin"]   | 0, 0, 1439);
            }
        }
    }

    return true;
}

bool ConfigManager::saveConfig(const AppConfig& cfg) {
    {
        DynamicJsonDocument doc(3584);
        doc["apPass"] = cfg.apPass;
        doc["deviceName"] = cfg.deviceName;
        doc["tzString"] = cfg.tzString;
        doc["ntpServer1"] = cfg.ntpServer1;
        doc["ntpServer2"] = cfg.ntpServer2;
        doc["ntpSyncIntervalMin"] = cfg.ntpSyncIntervalMin;
        doc["relayActiveLow"] = cfg.relayActiveLow;
        doc["powerRestoreMode"] = cfg.powerRestoreMode;
        doc["minSwitchSec"] = cfg.minSwitchSec;
        doc["ratedPowerWatts"] = cfg.ratedPowerWatts;
        doc["maxSafeTempC"] = cfg.maxSafeTempC;
        doc["dhtType"] = cfg.dhtType;
        doc["voltCalibFactor"] = cfg.voltCalibFactor;
        doc["voltMinV"] = cfg.voltMinV;
        doc["voltMaxV"] = cfg.voltMaxV;
        doc["voltProtectEnabled"] = cfg.voltProtectEnabled;
        doc["targetTempC"] = cfg.targetTempC;
        doc["hysteresisC"] = cfg.hysteresisC;
        doc["safetyMarginPct"] = cfg.safetyMarginPct;
        doc["mqttPort"] = cfg.mqttPort;
        doc["mqttPrefix"] = cfg.mqttPrefix;
        doc["oledEnabled"] = cfg.oledEnabled;
        doc["oledAddr"] = cfg.oledAddr;
        doc["oledTimeoutSec"] = cfg.oledTimeoutSec;
        doc["oledAutoRotate"] = cfg.oledAutoRotate;
        doc["dhtEnabled"] = cfg.dhtEnabled;
        doc["tempOffsetC"] = cfg.tempOffsetC;
        doc["humOffset"] = cfg.humOffset;
        doc["thermostatEnabled"] = cfg.thermostatEnabled;
        doc["schedulesEnabled"] = cfg.schedulesEnabled;
        doc["mqttEnabled"] = cfg.mqttEnabled;
        doc["mqttServer"] = cfg.mqttServer;
        doc["tgEnabled"] = cfg.tgEnabled;
        doc["tgToken"] = cfg.tgToken;
        doc["tgChatId"] = cfg.tgChatId;
        doc["wifiSsid"] = cfg.wifiSsid;
        doc["wifiPass"] = cfg.wifiPass;

        JsonArray sched = doc.createNestedArray("schedules");
        for (int i = 0; i < 8; i++) {
            JsonObject se = sched.createNestedObject();
            se["startMin"] = cfg.schedules[i].startMin;
            se["endMin"] = cfg.schedules[i].endMin;
        }

        File tmp = LittleFS.open("/config.tmp", "w");
        if (!tmp) {
            Serial.println(F("[CFG] Cannot open /config.tmp for write"));
            return false;
        }
        serializeJson(doc, tmp);
        tmp.close();
    }

    LittleFS.remove("/config.json");
    if (!LittleFS.rename("/config.tmp", "/config.json")) {
        Serial.println(F("[CFG] Rename /config.tmp -> /config.json failed"));
        return false;
    }

    return true;
}

bool ConfigManager::saveThermal(const ThermalModel& tm) {
    {
        DynamicJsonDocument doc(512);
        doc["calibrated"] = tm.calibrated;
        doc["heatingRateCPerMin"] = tm.heatingRateCPerMin;
        doc["coolingRateCPerMin"] = tm.coolingRateCPerMin;
        doc["lagMinutes"] = tm.lagMinutes;

        File f = LittleFS.open("/thermal.json", "w");
        if (!f) {
            Serial.println(F("[CFG] Cannot open /thermal.json for write"));
            return false;
        }
        serializeJson(doc, f);
        f.close();
    }
    return true;
}

bool ConfigManager::loadThermal(ThermalModel& tm) {
    File f = LittleFS.open("/thermal.json", "r");
    if (!f) {
        return false;
    }

    {
        DynamicJsonDocument doc(512);
        DeserializationError err = deserializeJson(doc, f);
        f.close();
        if (err) {
            Serial.print(F("[CFG] Thermal JSON error: "));
            Serial.println(err.c_str());
            return false;
        }

        tm.calibrated = doc["calibrated"] | false;
        tm.heatingRateCPerMin = doc["heatingRateCPerMin"] | 0.1f;
        tm.coolingRateCPerMin = doc["coolingRateCPerMin"] | 0.03f;
        tm.lagMinutes = doc["lagMinutes"] | 5.0f;
    }

    return true;
}

bool ConfigManager::loadState(AppContext& ctx) {
    File f = LittleFS.open("/state.json", "r");
    if (!f) {
        return false;
    }

    {
        DynamicJsonDocument doc(512);
        DeserializationError err = deserializeJson(doc, f);
        f.close();
        if (err) {
            return false;
        }

        ctx.lastRelayOn = doc["lastRelayOn"] | false;
        ctx.totalWh = doc["totalWh"] | 0.0;
    }

    return true;
}

bool ConfigManager::saveState(const AppContext& ctx) {
    {
        DynamicJsonDocument doc(512);
        doc["lastRelayOn"] = ctx.lastRelayOn;
        doc["totalWh"] = ctx.totalWh;

        File tmp = LittleFS.open("/state.tmp", "w");
        if (!tmp) {
            return false;
        }
        serializeJson(doc, tmp);
        tmp.close();
    }

    LittleFS.remove("/state.json");
    return LittleFS.rename("/state.tmp", "/state.json");
}

bool ConfigManager::saveRuntimePersist(bool relayOn, double totalWh) {
    bool currentRelayOn = false;
    double currentTotalWh = 0.0;

    File f = LittleFS.open("/state.json", "r");
    if (f) {
        {
            DynamicJsonDocument doc(512);
            DeserializationError err = deserializeJson(doc, f);
            if (!err) {
                currentRelayOn = doc["lastRelayOn"] | false;
                currentTotalWh = doc["totalWh"] | 0.0;
            }
        }
        f.close();
    }

    bool changed = (currentRelayOn != relayOn) || ((totalWh - currentTotalWh) > 1.0);
    if (!changed) {
        return true;
    }

    AppContext tmpCtx;
    tmpCtx.lastRelayOn = relayOn;
    tmpCtx.totalWh = totalWh;
    return saveState(tmpCtx);
}

bool ConfigManager::exportConfigJson(Print& out, bool maskPasswords) {
    if (s_ctx == nullptr) {
        return false;
    }

    const AppConfig& cfg = s_ctx->config;

    {
        DynamicJsonDocument doc(3584);
        if (maskPasswords) {
            doc["apPass"] = "****";
        } else {
            doc["apPass"] = cfg.apPass;
        }
        doc["deviceName"] = cfg.deviceName;
        doc["tzString"] = cfg.tzString;
        doc["ntpServer1"] = cfg.ntpServer1;
        doc["ntpServer2"] = cfg.ntpServer2;
        doc["ntpSyncIntervalMin"] = cfg.ntpSyncIntervalMin;
        doc["relayActiveLow"] = cfg.relayActiveLow;
        doc["powerRestoreMode"] = cfg.powerRestoreMode;
        doc["minSwitchSec"] = cfg.minSwitchSec;
        doc["ratedPowerWatts"] = cfg.ratedPowerWatts;
        doc["maxSafeTempC"] = cfg.maxSafeTempC;
        doc["dhtType"] = cfg.dhtType;
        doc["voltCalibFactor"] = cfg.voltCalibFactor;
        doc["voltMinV"] = cfg.voltMinV;
        doc["voltMaxV"] = cfg.voltMaxV;
        doc["voltProtectEnabled"] = cfg.voltProtectEnabled;
        doc["targetTempC"] = cfg.targetTempC;
        doc["hysteresisC"] = cfg.hysteresisC;
        doc["safetyMarginPct"] = cfg.safetyMarginPct;
        doc["mqttPort"] = cfg.mqttPort;
        doc["mqttPrefix"] = cfg.mqttPrefix;
        doc["oledEnabled"] = cfg.oledEnabled;
        doc["oledAddr"] = cfg.oledAddr;
        doc["oledTimeoutSec"] = cfg.oledTimeoutSec;
        doc["oledAutoRotate"] = cfg.oledAutoRotate;
        doc["dhtEnabled"] = cfg.dhtEnabled;
        doc["tempOffsetC"] = cfg.tempOffsetC;
        doc["humOffset"] = cfg.humOffset;
        doc["thermostatEnabled"] = cfg.thermostatEnabled;
        doc["schedulesEnabled"] = cfg.schedulesEnabled;
        doc["mqttEnabled"] = cfg.mqttEnabled;
        doc["mqttServer"] = cfg.mqttServer;
        doc["tgEnabled"] = cfg.tgEnabled;
        doc["tgToken"] = cfg.tgToken;
        doc["tgChatId"] = cfg.tgChatId;
        doc["wifiSsid"] = cfg.wifiSsid;
        doc["wifiPass"] = cfg.wifiPass;

        JsonArray sched = doc.createNestedArray("schedules");
        for (int i = 0; i < 8; i++) {
            JsonObject se = sched.createNestedObject();
            se["startMin"] = cfg.schedules[i].startMin;
            se["endMin"] = cfg.schedules[i].endMin;
        }

        serializeJson(doc, out);
    }

    return true;
}

bool ConfigManager::importConfigJson(const char* rawJson, AppConfig& cfg) {
    if (rawJson == nullptr) {
        return false;
    }

    {
        DynamicJsonDocument doc(3584);
        DeserializationError err = deserializeJson(doc, rawJson);
        if (err) {
            Serial.print(F("[CFG] Import JSON error: "));
            Serial.println(err.c_str());
            return false;
        }

        strlcpy(cfg.apPass, doc["apPass"] | "12345678", sizeof(cfg.apPass));
        strlcpy(cfg.deviceName, doc["deviceName"] | "smart-socket", sizeof(cfg.deviceName));
        strlcpy(cfg.tzString, doc["tzString"] | "EET-2EEST,M3.5.0/3,M10.5.0/4", sizeof(cfg.tzString));
        strlcpy(cfg.ntpServer1, doc["ntpServer1"] | "pool.ntp.org", sizeof(cfg.ntpServer1));
        strlcpy(cfg.ntpServer2, doc["ntpServer2"] | "time.google.com", sizeof(cfg.ntpServer2));
        cfg.ntpSyncIntervalMin = clampi(doc["ntpSyncIntervalMin"] | 60, 1, 1440);
        cfg.relayActiveLow = doc["relayActiveLow"] | false;
        cfg.powerRestoreMode = doc["powerRestoreMode"] | 0;
        cfg.minSwitchSec = clampi(doc["minSwitchSec"] | 30, 0, 3600);
        cfg.ratedPowerWatts = doc["ratedPowerWatts"] | 1000;
        cfg.maxSafeTempC = clampf(doc["maxSafeTempC"] | 32.0f, 5.0f, 80.0f);
        cfg.dhtType = doc["dhtType"] | 11;
        cfg.voltCalibFactor = doc["voltCalibFactor"] | 118.0f;
        cfg.voltMinV = doc["voltMinV"] | 185.0f;
        cfg.voltMaxV = doc["voltMaxV"] | 250.0f;
        cfg.voltProtectEnabled = doc["voltProtectEnabled"] | true;
        cfg.targetTempC = doc["targetTempC"] | 22.0f;
        cfg.hysteresisC = clampf(doc["hysteresisC"] | 0.5f, 0.1f, 5.0f);
        cfg.safetyMarginPct = doc["safetyMarginPct"] | 15;
        cfg.mqttPort = doc["mqttPort"] | 1883;
        strlcpy(cfg.mqttPrefix, doc["mqttPrefix"] | "smart_socket", sizeof(cfg.mqttPrefix));
        cfg.oledEnabled = doc["oledEnabled"] | true;
        cfg.oledAddr = doc["oledAddr"] | DEFAULT_OLED_ADDR;
        cfg.oledTimeoutSec = doc["oledTimeoutSec"] | 60;
        cfg.oledAutoRotate = doc["oledAutoRotate"] | true;
        cfg.dhtEnabled = doc["dhtEnabled"] | true;
        cfg.tempOffsetC = doc["tempOffsetC"] | 0.0f;
        cfg.humOffset = doc["humOffset"] | 0.0f;
        cfg.thermostatEnabled = doc["thermostatEnabled"] | false;
        cfg.schedulesEnabled = doc["schedulesEnabled"] | false;
        cfg.mqttEnabled = doc["mqttEnabled"] | false;
        strlcpy(cfg.mqttServer, doc["mqttServer"] | "", sizeof(cfg.mqttServer));
        cfg.tgEnabled = doc["tgEnabled"] | false;
        strlcpy(cfg.tgToken, doc["tgToken"] | "", sizeof(cfg.tgToken));
        strlcpy(cfg.tgChatId, doc["tgChatId"] | "", sizeof(cfg.tgChatId));
        strlcpy(cfg.wifiSsid, doc["wifiSsid"] | "", sizeof(cfg.wifiSsid));
        strlcpy(cfg.wifiPass, doc["wifiPass"] | "", sizeof(cfg.wifiPass));

        if (doc["schedules"].is<JsonArray>()) {
            JsonArray sched = doc["schedules"].as<JsonArray>();
            for (int i = 0; i < 8 && i < (int)sched.size(); i++) {
                cfg.schedules[i].startMin = clampi(sched[i]["startMin"] | 0, 0, 1439);
                cfg.schedules[i].endMin   = clampi(sched[i]["endMin"]   | 0, 0, 1439);
            }
        }
    }

    return true;
}

// ============================================================
// 14B-1.4: loadAutomation / saveAutomation
// ============================================================

bool ConfigManager::loadAutomation(std::vector<RelayChannel>& relays, std::vector<InputChannel>& inputs, std::vector<RelayRule>& rules) {
    File f = LittleFS.open("/automation.json", "r");
    if (!f) {
        // Файл відсутній — створюємо дефолтний Relay[0]
        relays.clear();
        RelayChannel r0;
        memset(&r0, 0, sizeof(r0));
        r0.id = 0;
        strlcpy(r0.name, "Основна розетка", sizeof(r0.name));
        r0.gpioPin = PIN_RELAY;
        r0.activeLow = false;
        r0.enabled = true;
        r0.useThermostat = true;
        r0.useTimer = true;
        r0.useSchedule = true;
        r0.useOptimalStart = true;
        r0.useVoltProtect = true;
        r0.minSwitchSec = 30;
        r0.ratedPowerWatts = 1000;
        relays.push_back(r0);
        return saveAutomation(relays, inputs, rules);
    }

    size_t size = f.size();
    if (size == 0 || size > 8192) {
        f.close();
        return false;
    }

    char buf[4096];
    size_t n = f.readBytes(buf, sizeof(buf) - 1);
    buf[n] = '\0';
    f.close();

    {
        DynamicJsonDocument doc(4096);
        DeserializationError err = deserializeJson(doc, buf);
        if (err) {
            Serial.print(F("[CFG] Automation JSON error: "));
            Serial.println(err.c_str());
            return false;
        }

        // Relays
        relays.clear();
        if (doc["relays"].is<JsonArray>()) {
            JsonArray arr = doc["relays"].as<JsonArray>();
            for (JsonObject obj : arr) {
                RelayChannel r;
                memset(&r, 0, sizeof(r));
                r.id = obj["id"] | 0;
                strlcpy(r.name, obj["name"] | "Relay", sizeof(r.name));
                r.gpioPin = obj["gpioPin"] | -1;
                r.activeLow = obj["activeLow"] | false;
                r.enabled = obj["enabled"] | true;
                r.useThermostat = obj["useThermostat"] | true;
                r.useTimer = obj["useTimer"] | true;
                r.useSchedule = obj["useSchedule"] | true;
                r.useOptimalStart = obj["useOptimalStart"] | true;
                r.useVoltProtect = obj["useVoltProtect"] | true;
                r.minSwitchSec = obj["minSwitchSec"] | 30;
                r.ratedPowerWatts = obj["ratedPowerWatts"] | 1000;
                relays.push_back(r);
            }
        }

        // Якщо relays порожній — створюємо дефолтний
        if (relays.empty()) {
            RelayChannel r0;
            memset(&r0, 0, sizeof(r0));
            r0.id = 0;
            strlcpy(r0.name, "Основна розетка", sizeof(r0.name));
            r0.gpioPin = PIN_RELAY;
            r0.activeLow = false;
            r0.enabled = true;
            r0.useThermostat = true;
            r0.useTimer = true;
            r0.useSchedule = true;
            r0.useOptimalStart = true;
            r0.useVoltProtect = true;
            r0.minSwitchSec = 30;
            r0.ratedPowerWatts = 1000;
            relays.push_back(r0);
        }

        // Inputs
        inputs.clear();
        if (doc["inputs"].is<JsonArray>()) {
            JsonArray arr = doc["inputs"].as<JsonArray>();
            for (JsonObject obj : arr) {
                InputChannel in;
                memset(&in, 0, sizeof(in));
                in.id = obj["id"] | 0;
                strlcpy(in.name, obj["name"] | "Input", sizeof(in.name));
                in.gpioPin = obj["gpioPin"] | -1;
                in.enabled = obj["enabled"] | true;
                in.pullup = obj["pullup"] | true;
                in.invert = obj["invert"] | false;
                in.mode = (InputMode)(obj["mode"] | 0);
                in.debounceMs = obj["debounceMs"] | 50;
                in.scale = obj["scale"] | 1.0f;
                in.offset = obj["offset"] | 0.0f;
                inputs.push_back(in);
            }
        }

        // Rules
        rules.clear();
        if (doc["rules"].is<JsonArray>()) {
            JsonArray arr = doc["rules"].as<JsonArray>();
            for (JsonObject obj : arr) {
                RelayRule rule;
                memset(&rule, 0, sizeof(rule));
                rule.id = obj["id"] | 0;
                strlcpy(rule.name, obj["name"] | "Rule", sizeof(rule.name));
                rule.enabled = obj["enabled"] | true;
                rule.targetRelayId = obj["targetRelayId"] | 0;
                rule.priority = obj["priority"] | 50;
                rule.src1Type = (RuleSourceType)(obj["src1Type"] | 0);
                rule.src1Index = obj["src1Index"] | 0;
                rule.op1 = (RuleOp)(obj["op1"] | 0);
                rule.val1 = obj["val1"] | 0.0f;
                rule.val1High = obj["val1High"] | 0.0f;
                rule.hysteresis1 = obj["hysteresis1"] | 0.0f;
                rule.hasSecondCond = obj["hasSecondCond"] | false;
                rule.combineAnd = obj["combineAnd"] | true;
                rule.src2Type = (RuleSourceType)(obj["src2Type"] | 0);
                rule.src2Index = obj["src2Index"] | 0;
                rule.op2 = (RuleOp)(obj["op2"] | 0);
                rule.val2 = obj["val2"] | 0.0f;
                rule.val2High = obj["val2High"] | 0.0f;
                rule.actionOnMatch = (RelayAction)(obj["actionOnMatch"] | 0);
                rule.toggleTargetOnEdge = obj["toggleTargetOnEdge"] | false;
                rule.actionOnElse = (RuleElseAction)(obj["actionOnElse"] | 0);
                rules.push_back(rule);
            }
        }
    }

    return true;
}

bool ConfigManager::saveAutomation(const std::vector<RelayChannel>& relays, const std::vector<InputChannel>& inputs, const std::vector<RelayRule>& rules) {
    {
        DynamicJsonDocument doc(4096);

        JsonArray rArr = doc.createNestedArray("relays");
        for (const auto& r : relays) {
            JsonObject obj = rArr.createNestedObject();
            obj["id"] = r.id;
            obj["name"] = r.name;
            obj["gpioPin"] = r.gpioPin;
            obj["activeLow"] = r.activeLow;
            obj["enabled"] = r.enabled;
            obj["useThermostat"] = r.useThermostat;
            obj["useTimer"] = r.useTimer;
            obj["useSchedule"] = r.useSchedule;
            obj["useOptimalStart"] = r.useOptimalStart;
            obj["useVoltProtect"] = r.useVoltProtect;
            obj["minSwitchSec"] = r.minSwitchSec;
            obj["ratedPowerWatts"] = r.ratedPowerWatts;
        }

        JsonArray iArr = doc.createNestedArray("inputs");
        for (const auto& in : inputs) {
            JsonObject obj = iArr.createNestedObject();
            obj["id"] = in.id;
            obj["name"] = in.name;
            obj["gpioPin"] = in.gpioPin;
            obj["enabled"] = in.enabled;
            obj["pullup"] = in.pullup;
            obj["invert"] = in.invert;
            obj["mode"] = (int)in.mode;
            obj["debounceMs"] = in.debounceMs;
            obj["scale"] = in.scale;
            obj["offset"] = in.offset;
        }

        JsonArray ruleArr = doc.createNestedArray("rules");
        for (const auto& rule : rules) {
            JsonObject obj = ruleArr.createNestedObject();
            obj["id"] = rule.id;
            obj["name"] = rule.name;
            obj["enabled"] = rule.enabled;
            obj["targetRelayId"] = rule.targetRelayId;
            obj["priority"] = rule.priority;
            obj["src1Type"] = (int)rule.src1Type;
            obj["src1Index"] = rule.src1Index;
            obj["op1"] = (int)rule.op1;
            obj["val1"] = rule.val1;
            obj["val1High"] = rule.val1High;
            obj["hysteresis1"] = rule.hysteresis1;
            obj["hasSecondCond"] = rule.hasSecondCond;
            obj["combineAnd"] = rule.combineAnd;
            obj["src2Type"] = (int)rule.src2Type;
            obj["src2Index"] = rule.src2Index;
            obj["op2"] = (int)rule.op2;
            obj["val2"] = rule.val2;
            obj["val2High"] = rule.val2High;
            obj["actionOnMatch"] = (int)rule.actionOnMatch;
            obj["toggleTargetOnEdge"] = rule.toggleTargetOnEdge;
            obj["actionOnElse"] = (int)rule.actionOnElse;
        }

        File tmp = LittleFS.open("/automation.tmp", "w");
        if (!tmp) {
            Serial.println(F("[CFG] Cannot open /automation.tmp"));
            return false;
        }
        serializeJson(doc, tmp);
        tmp.close();
    }

    LittleFS.remove("/automation.json");
    return LittleFS.rename("/automation.tmp", "/automation.json");
}
