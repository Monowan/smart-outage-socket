#include "OutageMonitor.h"

OutageMonitor::OutageMonitor() : _tls(nullptr), _cfg(nullptr) {}

void OutageMonitor::begin(TlsScheduler& tls, const AppConfig& cfg) {
    _tls = &tls;
    _cfg = &cfg;
    // Скидання даних
    _data.validToday = false;
    _data.validTomorrow = false;
    memset(_data.today, PWR_UNKNOWN, sizeof(_data.today));
    memset(_data.tomorrow, PWR_UNKNOWN, sizeof(_data.tomorrow));
    _data.lastError[0] = '\0';
}

void OutageMonitor::tick(uint32_t nowMs, bool timeSynced) {
    bool shouldRefresh = false;

    if (_pendingRefresh) {
        // Миттєве оновлення: потрібен вільний TLS та синхрований час
        shouldRefresh = _tls->canStartRequest() && timeSynced;
        if (shouldRefresh) {
            _pendingRefresh = false;
        }
    } else if (nowMs - _lastRefreshMs >= REFRESH_INTERVAL_MS) {
        // Планове оновлення раз на 30 хв
        shouldRefresh = _tls->canStartRequest() && timeSynced;
        if (shouldRefresh) {
            _lastRefreshMs = nowMs;
        }
    }

    if (shouldRefresh) {
        refreshNow(nowMs);
    }
}

void OutageMonitor::requestRefresh() {
    _pendingRefresh = true;
}

void OutageMonitor::refreshNow(uint32_t nowMs) {
    (void)nowMs;

    if (!_tls->acquire()) {
        return;
    }

    BearSSL::WiFiClientSecure& client = _tls->client();

    // Будуємо URL за провайдером
    String url;
    if (_cfg->outageProvider == 0) {
        url = _cfg->outageCustomUrl;
    } else if (_cfg->outageProvider == 1) {
        url = F("https://app.yasno.ua/api/blackout-service/public/shutdowns/regions/");
        url += _cfg->outageRegion;
        url += F("/dsos/");
        url += _cfg->outageDso;
        url += F("/planned-outages");
    } else if (_cfg->outageProvider == 2) {
        url = F("https://raw.githubusercontent.com/Baskerville42/outage-data-ua/main/data/");
        url += _cfg->outageRegion;
        url += F(".json");
    } else {
        snprintf(_data.lastError, sizeof(_data.lastError), "Unknown outageProvider: %d", _cfg->outageProvider);
        _tls->release();
        return;
    }

    HTTPClient http;
    http.setTimeout(10000);
    int code = http.begin(client, url);
    if (code <= 0) {
        snprintf(_data.lastError, sizeof(_data.lastError), "HTTP begin failed: %d", code);
        http.end();
        _tls->release();
        return;
    }

    int httpCode = http.GET();
    if (httpCode != HTTP_CODE_OK) {
        snprintf(_data.lastError, sizeof(_data.lastError), "HTTP GET failed: %d", httpCode);
        http.end();
        _tls->release();
        return;
    }

    Stream& stream = http.getStream();

    if (_cfg->outageProvider == 0) {
        // Provider 0: Custom JSON — читаємо весь payload у DynamicJsonDocument(2048)
        String payload = http.getString();
        parseProvider0(payload.c_str());
    } else if (_cfg->outageProvider == 1) {
        // Provider 1: Yasno API — фільтрація через DeserializationOption::Filter
        DynamicJsonDocument filter(256);
        filter[_cfg->outageQueue] = true;
        DynamicJsonDocument doc(2048);
        DeserializationError err = deserializeJson(doc, stream, DeserializationOption::Filter(filter));
        if (err) {
            snprintf(_data.lastError, sizeof(_data.lastError), "Yasno parse error: %s", err.c_str());
        } else {
            parseProvider1(doc); // передаємо документ, а не рядок
        }
    } else if (_cfg->outageProvider == 2) {
        // Provider 2: GitHub — поточний парсер через stream.find()
        char searchKey[32];
        snprintf(searchKey, sizeof(searchKey), "\"GPV%s\"", _cfg->outageQueue);
        bool found = stream.find(searchKey);
        if (!found) {
            snprintf(searchKey, sizeof(searchKey), "\"%s\"", _cfg->outageQueue);
            found = stream.find(searchKey);
        }
        if (!found) {
            snprintf(_data.lastError, sizeof(_data.lastError), "Queue %s not found in stream", _cfg->outageQueue);
        } else {
            // Пропускаємо ':'
            while (stream.available()) {
                char c = stream.read();
                if (c == ':') break;
            }
            // Пропускаємо пробіли
            while (stream.available()) {
                char c = stream.peek();
                if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                    stream.read();
                } else {
                    break;
                }
            }
            DynamicJsonDocument doc(2048);
            DeserializationError err = deserializeJson(doc, stream);
            if (err) {
                snprintf(_data.lastError, sizeof(_data.lastError), "GitHub parse error: %s", err.c_str());
            } else {
                parseProvider2(doc);
            }
        }
    }

    http.end();
    _tls->release();
}

