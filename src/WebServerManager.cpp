#include "WebServerManager.h"
#include "ConfigManager.h"
#include "SensorsManager.h"
#include "IOControls.h"
#include "NetworkManager.h"

WebServerManager::WebServerManager() {}

WebServerManager::~WebServerManager() {
    delete _httpUpdater;
    delete _server;
}

void WebServerManager::begin(AppContext& ctx, SensorsManager& sens, SensorReadings& rd,
                             IOControls& ioCtrl, RuntimeStatus& rt, NetworkManager& netM,
                             HistoryLogger& hist)
{
    _ctx = &ctx;
    _sens = &sens;
    _rd = &rd;
    _io = &ioCtrl;
    _rt = &rt;
    _net = &netM;
    _hist = &hist;

    // OTA оновлення
    _server = new PlatWebServer(80);
    _httpUpdater = new PlatUpdateServer();
    _httpUpdater->setup(_server, "/update");

    // Статичні файли з LittleFS
    _server->on("/", [this]() { serveStaticFile("/", "/index.html", "text/html"); });
    _server->on("/style.css", [this]() { serveStaticFile("/style.css", "/style.css", "text/css"); });
    _server->on("/app.js", [this]() { serveStaticFile("/app.js", "/app.js", "application/javascript"); });

    // --- REST API ---

    _server->on("/api/status", HTTP_GET, [this]() { handleStatus(); });
    _server->on("/api/history", HTTP_GET, [this]() { handleHistory(); });
    _server->on("/api/relay", HTTP_POST, [this]() { handleRelayPost(); });
    _server->on("/api/timer", HTTP_POST, [this]() { handleTimerPost(); });
    _server->on("/api/settings", HTTP_GET, [this]() { handleSettingsGet(); });
    _server->on("/api/settings", HTTP_POST, [this]() { handleSettingsPost(); });
    _server->on("/api/time/sync", HTTP_POST, [this]() { handleTimeSync(); });
    _server->on("/api/calibrate/start", HTTP_POST, [this]() { handleCalibStart(); });
    _server->on("/api/calibrate/stop", HTTP_POST, [this]() { handleCalibStop(); });
    _server->on("/api/voltage/calibrate", HTTP_POST, [this]() { handleVoltageCalib(); });
    _server->on("/api/export/csv", HTTP_GET, [this]() { handleExportCsv(); });
    _server->on("/api/backup", HTTP_GET, [this]() { handleBackup(); });
    _server->on("/api/restore", HTTP_POST, [this]() { handleRestore(); });
    _server->on("/api/reboot", HTTP_POST, [this]() { handleReboot(); });

    // 14B-2: Динамічні канали
    _server->on("/api/pins", HTTP_GET, [this]() { handlePins(); });
    _server->on("/api/automation", HTTP_GET, [this]() { handleAutomation(); });
    _server->on("/api/relays", HTTP_POST, [this]() { handleRelaysPost(); });
    _server->on("/api/inputs", HTTP_POST, [this]() { handleInputsPost(); });
    _server->on("/api/rules", HTTP_POST, [this]() { handleRulesPost(); });

    // Captive portal + 404
    _server->onNotFound([this]() { handleNotFound(); });

    _server->begin();
    Serial.println(F("[WEB] HTTP server started on port 80"));
}

void WebServerManager::handleClient() {
    _server->handleClient();

    // Відкладене перезавантаження (500 мс після відповіді)
    if (_rebootPending && (millis() - _rebootMs >= 500)) {
        ESP.restart();
    }
}

bool WebServerManager::readBody(char* outBuf, size_t outSize) {
    if (_server->method() != HTTP_POST) return false;
    String body = _server->arg("plain");
    size_t len = body.length();
    if (len >= outSize) len = outSize - 1;
    memcpy(outBuf, body.c_str(), len);
    outBuf[len] = '\0';
    return len > 0;
}

void WebServerManager::sendError(int code, const char* msg) {
    _server->send(code, "application/json", msg);
}

void WebServerManager::serveStaticFile(const char* uri, const char* path, const char* contentType) {
    (void)uri;
    if (LittleFS.exists(path)) {
        File f = LittleFS.open(path, "r");
        if (f) {
            _server->streamFile(f, contentType);
            f.close();
        } else {
            _server->send(500, "text/plain", "FS read error");
        }
    } else {
        _server->send(404, "text/plain", "File not found");
    }
}

void WebServerManager::handleNotFound() {
    if (_rt->apModeActive) {
        _server->sendHeader("Location", "http://192.168.4.1/");
        _server->send(302, "text/plain", "");
        return;
    }
    _server->send(404, "text/plain", "Not found");
}

// ============================================================================
// GET /api/status
// ============================================================================
extern TimerConfig g_timerCfg;
extern ScheduleSlot g_scheduleSlots[8];

