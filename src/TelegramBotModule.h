#ifndef TELEGRAM_BOT_MODULE_H
#define TELEGRAM_BOT_MODULE_H

#include <Arduino.h>
#include "DataModels.h"

class TlsScheduler;
class SensorsManager;
class IOControls;
class NetworkManager;

struct TgQueuedMessage {
    char text[128];
    bool hasKeyboard;
    bool inUse;
};

class TelegramBotModule {
public:
    TelegramBotModule();
    ~TelegramBotModule();

    // Ініціалізація (посилання на TlsScheduler — єдиний WiFiClientSecure).
    void begin(const AppConfig& cfg, TlsScheduler& tls);

    // Неблокуючий тик: опитує getUpdates раз на 5000 мс, висилає чергу повідомлень.
    void tick(uint32_t nowMs, const AppConfig& cfg, RuntimeStatus& st,
              const SensorReadings& sens, IOControls& ioCtrl,
              TlsScheduler& tls, NetworkManager& net);

    // Додати повідомлення у вихідну чергу (макс 5).
    void queueMessage(const char* text, bool withKeyboard = false);

private:    TlsScheduler* _tls = nullptr;
    NetworkManager* _net = nullptr;
    RuntimeStatus* _st = nullptr;
    IOControls* _io = nullptr;
    const AppConfig* _cfg = nullptr;
    const SensorReadings* _sens = nullptr;

    bool _enabled = false;
    bool _initialized = false;
    uint32_t _lastPollMs = 0;
    uint32_t _lastStartupMsgMs = 0;
    int64_t _lastUpdateId = 0;

    TgQueuedMessage _queue[5];
    uint8_t _queueHead = 0;
    uint8_t _queueCount = 0;

    // HTTPS через TlsScheduler
    bool tlsGet(const char* path, char* respBuf, uint16_t respSize);
    bool tlsPost(const char* path, const char* jsonBody, char* respBuf, uint16_t respSize);

    // Telegram API
    bool pollUpdates(const AppConfig& cfg, RuntimeStatus& st, IOControls& ioCtrl,
                     TlsScheduler& tls, NetworkManager& net);
    void handleUpdate(const char* updateJson, const AppConfig& cfg,
                      RuntimeStatus& st, IOControls& ioCtrl, TlsScheduler& tls);
    void handleCommand(const char* cmd, const char* args, int64_t chatId,
                       TlsScheduler& tls);
    void handleCallbackQuery(const char* cbJson, int64_t chatId,
                             TlsScheduler& tls);

    // Надсилання
    bool sendMessage(int64_t chatId, const char* text, bool withKeyboard, TlsScheduler& tls);
    bool answerCallbackQuery(const char* callbackQueryId, TlsScheduler& tls);

    // Формування відповідей
    void buildStatusCard(int64_t chatId, const RuntimeStatus& st,
                         const SensorReadings& sens, TlsScheduler& tls);
    void buildOutagesText(int64_t chatId, const OutageData& outage, TlsScheduler& tls);
    void buildTimeInfo(int64_t chatId, const RuntimeStatus& st, TlsScheduler& tls);

    // Черга
    bool enqueue(const char* text, bool withKeyboard);
    bool dequeue(char* outText, uint16_t outSize, bool& outKeyboard);
    void sendQueued(const AppConfig& cfg, TlsScheduler& tls);

    // Допоміжні
    static int64_t parseJsonInt(const char* json, const char* key);
    static void parseJsonString(const char* json, const char* key, char* out, uint16_t outSize);
    static bool parseJsonBool(const char* json, const char* key);
};

#endif // TELEGRAM_BOT_MODULE_H