// ---------- Provider 0: Custom JSON ----------
void OutageMonitor::parseProvider0(const char* payload) {
    DynamicJsonDocument doc(2048);
    DeserializationError err = deserializeJson(doc, payload);
    if (err) {
        snprintf(_data.lastError, sizeof(_data.lastError), "Custom JSON parse error: %s", err.c_str());
        return;
    }

    // today
    if (doc.containsKey("today")) {
        JsonArray arr = doc["today"].as<JsonArray>();
        for (size_t i = 0; i < arr.size() && i < 48; i++) {
            _data.today[i] = (int8_t)arr[i].as<int>();
        }
        _data.validToday = true;
    }
    // tomorrow
    if (doc.containsKey("tomorrow")) {
        JsonArray arr = doc["tomorrow"].as<JsonArray>();
        for (size_t i = 0; i < arr.size() && i < 48; i++) {
            _data.tomorrow[i] = (int8_t)arr[i].as<int>();
        }
        _data.validTomorrow = true;
    }
}

// ---------- Provider 1: Yasno API ----------
void OutageMonitor::parseProvider1(DynamicJsonDocument& doc) {
    // Після фільтра doc містить масив слотів під ключем черги
    JsonArray arr = doc[_cfg->outageQueue].as<JsonArray>();
    if (arr.isNull()) {
        snprintf(_data.lastError, sizeof(_data.lastError), "Yasno: queue %s not found", _cfg->outageQueue);
        return;
    }

    // Спочатку всі комірки = PWR_ON (світло є)
    for (int i = 0; i < 48; i++) {
        _data.today[i] = PWR_ON;
        _data.tomorrow[i] = PWR_ON;
    }

    uint32_t nowEpoch = _data.validToday ? 0 : 0; // не потрібен тут

    for (JsonObject slot : arr) {
        int startMin = slot["start"] | 0;
        int endMin = slot["end"] | 0;
        const char* type = slot["type"] | "UNKNOWN";

        int8_t state;
        if (strcmp(type, "DEFINITE_OUTAGE") == 0) {
            state = PWR_OFF;
        } else if (strcmp(type, "POSSIBLE_OUTAGE") == 0) {
            state = PWR_POSSIBLE;
        } else {
            state = PWR_ON;
        }

        fillCells(_data.today, startMin, endMin, state);
        // Завтра — такі же слоти (спрощена модель)
        fillCells(_data.tomorrow, startMin, endMin, state);
    }

    _data.validToday = true;
    _data.validTomorrow = true;
}

// ---------- Provider 2: GitHub outage-data-ua ----------
void OutageMonitor::parseProvider2(DynamicJsonDocument& doc) {
    // Структура: {"GPV3.1": [ {...} ]} або аналогічно
    JsonArray arr = doc[_cfg->outageQueue].as<JsonArray>();
    if (arr.isNull()) {
        // Спробуємо без GPV префікса
        arr = doc[(_cfg->outageQueue)].as<JsonArray>();
    }
    if (arr.isNull()) {
        snprintf(_data.lastError, sizeof(_data.lastError), "GitHub: queue %s not found", _cfg->outageQueue);
        return;
    }

    for (int i = 0; i < 48; i++) {
        _data.today[i] = PWR_ON;
        _data.tomorrow[i] = PWR_ON;
    }

    for (JsonObject slot : arr) {
        int startMin = slot["start"] | 0;
        int endMin = slot["end"] | 0;
        const char* type = slot["type"] | "UNKNOWN";

        int8_t state;
        if (strcmp(type, "DEFINITE_OUTAGE") == 0) {
            state = PWR_OFF;
        } else if (strcmp(type, "POSSIBLE_OUTAGE") == 0) {
            state = PWR_POSSIBLE;
        } else {
            state = PWR_ON;
        }

        fillCells(_data.today, startMin, endMin, state);
        fillCells(_data.tomorrow, startMin, endMin, state);
    }

    _data.validToday = true;
    _data.validTomorrow = true;
}

// ---------- Helper ----------
void OutageMonitor::fillCells(int8_t cells[48], int startMin, int endMin, int8_t state) {
    if (startMin < 0 || endMin <= startMin || startMin >= 1440) return;
    if (endMin > 1440) endMin = 1440;

    int startCell = startMin / 30;
    int endCell = (endMin + 29) / 30; // exclusivce, rounded up
    if (endCell > 48) endCell = 48;

    for (int c = startCell; c < endCell; c++) {
        cells[c] = state;
    }
}