static void calculateNextSwitch(const RelayChannel& relay, const AppConfig& cfg,
                                uint32_t currentEpoch, uint32_t& nextEpoch,
                                bool& nextOn) {
    nextEpoch = 0;
    nextOn = relay.isOn;
    if (relay.id != 0 || currentEpoch < 1600000000UL) return;

    auto consider = [&](uint32_t candidate, bool state) {
        if (candidate > currentEpoch && (nextEpoch == 0 || candidate < nextEpoch)) {
            nextEpoch = candidate;
            nextOn = state;
        }
    };

    if (relay.useTimer && g_timerCfg.enabled) {
        if (g_timerCfg.isCountdown && g_timerCfg.remainingSec > 0) {
            consider(currentEpoch + g_timerCfg.remainingSec, !g_timerCfg.targetOn);
        } else if (g_timerCfg.cyclic) {
            uint32_t phaseSec = (uint32_t)(g_timerCfg.currentPhaseOn
                                ? g_timerCfg.onMin : g_timerCfg.offMin) * 60UL;
            uint32_t remaining = (phaseSec > g_timerCfg.phaseElapsedSec)
                               ? phaseSec - g_timerCfg.phaseElapsedSec : 0;
            consider(currentEpoch + remaining, !g_timerCfg.currentPhaseOn);
        }
    }

    if (!relay.useSchedule || !cfg.schedulesEnabled) return;
    time_t now = (time_t)currentEpoch;
    struct tm nowTm;
    if (localtime_r(&now, &nowTm) == nullptr) return;
    nowTm.tm_hour = 0;
    nowTm.tm_min = 0;
    nowTm.tm_sec = 0;
    time_t midnight = mktime(&nowTm);

    for (uint8_t day = 0; day < 8; day++) {
        time_t dayStart = midnight + (time_t)day * 86400;
        for (uint8_t i = 0; i < 8; i++) {
            const ScheduleSlot& slot = g_scheduleSlots[i];
            if (!slot.enabled || slot.startMin == slot.endMin) continue;
            time_t start = dayStart + (time_t)slot.startMin * 60;
            time_t end = dayStart + (time_t)slot.endMin * 60;
            if (slot.endMin < slot.startMin) end += 86400;

            struct tm startTm;
            if (localtime_r(&start, &startTm) != nullptr &&
                (slot.daysMask & (1 << startTm.tm_wday)) != 0) {
                consider((uint32_t)start, true);
            }
            consider((uint32_t)end, false);
        }
    }
}

void WebServerManager::handleStatus() {
    {
        DynamicJsonDocument doc(4096);

        doc["tempC"] = _rd->tempC;
        doc["humidity"] = _rd->humidity;
        doc["dhtValid"] = _rd->dhtValid;
        doc["voltageV"] = _rd->voltageV;
        doc["voltageAlert"] = _rd->voltageAlert;
        doc["relayOn"] = _rt->relayOn;
        doc["relayReason"] = _rt->advisorNote;
        doc["effectiveTargetTempC"] = _rt->effectiveTargetTempC;
        doc["calibPhase"] = (int)_rt->calibPhase;
        doc["calibElapsedMin"] = _rt->calibElapsedMin;
        doc["wifiConnected"] = _rt->wifiConnected;
        doc["apModeActive"] = _rt->apModeActive;
        doc["ipStr"] = _rt->ipStr;
        doc["rssi"] = _rt->rssi;
        doc["timeSynced"] = _rt->timeSynced;
        doc["currentEpoch"] = _rt->currentEpoch;
        doc["lastNtpSyncEpoch"] = _rt->lastNtpSyncEpoch;
        doc["tzString"] = _ctx->config.tzString;
        doc["totalWh"] = _ctx->totalWh;
        doc["freeHeap"] = (int)ESP.getFreeHeap();
        doc["minFreeHeap"] = (int)ESP.getFreeHeap();
        doc["manualOverrideActive"] = _rt->manualOverrideActive;
        doc["manualOverrideOn"] = _rt->manualOverrideOn;
        doc["thermostatEnabled"] = _ctx->config.thermostatEnabled;
        doc["schedulesEnabled"] = _ctx->config.schedulesEnabled;
        doc["dhtEnabled"] = _ctx->config.dhtEnabled;
        doc["timerEnabled"] = g_timerCfg.enabled;
        doc["timerRemainingSec"] = g_timerCfg.isCountdown ? g_timerCfg.remainingSec : 0;
        doc["timerCyclic"] = g_timerCfg.cyclic;
        doc["timerPhaseOn"] = g_timerCfg.currentPhaseOn;

        // Relay timeline data for graphs
        JsonArray relayTimeline = doc.createNestedArray("relayTimeline");
        extern std::vector<RelayChannel> g_relays;
        for (const auto& r : g_relays) {
            if (!r.enabled) continue;
            JsonObject rt = relayTimeline.createNestedObject();
            rt["id"] = r.id;
            rt["name"] = r.name;
            rt["isOn"] = r.isOn;
            rt["reason"] = r.reason;
            rt["totalWh"] = r.totalWh;
            rt["onSecondsToday"] = r.onSecondsToday;
            rt["lastSwitchMs"] = r.lastSwitchMs;
            rt["minSwitchSec"] = r.minSwitchSec;
            rt["ratedPowerWatts"] = r.ratedPowerWatts;
            uint32_t nextEpoch = 0;
            bool nextOn = r.isOn;
            calculateNextSwitch(r, _ctx->config, _rt->currentEpoch, nextEpoch, nextOn);
            rt["nextSwitchEpoch"] = nextEpoch;
            rt["nextSwitchOn"] = nextOn;
        }

        String response;
        serializeJson(doc, response);
        _server->send(200, "application/json", response);
    }
}

// ============================================================================
// GET /api/history
// ============================================================================
void WebServerManager::handleHistory() {
    _server->setContentLength(CONTENT_LENGTH_UNKNOWN);
    _server->send(200, "application/json");

    _server->sendContent("{");

    // Історія (потоково з HistoryLogger)
    _server->sendContent("\"history\":");
    WiFiClient client = _server->client();
    _hist->streamJson(client);

    // Точки калібрування — валідний JSON масив [elapsedMin,tempC]
    _server->sendContent(",\"calibPoints\":[");
    const ThermalModel& tm = _ctx->thermal;
    for (uint8_t i = 0; i < tm.pointCount; i++) {
        if (i > 0) _server->sendContent(",");
        char buf[64];
        snprintf(buf, sizeof(buf), "[%lu,%.2f]",
                 (unsigned long)tm.points[i].elapsedMin, tm.points[i].tempC);
        _server->sendContent(buf);
    }
    _server->sendContent("]");

    // Relay history (on/off events)
    _server->sendContent(",\"relayEvents\":[");
    _hist->streamRelayEvents(client);
    _server->sendContent("]");

    _server->sendContent("}");
}

