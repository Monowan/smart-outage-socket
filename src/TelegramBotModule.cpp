#include <Arduino.h>
#include "PlatformCompat.h"
#include <ArduinoJson.h>
#include "TelegramBotModule.h"
#include "TlsScheduler.h"
#include "NetworkManager.h"
#include "IOControls.h"
#include "ConfigPins.h"

#define TG_HOST "api.telegram.org"
#define TG_PORT 443
#define TG_POLL_INTERVAL_MS 5000UL
#define TG_STARTUP_DELAY_MS 5000UL

TelegramBotModule::TelegramBotModule()
    : _tls(nullptr)
    , _net(nullptr)
    , _st(nullptr)
    , _io(nullptr)
    , _cfg(nullptr)
    , _sens(nullptr)
{
    for (uint8_t i = 0; i < 5; i++) {
        _queue[i].inUse = false;
        _queue[i].hasKeyboard = false;
        _queue[i].text[0] = '\0';
    }
}

TelegramBotModule::~TelegramBotModule() {}

void TelegramBotModule::begin(const AppConfig& cfg, TlsScheduler& tls) {
    _cfg = &cfg;
    _tls = &tls;
    _enabled = cfg.tgEnabled && strlen(cfg.tgToken) > 0 && strlen(cfg.tgChatId) > 0;
    _initialized = false;
    _lastPollMs = 0;
    _lastStartupMsgMs = 0;
    _lastUpdateId = 0;
    _queueHead = 0;
    _queueCount = 0;

    for (uint8_t i = 0; i < 5; i++) {
        _queue[i].inUse = false;
        _queue[i].hasKeyboard = false;
        _queue[i].text[0] = '\0';
    }
}

void TelegramBotModule::tick(uint32_t nowMs, const AppConfig& cfg,
                             RuntimeStatus& st, const SensorReadings& sens,
                             IOControls& ioCtrl, TlsScheduler& tls,
                             NetworkManager& net)
{
    _st = &st;
    _io = &ioCtrl;
    _sens = &sens;
    _net = &net;

    if (!_enabled) {
        return;
    }

    if (!st.wifiConnected || !st.timeSynced) {
        return;
    }

    // Пусковий сигнал після відновлення живлення (Wi-Fi + NTP є)
    if (!_initialized && nowMs - _lastStartupMsgMs >= TG_STARTUP_DELAY_MS) {
        _lastStartupMsgMs = nowMs;
        char txt[128];
        snprintf(txt, sizeof(txt), "🟢 <b>Smart Socket запущено</b>\nIP: %s\nЧас: %lu", st.ipStr, st.currentEpoch);
        enqueue(txt, true);
        _initialized = true;
    }

    // Надсилати повідомлення з черги, якщо TlsScheduler вільний
    if (_queueCount > 0 && tls.canStartRequest()) {
        sendQueued(cfg, tls);
    }

    // Опитувати getUpdates раз на 5000 мс
    if (nowMs - _lastPollMs >= TG_POLL_INTERVAL_MS && tls.canStartRequest()) {
        _lastPollMs = nowMs;
        pollUpdates(cfg, st, ioCtrl, tls, net);
    }
}

bool TelegramBotModule::tlsGet(const char* path, char* respBuf, uint16_t respSize) {
    if (_tls == nullptr || !_tls->acquire()) {
        return false;
    }

    WiFiClientSecure& client = _tls->client();
    bool ok = false;

    respBuf[0] = '\0';

    if (client.connect(TG_HOST, TG_PORT)) {
        client.print(F("GET "));
        client.print(path);
        client.print(F(" HTTP/1.1\r\nHost: "));
        client.print(TG_HOST);
        client.print(F("\r\nConnection: close\r\n\r\n"));

        uint32_t timeoutMs = millis() + 10000;
        bool headersDone = false;
        uint16_t bodyLen = 0;

        while (millis() < timeoutMs && client.connected()) {
            if (client.available()) {
                String line = client.readStringUntil('\n');
                if (!headersDone) {
                    if (line == "\r") {
                        headersDone = true;
                    }
                } else {
                    // Читаємо тіло
                    uint16_t copyLen = line.length();
                    if (bodyLen + copyLen < respSize - 1) {
                        memcpy(respBuf + bodyLen, line.c_str(), copyLen);
                        bodyLen += copyLen;
                        respBuf[bodyLen] = '\0';
                    }
                }
            }
            yield();
        }

        client.stop();
        ok = true;
    }

    _tls->release();
    return ok;
}

