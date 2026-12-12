#ifndef OUTAGEMONITOR_H
#define OUTAGEMONITOR_H

#include <Arduino.h>
#include "PlatformCompat.h"
#if defined(ESP8266)
#include <ESP8266HTTPClient.h>
#else
#include <HTTPClient.h>
#endif
#include <ArduinoJson.h>
#include "../include/DataModels.h"
#include "TlsScheduler.h"

class OutageMonitor {
public:
    OutageMonitor();

    // Ініціалізація (посилання на TlsScheduler і конфіг).
    void begin(TlsScheduler& tls, const AppConfig& cfg);

    // Неблокуючий тик: оновлює розклад кожні 30 хв або миттєво якщо pendingRefresh і готов TLS.
    void tick(uint32_t nowMs, bool timeSynced);

    // Запросити не планове оновлення (виконеться у tick, якщо TLS вільний і timeSynced).
    void requestRefresh();

    // Отримати поточні дані (константне посилання).
    const OutageData& getData() const { return _data; }

    // Останній текст помилки HTTPS (не затирає валідні дані при помилці).
    const char* lastError() const { return _data.lastError; }

    bool hasValidData() const { return _data.validToday || _data.validTomorrow; }

private:
    TlsScheduler* _tls;
    const AppConfig* _cfg;

    OutageData _data;
    uint32_t _lastRefreshMs = 0;
    bool _pendingRefresh = false;

    static constexpr uint32_t REFRESH_INTERVAL_MS = 1800000UL; // 30 хв

    void refreshNow(uint32_t nowMs);
    void parseProvider0(const char* payload); // Custom JSON
    void parseProvider1(DynamicJsonDocument& doc); // Yasno API
    void parseProvider2(DynamicJsonDocument& doc); // GitHub outage-data-ua
    void fillCells(int8_t cells[48], int startMin, int endMin, int8_t state);
};

#endif // OUTAGEMONITOR_H