// ============================================================================
// POST /api/relay
// ============================================================================
void WebServerManager::handleRelayPost() {
    char body[256];
    if (!readBody(body, sizeof(body))) {
        sendError(400, "{\"error\":\"no body\"}");
        return;
    }

    {
        DynamicJsonDocument doc(256);
        DeserializationError err = deserializeJson(doc, body);
        if (err) {
            sendError(400, "{\"error\":\"invalid json\"}");
            return;
        }

        const char* mode = doc["mode"] | "";
        if (strcmp(mode, "on") == 0) {
            _rt->manualOverrideActive = true;
            _rt->manualOverrideOn = true;
        } else if (strcmp(mode, "off") == 0) {
            _rt->manualOverrideActive = true;
            _rt->manualOverrideOn = false;
        } else if (strcmp(mode, "auto") == 0) {
            _rt->manualOverrideActive = false;
        } else {
            sendError(400, "{\"error\":\"bad mode\"}");
            return;
        }

        _server->send(200, "application/json", "{\"ok\":true}");
    }
}

// ============================================================================
// POST /api/timer
// ============================================================================
void WebServerManager::handleTimerPost() {
    char body[256];
    if (!readBody(body, sizeof(body))) {
        sendError(400, "{\"error\":\"no body\"}");
        return;
    }

    {
        DynamicJsonDocument doc(256);
        DeserializationError err = deserializeJson(doc, body);
        if (err) {
            sendError(400, "{\"error\":\"invalid json\"}");
            return;
        }

        const char* mode = doc["mode"] | "";
        if (strcmp(mode, "stop") == 0) {
            g_timerCfg.enabled = false;
            g_timerCfg.remainingSec = 0;
            g_timerCfg.phaseElapsedSec = 0;
            _server->send(200, "application/json", "{\"ok\":true}");
            return;
        }

        if (strcmp(mode, "countdown") == 0) {
            uint32_t remaining = doc["remainingSec"] | 0;
            if (remaining == 0 || remaining > 604800UL) {
                sendError(400, "{\"error\":\"remainingSec must be 1..604800\"}");
                return;
            }
            memset(&g_timerCfg, 0, sizeof(g_timerCfg));
            g_timerCfg.enabled = true;
            g_timerCfg.isCountdown = true;
            g_timerCfg.remainingSec = remaining;
            g_timerCfg.targetOn = doc["targetOn"] | true;
            _server->send(200, "application/json", "{\"ok\":true,\"mode\":\"countdown\"}");
        } else if (strcmp(mode, "cyclic") == 0) {
            uint16_t onMin = doc["onMin"] | 0;
            uint16_t offMin = doc["offMin"] | 0;
            if (onMin == 0 || offMin == 0) {
                sendError(400, "{\"error\":\"onMin and offMin must be positive\"}");
                return;
            }
            memset(&g_timerCfg, 0, sizeof(g_timerCfg));
            g_timerCfg.enabled = true;
            g_timerCfg.cyclic = true;
            g_timerCfg.onMin = onMin;
            g_timerCfg.offMin = offMin;
            g_timerCfg.currentPhaseOn = doc["startOn"] | true;
            _server->send(200, "application/json", "{\"ok\":true,\"mode\":\"cyclic\"}");
        } else {
            sendError(400, "{\"error\":\"bad mode\"}");
        }
    }
}

// ============================================================================
// GET /api/settings
// ============================================================================
void WebServerManager::handleSettingsGet() {
    sendJsonMasked(_ctx->config);
}

void WebServerManager::sendJsonMasked(const AppConfig& cfg) {
    {
        DynamicJsonDocument doc(3584);
        doc["apPass"] = "***";
        doc["wifiSsid"] = cfg.wifiSsid;
        doc["wifiPass"] = "***";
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
        doc["dhtEnabled"] = cfg.dhtEnabled;
        doc["tempOffsetC"] = cfg.tempOffsetC;
        doc["humOffset"] = cfg.humOffset;
        doc["voltCalibFactor"] = cfg.voltCalibFactor;
        doc["voltMinV"] = cfg.voltMinV;
        doc["voltMaxV"] = cfg.voltMaxV;
        doc["voltProtectEnabled"] = cfg.voltProtectEnabled;
        doc["targetTempC"] = cfg.targetTempC;
        doc["hysteresisC"] = cfg.hysteresisC;
        doc["thermostatEnabled"] = cfg.thermostatEnabled;
        doc["schedulesEnabled"] = cfg.schedulesEnabled;
        doc["mqttEnabled"] = cfg.mqttEnabled;
        doc["mqttServer"] = cfg.mqttServer;
        doc["mqttPort"] = cfg.mqttPort;
        doc["mqttPrefix"] = cfg.mqttPrefix;
        doc["tgEnabled"] = cfg.tgEnabled;
        doc["tgToken"] = "***";
        doc["tgChatId"] = cfg.tgChatId;
        doc["tgUserIds"] = cfg.tgUserIds;
        doc["oledEnabled"] = cfg.oledEnabled;
        doc["oledAddr"] = cfg.oledAddr;
        doc["oledTimeoutSec"] = cfg.oledTimeoutSec;
        doc["oledAutoRotate"] = cfg.oledAutoRotate;

        JsonArray sched = doc.createNestedArray("schedules");
        for (int i = 0; i < 8; i++) {
            JsonObject se = sched.createNestedObject();
            se["startMin"] = cfg.schedules[i].startMin;
            se["endMin"] = cfg.schedules[i].endMin;
        }

        String response;
        serializeJson(doc, response);
        _server->send(200, "application/json", response);
    }
}