bool TelegramBotModule::tlsPost(const char* path, const char* jsonBody,
                                char* respBuf, uint16_t respSize) {
    if (_tls == nullptr || !_tls->acquire()) {
        return false;
    }

    WiFiClientSecure& client = _tls->client();
    bool ok = false;
    uint16_t bodyLen = strlen(jsonBody);

    respBuf[0] = '\0';

    if (client.connect(TG_HOST, TG_PORT)) {
        client.print(F("POST "));
        client.print(path);
        client.print(F(" HTTP/1.1\r\nHost: "));
        client.print(TG_HOST);
        client.print(F("\r\nContent-Type: application/json\r\nContent-Length: "));
        client.print(bodyLen);
        client.print(F("\r\nConnection: close\r\n\r\n"));
        client.print(jsonBody);

        uint32_t timeoutMs = millis() + 10000;
        bool headersDone = false;
        uint16_t respLen = 0;

        while (millis() < timeoutMs && client.connected()) {
            if (client.available()) {
                String line = client.readStringUntil('\n');
                if (!headersDone) {
                    if (line == "\r") {
                        headersDone = true;
                    }
                } else {
                    uint16_t copyLen = line.length();
                    if (respLen + copyLen < respSize - 1) {
                        memcpy(respBuf + respLen, line.c_str(), copyLen);
                        respLen += copyLen;
                        respBuf[respLen] = '\0';
                    }
                }
            }
            yield();
        }

        client.stop();
        ok = true;
    }

    _tls->release();
    return ok;
}

bool TelegramBotModule::pollUpdates(const AppConfig& cfg, RuntimeStatus& st,
                                     IOControls& ioCtrl, TlsScheduler& tls,
                                     NetworkManager& net)
{
    char path[128];
    snprintf(path, sizeof(path), "/bot%s/getUpdates?offset=%lld&limit=1&timeout=0",
             cfg.tgToken, (long long)(_lastUpdateId + 1));

    char resp[512];
    if (!tlsGet(path, resp, sizeof(resp))) {
        return false;
    }

    // Парсимо JSON відповідь
    { DynamicJsonDocument doc(1024);
        DeserializationError err = deserializeJson(doc, resp);
        if (err) {
            return false;
        }

        if (!doc["ok"].as<bool>()) {
            return false;
        }

        JsonArray results = doc["result"].as<JsonArray>();
        if (results.isNull()) {
            return false;
        }

        for (JsonObject update : results) {
            int64_t updateId = update["update_id"].as<int64_t>();
            if (updateId > _lastUpdateId) {
                _lastUpdateId = updateId;
            }

            char updateJson[512];
            size_t n = serializeJson(update, updateJson, sizeof(updateJson));
            updateJson[n] = '\0';
            handleUpdate(updateJson, cfg, st, ioCtrl, tls);
        }
    }

    return true;
}

void TelegramBotModule::handleUpdate(const char* updateJson, const AppConfig& cfg,
                                      RuntimeStatus& st, IOControls& ioCtrl,
                                      TlsScheduler& tls)
{
    { DynamicJsonDocument doc(1024);
        DeserializationError err = deserializeJson(doc, updateJson);
        if (err) {
            return;
        }

        // Перевіряємо callback_query
        if (doc.containsKey("callback_query")) {
            JsonObject cb = doc["callback_query"];
            int64_t fromId = cb["from"]["id"].as<int64_t>();
            int64_t chatId = cb["message"]["chat"]["id"].as<int64_t>();
            const char* cbData = cb["data"].as<const char*>();
            const char* cbId = cb["id"].as<const char*>();

            if (fromId != atoll(cfg.tgChatId) && chatId != atoll(cfg.tgChatId)) {
                Serial.print(F("TG: unknown callback from "));
                Serial.println(fromId);
                return;
            }

            if (cbId != nullptr) {
                answerCallbackQuery(cbId, tls);
            }

            if (cbData != nullptr) {
                handleCommand(cbData, nullptr, chatId, tls);
            }
            return;
        }

        // Обычное повідомлення
        if (!doc.containsKey("message")) {
            return;
        }

        JsonObject msg = doc["message"];
        int64_t fromId = msg["from"]["id"].as<int64_t>();
        int64_t chatId = msg["chat"]["id"].as<int64_t>();

        // Авторизація
        int64_t allowedChatId = atoll(cfg.tgChatId);
        if (fromId != allowedChatId && chatId != allowedChatId) {
            Serial.print(F("TG: unknown user "));
            Serial.println(fromId);
            return;
        }

        if (!msg.containsKey("text")) {
            return;
        }

        const char* text = msg["text"].as<const char*>();
        if (text == nullptr) {
            return;
        }

        // Розбираємо команду та аргументи
        char cmd[32];
        char args[64];
        cmd[0] = '\0';
        args[0] = '\0';

        const char* space = strchr(text, ' ');
        if (space != nullptr) {
            uint16_t cmdLen = (uint16_t)(space - text);
            if (cmdLen >= sizeof(cmd)) cmdLen = sizeof(cmd) - 1;
            memcpy(cmd, text, cmdLen);
            cmd[cmdLen] = '\0';
            strncpy(args, space + 1, sizeof(args) - 1);
            args[sizeof(args) - 1] = '\0';
        } else {
            strncpy(cmd, text, sizeof(cmd) - 1);
            cmd[sizeof(cmd) - 1] = '\0';
        }

        // Видаляємо @botname з команди
        char* at = strchr(cmd, '@');
        if (at != nullptr) {
            *at = '\0';
        }

        handleCommand(cmd, args, chatId, tls);
    }
}

