#ifndef WEBSERVERMANAGER_H
#define WEBSERVERMANAGER_H

#include <Arduino.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "DataModels.h"
#include "HistoryLogger.h"
#include <vector>

class SensorsManager;
class IOControls;
class NetworkManager;

class WebServerManager {
public:
    WebServerManager();
    ~WebServerManager();

    // Ініціалізація веб-сервера + OTA + статичні файли з LittleFS.
    // Посилання на усі модулі проєкту.
    void begin(AppContext& ctx, SensorsManager& sens, SensorReadings& rd,
               IOControls& ioCtrl, RuntimeStatus& rt, NetworkManager& netM,
               HistoryLogger& hist);

    // Неблокуючий обробник запитів (викликати у loop()).
    void handleClient();

private:
    AppContext* _ctx = nullptr;
    SensorsManager* _sens = nullptr;
    SensorReadings* _rd = nullptr;
    IOControls* _io = nullptr;
    RuntimeStatus* _rt = nullptr;
    NetworkManager* _net = nullptr;
    HistoryLogger* _hist = nullptr;

    ESP8266WebServer* _server = nullptr;
    ESP8266HTTPUpdateServer* _httpUpdater = nullptr;

    uint32_t _rebootMs = 0;
    bool _rebootPending = false;

    // --- Внутрішні методи ---

    // Читати тіло POST-запиту у char-буфер (max 1024 байт).
    bool readBody(char* outBuf, size_t outSize);

    // Надіслати JSON-відповідь з маскировингом паролів (для /api/settings GET).
    void sendJsonMasked(const AppConfig& cfg);

    // Надісати помилку JSON.
    void sendError(int code, const char* msg);

    // --- Ендпоінти ---

    void handleStatus();
    void handleHistory();
    void handleRelayPost();
    void handleTimerPost();
    void handleSettingsGet();
    void handleSettingsPost();
    void handleTimeSync();
    void handleCalibStart();
    void handleCalibStop();
    void handleVoltageCalib();
    void handleOutageRefresh();
    void handleOutageManual();
    void handleExportCsv();
    void handleBackup();
    void handleRestore();
    void handleReboot();

    // 14B-2: Динамічні канали
    void handlePins();
    void handleAutomation();
    void handleRelaysPost();
    void handleInputsPost();
    void handleRulesPost();

    // Статичні файли з LittleFS.
    void serveStaticFile(const char* uri, const char* path, const char* contentType);
    void handleNotFound();
};

#endif // WEBSERVERMANAGER_H