// ============================================================================
// POST /api/settings
// ============================================================================
void WebServerManager::handleSettingsPost() {
    char body[2048];
    if (!readBody(body, sizeof(body))) {
        sendError(400, "{\"error\":\"no body\"}");
        return;
    }

    AppConfig newCfg = _ctx->config;

    {
        DynamicJsonDocument doc(3584);
        DeserializationError err = deserializeJson(doc, body);
        if (err) {
            sendError(400, "{\"error\":\"invalid json\"}");
            return;
        }

        // Паролі оновлюються лише якщо не "***" і не порожні
        if (doc.containsKey("apPass")) {
            const char* v = doc["apPass"] | "";
            if (strlen(v) > 0 && strcmp(v, "***") != 0) {
                strlcpy(newCfg.apPass, v, sizeof(newCfg.apPass));
            }
        }
        if (doc.containsKey("wifiSsid")) {
            strlcpy(newCfg.wifiSsid, doc["wifiSsid"] | "", sizeof(newCfg.wifiSsid));
        }
        if (doc.containsKey("wifiPass")) {
            const char* v = doc["wifiPass"] | "";
            if (strlen(v) > 0 && strcmp(v, "***") != 0) {
                strlcpy(newCfg.wifiPass, v, sizeof(newCfg.wifiPass));
            }
        }
        if (doc.containsKey("deviceName")) {
            strlcpy(newCfg.deviceName, doc["deviceName"] | "", sizeof(newCfg.deviceName));
        }
        if (doc.containsKey("tzString")) {
            strlcpy(newCfg.tzString, doc["tzString"] | "", sizeof(newCfg.tzString));
        }
        if (doc.containsKey("ntpServer1")) {
            strlcpy(newCfg.ntpServer1, doc["ntpServer1"] | "", sizeof(newCfg.ntpServer1));
        }
        if (doc.containsKey("ntpServer2")) {
            strlcpy(newCfg.ntpServer2, doc["ntpServer2"] | "", sizeof(newCfg.ntpServer2));
        }
        if (doc.containsKey("ntpSyncIntervalMin")) {
            newCfg.ntpSyncIntervalMin = doc["ntpSyncIntervalMin"] | 60;
        }
        if (doc.containsKey("relayActiveLow")) {
            newCfg.relayActiveLow = doc["relayActiveLow"] | false;
        }
        if (doc.containsKey("powerRestoreMode")) {
            newCfg.powerRestoreMode = doc["powerRestoreMode"] | 0;
        }
        if (doc.containsKey("minSwitchSec")) {
            newCfg.minSwitchSec = doc["minSwitchSec"] | 30;
        }
        if (doc.containsKey("ratedPowerWatts")) {
            newCfg.ratedPowerWatts = doc["ratedPowerWatts"] | 1000;
        }
        if (doc.containsKey("maxSafeTempC")) {
            newCfg.maxSafeTempC = doc["maxSafeTempC"] | 32.0f;
        }
        if (doc.containsKey("dhtType")) {
            newCfg.dhtType = doc["dhtType"] | 11;
        }
        if (doc.containsKey("tempOffsetC")) {
            newCfg.tempOffsetC = doc["tempOffsetC"] | 0.0f;
        }
        if (doc.containsKey("humOffset")) {
            newCfg.humOffset = doc["humOffset"] | 0.0f;
        }
        if (doc.containsKey("voltCalibFactor")) {
            newCfg.voltCalibFactor = doc["voltCalibFactor"] | 118.0f;
        }
        if (doc.containsKey("voltMinV")) {
            newCfg.voltMinV = doc["voltMinV"] | 185.0f;
        }
        if (doc.containsKey("voltMaxV")) {
            newCfg.voltMaxV = doc["voltMaxV"] | 250.0f;
        }
        if (doc.containsKey("voltProtectEnabled")) {
            newCfg.voltProtectEnabled = doc["voltProtectEnabled"] | true;
        }
        if (doc.containsKey("targetTempC")) {
            newCfg.targetTempC = doc["targetTempC"] | 22.0f;
        }
        if (doc.containsKey("hysteresisC")) {
            newCfg.hysteresisC = doc["hysteresisC"] | 0.5f;
        }
        if (doc.containsKey("safetyMarginPct")) {
            newCfg.safetyMarginPct = doc["safetyMarginPct"] | 15;
        }
        if (doc.containsKey("thermostatEnabled")) {
            newCfg.thermostatEnabled = doc["thermostatEnabled"] | false;
        }
        if (doc.containsKey("schedulesEnabled")) {
            newCfg.schedulesEnabled = doc["schedulesEnabled"] | false;
        }
        if (doc.containsKey("mqttEnabled")) {
            newCfg.mqttEnabled = doc["mqttEnabled"] | false;
        }
        if (doc.containsKey("mqttServer")) {
            strlcpy(newCfg.mqttServer, doc["mqttServer"] | "", sizeof(newCfg.mqttServer));
        }
        if (doc.containsKey("mqttPort")) {
            newCfg.mqttPort = doc["mqttPort"] | 1883;
        }
        if (doc.containsKey("mqttPrefix")) {
            strlcpy(newCfg.mqttPrefix, doc["mqttPrefix"] | "", sizeof(newCfg.mqttPrefix));
        }
        if (doc.containsKey("tgEnabled")) {
            newCfg.tgEnabled = doc["tgEnabled"] | false;
        }
        if (doc.containsKey("tgToken")) {
            const char* v = doc["tgToken"] | "";
            if (strlen(v) > 0 && strcmp(v, "***") != 0) {
                strlcpy(newCfg.tgToken, v, sizeof(newCfg.tgToken));
            }
        }
        if (doc.containsKey("tgChatId")) {
            strlcpy(newCfg.tgChatId, doc["tgChatId"] | "", sizeof(newCfg.tgChatId));
        }
        if (doc.containsKey("tgUserIds")) {
            strlcpy(newCfg.tgUserIds, doc["tgUserIds"] | "", sizeof(newCfg.tgUserIds));
        }
        if (doc.containsKey("oledEnabled")) {
            newCfg.oledEnabled = doc["oledEnabled"] | true;
        }
        if (doc.containsKey("oledAddr")) {
            newCfg.oledAddr = doc["oledAddr"] | 0x3C;
        }
        if (doc.containsKey("oledTimeoutSec")) {
            newCfg.oledTimeoutSec = doc["oledTimeoutSec"] | 60;
        }
        if (doc.containsKey("oledAutoRotate")) {
            newCfg.oledAutoRotate = doc["oledAutoRotate"] | true;
        }
        if (doc.containsKey("dhtEnabled")) {
            newCfg.dhtEnabled = doc["dhtEnabled"] | true;
        }
        if (doc.containsKey("schedules") && doc["schedules"].is<JsonArray>()) {
            JsonArray sched = doc["schedules"].as<JsonArray>();
            for (int i = 0; i < 8 && i < (int)sched.size(); i++) {
                newCfg.schedules[i].startMin = sched[i]["startMin"] | 0;
                newCfg.schedules[i].endMin = sched[i]["endMin"] | 0;
            }
        }
    }

    // Чи змінилися часові налаштування
    bool tzChanged = (strcmp(newCfg.tzString, _ctx->config.tzString) != 0) ||
                     (strcmp(newCfg.ntpServer1, _ctx->config.ntpServer1) != 0) ||
                     (newCfg.ntpSyncIntervalMin != _ctx->config.ntpSyncIntervalMin);
    bool restartRequired =
        strcmp(newCfg.wifiSsid, _ctx->config.wifiSsid) != 0 ||
        strcmp(newCfg.wifiPass, _ctx->config.wifiPass) != 0 ||
        strcmp(newCfg.mqttServer, _ctx->config.mqttServer) != 0 ||
        strcmp(newCfg.mqttPrefix, _ctx->config.mqttPrefix) != 0 ||
        strcmp(newCfg.tgToken, _ctx->config.tgToken) != 0 ||
        strcmp(newCfg.tgChatId, _ctx->config.tgChatId) != 0 ||
        newCfg.mqttEnabled != _ctx->config.mqttEnabled ||
        newCfg.mqttPort != _ctx->config.mqttPort ||
        newCfg.tgEnabled != _ctx->config.tgEnabled ||
        newCfg.dhtEnabled != _ctx->config.dhtEnabled ||
        newCfg.dhtType != _ctx->config.dhtType;

    _ctx->config = newCfg;
    ConfigManager::saveConfig(_ctx->config);

    // Синхронізувати g_scheduleSlots із новим розкладом
    extern ScheduleSlot g_scheduleSlots[8];
    for (int i = 0; i < 8; i++) {
        g_scheduleSlots[i].enabled = _ctx->config.schedulesEnabled;
        g_scheduleSlots[i].startMin = _ctx->config.schedules[i].startMin;
        g_scheduleSlots[i].endMin = _ctx->config.schedules[i].endMin;
        g_scheduleSlots[i].daysMask = 0x7F; // все дні
        g_scheduleSlots[i].mode = 0;        // timer/switch
        g_scheduleSlots[i].targetTempC = _ctx->config.targetTempC;
    }

    if (tzChanged) {
        NetworkManager::applyTimezoneAndNtp(_ctx->config);
    }

    char response[64];
    snprintf(response, sizeof(response), "{\"ok\":true,\"restartRequired\":%s}",
             restartRequired ? "true" : "false");
    _server->send(200, "application/json", response);
}