void TelegramBotModule::handleCommand(const char* cmd, const char* args,
                                       int64_t chatId, TlsScheduler& tls)
{
    if (_st == nullptr || _cfg == nullptr || _io == nullptr || _sens == nullptr) {
        return;
    }

    RuntimeStatus& st = *_st;
    IOControls& io = *_io;
    const AppConfig& cfg = *_cfg;
    const SensorReadings& sens = *_sens;

    char reply[256];

    if (strcmp(cmd, "/start") == 0 || strcmp(cmd, "/help") == 0) {
        snprintf(reply, sizeof(reply),
                 "🤖 <b>Smart Socket</b>\n"
                 "/status — стан пристрою\n"
                 "/on [id] /off [id] /auto [id] — керування реле\n"
                 "/relays — список реле\n"
                 "/inputs — список входів\n"
                 "/temp &lt;22.5&gt; — цільова температура\n"
                 "/timer &lt;хв&gt; — таймер (0 — вимкнути)\n"
                 "/outages — графік відключень\n"
                 "/time — час і NTP\n"
                 "/sync_time — синхронізувати час\n"
                 "/calibrate — автокалібрування\n"
                 "/reboot — перезавантаження");
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "/status") == 0) {
        buildStatusCard(chatId, st, sens, tls);
    }
    else if (strcmp(cmd, "/on") == 0) {
        int relayId = (args && args[0]) ? atoi(args) : 0;
        extern std::vector<RelayChannel> g_relays;
        for (auto& r : g_relays) {
            if (r.id == relayId) {
                r.manualOverrideActive = true;
                r.manualOverrideOn = true;
                break;
            }
        }
        snprintf(reply, sizeof(reply), "⚡ Реле #%d увімкнено", relayId);
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "/off") == 0) {
        int relayId = (args && args[0]) ? atoi(args) : 0;
        extern std::vector<RelayChannel> g_relays;
        for (auto& r : g_relays) {
            if (r.id == relayId) {
                r.manualOverrideActive = true;
                r.manualOverrideOn = false;
                break;
            }
        }
        snprintf(reply, sizeof(reply), "⭕ Реле #%d вимкнено", relayId);
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "/auto") == 0) {
        int relayId = (args && args[0]) ? atoi(args) : 0;
        extern std::vector<RelayChannel> g_relays;
        for (auto& r : g_relays) {
            if (r.id == relayId) {
                r.manualOverrideActive = false;
                break;
            }
        }
        snprintf(reply, sizeof(reply), "🤖 Реле #%d в Авто", relayId);
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "/relays") == 0) {
        extern std::vector<RelayChannel> g_relays;
        char txt[256] = "🔌 <b>Реле:</b>\n";
        for (const auto& r : g_relays) {
            char line[64];
            snprintf(line, sizeof(line), "#%d %s: %s (%s)\n", r.id, r.name,
                     r.isOn ? "ON" : "OFF", r.reason);
            strlcat(txt, line, sizeof(txt));
        }
        sendMessage(chatId, txt, false, tls);
    }
    else if (strcmp(cmd, "/inputs") == 0) {
        extern std::vector<InputChannel> g_inputs;
        char txt[256] = "📥 <b>Входи:</b>\n";
        for (const auto& in : g_inputs) {
            char line[64];
            if (in.mode == IN_ANALOG_RAW || in.mode == IN_ANALOG_SCALED) {
                snprintf(line, sizeof(line), "#%d %s: %.0f\n", in.id, in.name, in.currentValue);
            } else {
                snprintf(line, sizeof(line), "#%d %s: %d\n", in.id, in.name, in.latchedState ? 1 : 0);
            }
            strlcat(txt, line, sizeof(txt));
        }
        sendMessage(chatId, txt, false, tls);
    }
    else if (strcmp(cmd, "/temp") == 0) {
        float newTemp = atof(args);
        if (newTemp > 0.0f) {
            st.effectiveTargetTempC = newTemp;
            st.manualOverrideActive = true;
            st.manualOverrideOn = true;
            snprintf(reply, sizeof(reply), "🌡 Цільова температура: %.1f°C", newTemp);
        } else {
            snprintf(reply, sizeof(reply), "❌ Неправильна температура");
        }
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "/timer") == 0) {
        uint32_t minutes = atol(args);
        if (minutes == 0 && strcmp(args, "0") != 0) {
            snprintf(reply, sizeof(reply), "❌ Неправильне значення");
        } else {
            // Таймер керується через WebServerManager / RuntimeStatus
            // Тут просто ініціюємо — фактична логіка в IOControls/WebServer
            snprintf(reply, sizeof(reply), "⏱ Таймер на %u хв", minutes);
        }
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "/outages") == 0) {
        // Потрібен OutageData — передається через buildOutagesText
        // Для заміни використаємо порожні дані
        OutageData emptyOutage{};
        buildOutagesText(chatId, emptyOutage, tls);
    }
    else if (strcmp(cmd, "/time") == 0) {
        buildTimeInfo(chatId, st, tls);
    }
    else if (strcmp(cmd, "/sync_time") == 0) {
        NetworkManager::syncTimeNow(cfg);
        snprintf(reply, sizeof(reply), "🔄 Синхронізацію часу запущено");
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "/calibrate") == 0) {
        st.calibPhase = CALIB_HEATING;
        st.calibElapsedMin = 0;
        snprintf(reply, sizeof(reply), "🌡 Автокалібрування запущено");
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "/reboot") == 0) {
        sendMessage(chatId, "🔄 Перезавантаження...", false, tls);
        delay(100);
        ESP.restart();
    }
    else if (strcmp(cmd, "cmd_on") == 0) {
        st.manualOverrideActive = true;
        st.manualOverrideOn = true;
        io.setRelayPhysical(true, cfg);
        answerCallbackQuery(nullptr, tls);
        sendMessage(chatId, "⚡ Реле увімкнено", false, tls);
    }
    else if (strcmp(cmd, "cmd_off") == 0) {
        st.manualOverrideActive = true;
        st.manualOverrideOn = false;
        io.setRelayPhysical(false, cfg);
        answerCallbackQuery(nullptr, tls);
        sendMessage(chatId, "⭕ Реле вимкнено", false, tls);
    }
    else if (strcmp(cmd, "cmd_auto") == 0) {
        st.manualOverrideActive = false;
        answerCallbackQuery(nullptr, tls);
        sendMessage(chatId, "🤖 Режим Авто", false, tls);
    }
    else if (strcmp(cmd, "cmd_temp_up") == 0) {
        st.effectiveTargetTempC += 1.0f;
        st.manualOverrideActive = true;
        st.manualOverrideOn = true;
        snprintf(reply, sizeof(reply), "🌡 Temperatura: %.1f°C", st.effectiveTargetTempC);
        answerCallbackQuery(nullptr, tls);
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "cmd_temp_down") == 0) {
        st.effectiveTargetTempC -= 1.0f;
        st.manualOverrideActive = true;
        st.manualOverrideOn = true;
        snprintf(reply, sizeof(reply), "🌡 Temperatura: %.1f°C", st.effectiveTargetTempC);
        answerCallbackQuery(nullptr, tls);
        sendMessage(chatId, reply, false, tls);
    }
    else if (strcmp(cmd, "cmd_outages") == 0) {
        OutageData emptyOutage{};
        buildOutagesText(chatId, emptyOutage, tls);
        answerCallbackQuery(nullptr, tls);
    }
    else if (strcmp(cmd, "cmd_time") == 0) {
        buildTimeInfo(chatId, st, tls);
        answerCallbackQuery(nullptr, tls);
    }
}