// ============================================================================
// POST /api/time/sync
// ============================================================================
void WebServerManager::handleTimeSync() {
    NetworkManager::syncTimeNow(_ctx->config);
    _rt->lastNtpSyncEpoch = (uint32_t)time(nullptr);
    _server->send(200, "application/json", "{\"ok\":true}");
}

// ============================================================================
// POST /api/calibrate/start
// ============================================================================
void WebServerManager::handleCalibStart() {
    char body[128];
    readBody(body, sizeof(body));

    uint16_t durationMin = 30;
    if (body[0] != '\0') {
        {
            DynamicJsonDocument doc(128);
            DeserializationError err = deserializeJson(doc, body);
            if (!err) {
                durationMin = doc["durationMin"] | 30;
            }
        }
    }

    // Запуск калібрування через SensorsManager або ThermalCalibrator
    // Тут викликаємо початок калібрування (інтеграція з ThermalCalibrator)
    _rt->calibPhase = CALIB_HEATING;
    _rt->calibElapsedMin = 0;

    char resp[64];
    snprintf(resp, sizeof(resp), "{\"ok\":true,\"durationMin\":%u}", durationMin);
    _server->send(200, "application/json", resp);
}

// ============================================================================
// POST /api/calibrate/stop
// ============================================================================
void WebServerManager::handleCalibStop() {
    _rt->calibPhase = CALIB_IDLE;
    _rt->calibElapsedMin = 0;
    _server->send(200, "application/json", "{\"ok\":true}");
}

// ============================================================================
// POST /api/voltage/calibrate
// ============================================================================
void WebServerManager::handleVoltageCalib() {
    char body[256];
    if (!readBody(body, sizeof(body))) {
        sendError(400, "{\"error\":\"no body\"}");
        return;
    }

    float actualVolt = 0.0f;
    {
        DynamicJsonDocument doc(256);
        DeserializationError err = deserializeJson(doc, body);
        if (err) {
            sendError(400, "{\"error\":\"invalid json\"}");
            return;
        }
        actualVolt = doc["actualVolt"] | 0.0f;
    }

    float newFactor = SensorsManager::calibrateVoltageFactor(actualVolt, *_rd);
    if (newFactor > 0.5f && newFactor < 5.0f) {
        _ctx->config.voltCalibFactor = newFactor;
        ConfigManager::saveConfig(_ctx->config);
        char resp[96];
        snprintf(resp, sizeof(resp), "{\"ok\":true,\"voltCalibFactor\":%.2f}", newFactor);
        _server->send(200, "application/json", resp);
    } else {
        sendError(400, "{\"error\":\"invalid factor\"}");
    }
}


// ============================================================================
// GET /api/export/csv
// ============================================================================
void WebServerManager::handleExportCsv() {
    _server->setContentLength(CONTENT_LENGTH_UNKNOWN);
    _server->send(200, "text/csv");
    WiFiClient client = _server->client();
    _hist->streamCsv(client);
}

// ============================================================================
// GET /api/backup
// ============================================================================
void WebServerManager::handleBackup() {
    _server->sendHeader("Content-Disposition", "attachment; filename=config.json");
    _server->setContentLength(CONTENT_LENGTH_UNKNOWN);
    _server->send(200, "application/json");
    WiFiClient client = _server->client();
    ConfigManager::exportConfigJson(client, false);
}

// ============================================================================
// POST /api/restore
// ============================================================================
void WebServerManager::handleRestore() {
    char body[2048];
    if (!readBody(body, sizeof(body))) {
        sendError(400, "{\"error\":\"no body\"}");
        return;
    }

    AppConfig newCfg = _ctx->config;
    if (!ConfigManager::importConfigJson(body, newCfg)) {
        sendError(400, "{\"error\":\"invalid json\"}");
        return;
    }

    bool tzChanged = (strcmp(newCfg.tzString, _ctx->config.tzString) != 0) ||
                     (strcmp(newCfg.ntpServer1, _ctx->config.ntpServer1) != 0) ||
                     (newCfg.ntpSyncIntervalMin != _ctx->config.ntpSyncIntervalMin);

    _ctx->config = newCfg;
    ConfigManager::saveConfig(_ctx->config);

    if (tzChanged) {
        NetworkManager::applyTimezoneAndNtp(_ctx->config);
    }

    _server->send(200, "application/json", "{\"ok\":true}");
}

// ============================================================================
// POST /api/reboot
// ============================================================================
void WebServerManager::handleReboot() {
    _server->send(200, "application/json", "{\"ok\":true,\"rebooting\":true}");
    _rebootPending = true;
    _rebootMs = millis();
}

// ============================================================================
// 14B-2.4: Динамічні канали — ендпоінти
// ============================================================================

// Доступ до глобальних векторів з main.cpp
extern std::vector<RelayChannel> g_relays;
extern std::vector<InputChannel> g_inputs;
extern std::vector<RelayRule> g_rules;

void WebServerManager::handlePins() {
    DynamicJsonDocument doc(1024);
    JsonArray pins = doc.createNestedArray("pins");

    // Усі піни — залежно від плати
    struct PinInfo { int8_t gpio; const char* dName; const char* note; };
    const PinInfo pinList[] = {
#if defined(ESP32)
        {0, "GPIO0", "BOOT button (strapping)"},
        {2, "GPIO2", "Built-in LED (strapping)"},
        {4, "GPIO4", "Available"},
        {5, "GPIO5", "Available"},
        {13, "GPIO13", "Available"},
        {14, "GPIO14", "Available"},
        {16, "GPIO16", "Available"},
        {17, "GPIO17", "Available"},
        {18, "GPIO18", "Available"},
        {19, "GPIO19", "Available"},
        {21, "GPIO21", "I2C SDA (default)"},
        {22, "GPIO22", "I2C SCL (default)"},
        {23, "GPIO23", "Available"},
        {23, "GPIO25", "Available"},
        {26, "GPIO26", "Relay default"},
        {27, "GPIO27", "Available"},
        {32, "GPIO32", "Available (input-only)"},
        {33, "GPIO33", "Available (input-only)"},
        {34, "GPIO34", "ADC / input-only"},
        {35, "GPIO35", "ADC / input-only"},
        {36, "GPIO36", "ADC / input-only"},
        {39, "GPIO39", "ADC / input-only"},
#else
        // ESP8266 D1 Mini / NodeMCU v2 / ESP-12E
        {0, "D3", "Boot pin! FLASH button"},
        {2, "D4", "Boot pin! Built-in LED"},
        {4, "D2", "I2C SDA"},
        {5, "D1", "I2C SCL"},
        {12, "D6", "DHT11"},
        {13, "D7", "System button"},
        {14, "D5", "Relay default"},
        {15, "D8", "Boot pin! LED"},
        {16, "D0", "No pullup! Wake"},
        {A0, "A0", "Analog input"},
#endif
    };

    for (const auto& p : pinList) {
        JsonObject obj = pins.createNestedObject();
        obj["gpio"] = p.gpio;
        obj["name"] = p.dName;
        obj["note"] = p.note;
        obj["busy"] = IOControls::isPinBusy(p.gpio, _ctx->config);
    }

    String response;
    serializeJson(doc, response);
    _server->send(200, "application/json", response);
}