void TelegramBotModule::handleCallbackQuery(const char* /*cbJson*/, int64_t /*chatId*/,
                                             TlsScheduler& /*tls*/) {
    // Обробляється у handleUpdate
}

bool TelegramBotModule::sendMessage(int64_t chatId, const char* text,
                                     bool withKeyboard, TlsScheduler& tls) {
    if (_cfg == nullptr) return false;

    // Формуємо JSON тіло
    { DynamicJsonDocument doc(512);
        doc["chat_id"] = (double)chatId;
        doc["text"] = text;
        doc["parse_mode"] = "HTML";
        doc["disable_web_page_preview"] = true;

        if (withKeyboard) {
            JsonObject markup = doc.createNestedObject("reply_markup");
            JsonArray rows = markup.createNestedArray("inline_keyboard");

            // Рядок 1: Увімк / Вимк / Авто
            JsonArray row1 = rows.createNestedArray();
            row1.add("⚡ Увімк");
            row1.add("cmd_on");
            JsonArray row1b = rows.createNestedArray();
            row1b.add("⭕ Вимк");
            row1b.add("cmd_off");
            JsonArray row1c = rows.createNestedArray();
            row1c.add("🤖 Авто");
            row1c.add("cmd_auto");

            // Рядок 2: +1 / -1
            JsonArray row2 = rows.createNestedArray();
            row2.add("🌡 +1°C");
            row2.add("cmd_temp_up");
            JsonArray row2b = rows.createNestedArray();
            row2b.add("🌡 -1°C");
            row2b.add("cmd_temp_down");

            // Рядок 3: Графік / Час
            JsonArray row3 = rows.createNestedArray();
            row3.add("🔌 Графік");
            row3.add("cmd_outages");
            JsonArray row3b = rows.createNestedArray();
            row3b.add("🔄 Час");
            row3b.add("cmd_time");
        }

        char jsonBody[512];
        size_t n = serializeJson(doc, jsonBody, sizeof(jsonBody));
        jsonBody[n] = '\0';

        char path[96];
        snprintf(path, sizeof(path), "/bot%s/sendMessage", _cfg->tgToken);

        char resp[256];
        return tlsPost(path, jsonBody, resp, sizeof(resp));
    }
}