void WebServerManager::handleAutomation() {
    DynamicJsonDocument doc(4096);

    // Relays
    JsonArray rArr = doc.createNestedArray("relays");
    for (const auto& r : g_relays) {
        JsonObject obj = rArr.createNestedObject();
        obj["id"] = r.id;
        obj["name"] = r.name;
        obj["gpioPin"] = r.gpioPin;
        obj["activeLow"] = r.activeLow;
        obj["enabled"] = r.enabled;
        obj["isOn"] = r.isOn;
        obj["reason"] = r.reason;
        obj["totalWh"] = r.totalWh;
        obj["onSecondsToday"] = r.onSecondsToday;
        obj["useThermostat"] = r.useThermostat;
        obj["useTimer"] = r.useTimer;
        obj["useSchedule"] = r.useSchedule;
        obj["useOptimalStart"] = r.useOptimalStart;
        obj["useVoltProtect"] = r.useVoltProtect;
    }

    // Inputs
    JsonArray iArr = doc.createNestedArray("inputs");
    for (const auto& in : g_inputs) {
        JsonObject obj = iArr.createNestedObject();
        obj["id"] = in.id;
        obj["name"] = in.name;
        obj["gpioPin"] = in.gpioPin;
        obj["enabled"] = in.enabled;
        obj["mode"] = (int)in.mode;
        obj["currentValue"] = in.currentValue;
        obj["latchedState"] = in.latchedState;
    }

    // Rules
    JsonArray ruleArr = doc.createNestedArray("rules");
    for (const auto& rule : g_rules) {
        JsonObject obj = ruleArr.createNestedObject();
        obj["id"] = rule.id;
        obj["name"] = rule.name;
        obj["enabled"] = rule.enabled;
        obj["targetRelayId"] = rule.targetRelayId;
        obj["priority"] = rule.priority;
        obj["src1Type"] = (int)rule.src1Type;
        obj["op1"] = (int)rule.op1;
        obj["val1"] = rule.val1;
        obj["actionOnMatch"] = (int)rule.actionOnMatch;
    }

    String response;
    serializeJson(doc, response);
    _server->send(200, "application/json", response);
}

void WebServerManager::handleRelaysPost() {
    char body[512];
    if (!readBody(body, sizeof(body))) {
        sendError(400, "{\"error\":\"no body\"}");
        return;
    }

    DynamicJsonDocument doc(512);
    DeserializationError err = deserializeJson(doc, body);
    if (err) {
        sendError(400, "{\"error\":\"invalid json\"}");
        return;
    }

    const char* action = doc["action"] | "";
    uint8_t id = doc["id"] | 0;

    if (strcmp(action, "delete") == 0) {
        if (id == 0) {
            sendError(400, "{\"error\":\"cannot delete id=0\"}");
            return;
        }
        for (auto it = g_relays.begin(); it != g_relays.end(); ++it) {
            if (it->id == id) {
                g_relays.erase(it);
                break;
            }
        }
    } else if (strcmp(action, "on") == 0) {
        for (auto& r : g_relays) {
            if (r.id == id) {
                r.manualOverrideActive = true;
                r.manualOverrideOn = true;
                break;
            }
        }
    } else if (strcmp(action, "off") == 0) {
        for (auto& r : g_relays) {
            if (r.id == id) {
                r.manualOverrideActive = true;
                r.manualOverrideOn = false;
                break;
            }
        }
    } else if (strcmp(action, "toggle") == 0) {
        for (auto& r : g_relays) {
            if (r.id == id) {
                r.manualOverrideActive = true;
                r.manualOverrideOn = !r.isOn;
                break;
            }
        }
    } else if (strcmp(action, "auto") == 0) {
        for (auto& r : g_relays) {
            if (r.id == id) {
                r.manualOverrideActive = false;
                break;
            }
        }
    } else {
        // add/update
        bool found = false;
        for (auto& r : g_relays) {
            if (r.id == id) {
                found = true;
                if (doc.containsKey("name")) strlcpy(r.name, doc["name"], sizeof(r.name));
                if (doc.containsKey("gpioPin")) r.gpioPin = doc["gpioPin"];
                if (doc.containsKey("activeLow")) r.activeLow = doc["activeLow"];
                if (doc.containsKey("enabled")) r.enabled = doc["enabled"];
                if (doc.containsKey("ratedPowerWatts")) r.ratedPowerWatts = doc["ratedPowerWatts"];
                if (doc.containsKey("useThermostat")) r.useThermostat = doc["useThermostat"];
                if (doc.containsKey("useTimer")) r.useTimer = doc["useTimer"];
                if (doc.containsKey("useSchedule")) r.useSchedule = doc["useSchedule"];
                if (doc.containsKey("useOptimalStart")) r.useOptimalStart = doc["useOptimalStart"];
                if (doc.containsKey("useVoltProtect")) r.useVoltProtect = doc["useVoltProtect"];
                break;
            }
        }
        if (!found && strcmp(action, "add") == 0) {
            if (ESP.getFreeHeap() < 22000) {
                sendError(500, "{\"error\":\"low heap\"}");
                return;
            }
            RelayChannel r;
            memset(&r, 0, sizeof(r));
            r.id = id;
            strlcpy(r.name, doc["name"] | "Relay", sizeof(r.name));
            r.gpioPin = doc["gpioPin"] | -1;
            r.activeLow = doc["activeLow"] | false;
            r.enabled = doc["enabled"] | true;
            r.useThermostat = doc["useThermostat"] | true;
            r.useTimer = doc["useTimer"] | true;
            r.useSchedule = doc["useSchedule"] | true;
            r.useOptimalStart = doc["useOptimalStart"] | true;
            r.useVoltProtect = doc["useVoltProtect"] | true;
            r.minSwitchSec = 30;
            r.ratedPowerWatts = doc["ratedPowerWatts"] | 1000;
            g_relays.push_back(r);
        }
    }

    ConfigManager::saveAutomation(g_relays, g_inputs, g_rules);
    _server->send(200, "application/json", "{\"ok\":true}");
}

void WebServerManager::handleInputsPost() {
    char body[512];
    if (!readBody(body, sizeof(body))) {
        sendError(400, "{\"error\":\"no body\"}");
        return;
    }

    DynamicJsonDocument doc(512);
    DeserializationError err = deserializeJson(doc, body);
    if (err) {
        sendError(400, "{\"error\":\"invalid json\"}");
        return;
    }

    const char* action = doc["action"] | "";
    uint8_t id = doc["id"] | 0;

    if (strcmp(action, "delete") == 0) {
        for (auto it = g_inputs.begin(); it != g_inputs.end(); ++it) {
            if (it->id == id) {
                g_inputs.erase(it);
                break;
            }
        }
    } else if (strcmp(action, "resetLatch") == 0) {
        for (auto& in : g_inputs) {
            if (in.id == id) {
                in.latchedState = false;
                in.currentValue = 0.0f;
                break;
            }
        }
    } else {
        bool found = false;
        for (auto& in : g_inputs) {
            if (in.id == id) {
                found = true;
                if (doc.containsKey("name")) strlcpy(in.name, doc["name"], sizeof(in.name));
                if (doc.containsKey("gpioPin")) in.gpioPin = doc["gpioPin"];
                if (doc.containsKey("enabled")) in.enabled = doc["enabled"];
                if (doc.containsKey("mode")) in.mode = (InputMode)(int)doc["mode"];
                if (doc.containsKey("pullup")) in.pullup = doc["pullup"];
                if (doc.containsKey("invert")) in.invert = doc["invert"];
                if (doc.containsKey("scale")) in.scale = doc["scale"];
                if (doc.containsKey("offset")) in.offset = doc["offset"];
                break;
            }
        }
        if (!found && strcmp(action, "add") == 0) {
            InputChannel in;
            memset(&in, 0, sizeof(in));
            in.id = id;
            strlcpy(in.name, doc["name"] | "Input", sizeof(in.name));
            in.gpioPin = doc["gpioPin"] | -1;
            in.enabled = doc["enabled"] | true;
            in.mode = (InputMode)(doc["mode"] | 0);
            in.pullup = doc["pullup"] | true;
            in.invert = doc["invert"] | false;
            in.scale = doc["scale"] | 1.0f;
            in.offset = doc["offset"] | 0.0f;
            in.debounceMs = 50;
            g_inputs.push_back(in);
        }
    }

    ConfigManager::saveAutomation(g_relays, g_inputs, g_rules);
    _server->send(200, "application/json", "{\"ok\":true}");
}

void WebServerManager::handleRulesPost() {
    char body[512];
    if (!readBody(body, sizeof(body))) {
        sendError(400, "{\"error\":\"no body\"}");
        return;
    }

    DynamicJsonDocument doc(512);
    DeserializationError err = deserializeJson(doc, body);
    if (err) {
        sendError(400, "{\"error\":\"invalid json\"}");
        return;
    }

    const char* action = doc["action"] | "";
    uint8_t id = doc["id"] | 0;

    if (strcmp(action, "delete") == 0) {
        for (auto it = g_rules.begin(); it != g_rules.end(); ++it) {
            if (it->id == id) {
                g_rules.erase(it);
                break;
            }
        }
    } else {
        bool found = false;
        for (auto& rule : g_rules) {
            if (rule.id == id) {
                found = true;
                if (doc.containsKey("name")) strlcpy(rule.name, doc["name"], sizeof(rule.name));
                if (doc.containsKey("enabled")) rule.enabled = doc["enabled"];
                if (doc.containsKey("targetRelayId")) rule.targetRelayId = doc["targetRelayId"];
                if (doc.containsKey("priority")) rule.priority = doc["priority"];
                if (doc.containsKey("src1Type")) rule.src1Type = (RuleSourceType)(int)doc["src1Type"];
                if (doc.containsKey("op1")) rule.op1 = (RuleOp)(int)doc["op1"];
                if (doc.containsKey("val1")) rule.val1 = doc["val1"];
                if (doc.containsKey("actionOnMatch")) rule.actionOnMatch = (RelayAction)(int)doc["actionOnMatch"];
                break;
            }
        }
        if (!found && strcmp(action, "add") == 0) {
            RelayRule rule;
            memset(&rule, 0, sizeof(rule));
            rule.id = id;
            strlcpy(rule.name, doc["name"] | "Rule", sizeof(rule.name));
            rule.enabled = doc["enabled"] | true;
            rule.targetRelayId = doc["targetRelayId"] | 0;
            rule.priority = doc["priority"] | 50;
            rule.src1Type = (RuleSourceType)(doc["src1Type"] | 0);
            rule.op1 = (RuleOp)(doc["op1"] | 0);
            rule.val1 = doc["val1"] | 0.0f;
            rule.actionOnMatch = (RelayAction)(doc["actionOnMatch"] | 0);
            g_rules.push_back(rule);
        }
    }

    ConfigManager::saveAutomation(g_relays, g_inputs, g_rules);
    _server->send(200, "application/json", "{\"ok\":true}");
}