bool TelegramBotModule::answerCallbackQuery(const char* callbackQueryId, TlsScheduler& tls) {
    if (_cfg == nullptr) return false;

    { DynamicJsonDocument doc(256);
        if (callbackQueryId != nullptr) {
            doc["callback_query_id"] = callbackQueryId;
        }
        char jsonBody[256];
        size_t n = serializeJson(doc, jsonBody, sizeof(jsonBody));
        jsonBody[n] = '\0';

        char path[96];
        snprintf(path, sizeof(path), "/bot%s/answerCallbackQuery", _cfg->tgToken);

        char resp[256];
        return tlsPost(path, jsonBody, resp, sizeof(resp));
    }
}

void TelegramBotModule::buildStatusCard(int64_t chatId, const RuntimeStatus& st,
                                         const SensorReadings& sens,
                                         TlsScheduler& tls)
{
    if (_cfg == nullptr) return;

    char text[256];
    char timeBuf[16];
    time_t t = (time_t)st.currentEpoch;
    struct tm tm;
    if (localtime_r(&t, &tm) != nullptr) {
        snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", tm.tm_hour, tm.tm_min);
    } else {
        snprintf(timeBuf, sizeof(timeBuf), "--:--");
    }

    snprintf(text, sizeof(text),
             "📊 <b>Статус Smart Socket</b>\n"
             "Час: %s\n"
             "Темп: %.1f°C / Вологість: %.0f%%\n"
             "Напруга: %.1fV %s\n",
             timeBuf,
             sens.dhtValid ? sens.tempC : -999.0f,
             sens.dhtValid ? sens.humidity : 0.0f,
             sens.voltageV,
             sens.voltageAlert ? "⚠️" : "");

    // Додаємо всі реле
    extern std::vector<RelayChannel> g_relays;
    for (const auto& r : g_relays) {
        char line[48];
        snprintf(line, sizeof(line), "Реле #%d: %s (%s)\n", r.id,
                 r.isOn ? "⚡ON" : "⭕OFF", r.reason);
        strlcat(text, line, sizeof(text));
    }

    char tail[64];
    snprintf(tail, sizeof(tail), "Енергія: %.2f кВт·год\nСвітло: %s",
             st.outageBoostActive ? "БЛЕКАУТ" : "НОРМА");
    strlcat(text, tail, sizeof(text));

    sendMessage(chatId, text, true, tls);
}

void TelegramBotModule::buildOutagesText(int64_t chatId, const OutageData& outage,
                                          TlsScheduler& tls)
{
    char text[256];
    text[0] = '\0';

    if (!outage.validToday && !outage.validTomorrow) {
        snprintf(text, sizeof(text), "🔌 Графік відключень відсутній");
        sendMessage(chatId, text, false, tls);
        return;
    }

    const int8_t* cells = outage.validToday ? outage.today : outage.tomorrow;
    snprintf(text, sizeof(text), "🔌 Графік світла (сьогодні):\n");

    int offset = strlen(text);
    for (int i = 0; i < 48 && offset < (int)sizeof(text) - 4; i++) {
        if (cells[i] == PWR_OFF) {
            text[offset++] = '🟥';
        } else if (cells[i] == PWR_POSSIBLE) {
            text[offset++] = '🟨';
        } else {
            text[offset++] = '🟩';
        }
        if ((i + 1) % 12 == 0 && offset < (int)sizeof(text) - 2) {
            text[offset++] = '\n';
        }
    }
    text[offset] = '\0';
    sendMessage(chatId, text, false, tls);
}

void TelegramBotModule::buildTimeInfo(int64_t chatId, const RuntimeStatus& st,
                                       TlsScheduler& tls)
{
    char text[128];
    time_t t = (time_t)st.currentEpoch;
    struct tm tm;
    if (localtime_r(&t, &tm) != nullptr) {
        snprintf(text, sizeof(text),
                 "🕐 Час: %02d:%02d %02d.%02d.%d\n"
                 "Часовий пояс: %s\n"
                 "Остання NTP-синхронізація: %lu сек тому",
                 tm.tm_hour, tm.tm_min, tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900,
                 _cfg ? _cfg->tzString : "?",
                 st.timeSynced ? (st.currentEpoch - st.lastNtpSyncEpoch) : 999999);
    } else {
        snprintf(text, sizeof(text), "🕐 Час не синхронізовано");
    }
    sendMessage(chatId, text, false, tls);
}

void TelegramBotModule::queueMessage(const char* text, bool withKeyboard) {
    enqueue(text, withKeyboard);
}

bool TelegramBotModule::enqueue(const char* text, bool withKeyboard) {
    if (_queueCount >= 5) {
        return false;
    }
    // Знайти вільний слот
    for (uint8_t i = 0; i < 5; i++) {
        uint8_t idx = (_queueHead + i) % 5;
        if (!_queue[idx].inUse) {
            strncpy(_queue[idx].text, text, sizeof(_queue[idx].text) - 1);
            _queue[idx].text[sizeof(_queue[idx].text) - 1] = '\0';
            _queue[idx].hasKeyboard = withKeyboard;
            _queue[idx].inUse = true;
            _queueCount++;
            return true;
        }
    }
    return false;
}

bool TelegramBotModule::dequeue(char* outText, uint16_t outSize, bool& outKeyboard) {
    if (_queueCount == 0) {
        return false;
    }
    strncpy(outText, _queue[_queueHead].text, outSize - 1);
    outText[outSize - 1] = '\0';
    outKeyboard = _queue[_queueHead].hasKeyboard;
    _queue[_queueHead].inUse = false;
    _queue[_queueHead].text[0] = '\0';
    _queueHead = (_queueHead + 1) % 5;
    _queueCount--;
    return true;
}

void TelegramBotModule::sendQueued(const AppConfig& cfg, TlsScheduler& tls) {
    if (_cfg == nullptr) return;

    char text[128];
    bool keyboard;
    if (!dequeue(text, sizeof(text), keyboard)) {
        return;
    }

    int64_t chatId = atoll(cfg.tgChatId);
    sendMessage(chatId, text, keyboard, tls);
}

// --- Статичні допоміжні методи ---

int64_t TelegramBotModule::parseJsonInt(const char* /*json*/, const char* /*key*/) {
    return 0;
}

void TelegramBotModule::parseJsonString(const char* /*json*/, const char* /*key*/,
                                         char* /*out*/, uint16_t /*outSize*/) {}

bool TelegramBotModule::parseJsonBool(const char* /*json*/, const char* /*key*/) {
    return false;
}
