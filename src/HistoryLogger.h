#ifndef HISTORYLOGGER_H
#define HISTORYLOGGER_H

#include <Arduino.h>
#include <LittleFS.h>
#include "DataModels.h"

class HistoryLogger {
public:
    HistoryLogger();

    // Ініціалізація LittleFS та завантаження буфера з /history.bin.
    void begin();

    // Неблокуючий тик: накопичує за секунди, пише HistoryPoint кожні 10 хв (або при першому старті через 60 сек).
    // Зберігає буфер у файл кожні 60 хв.
    void tick(uint32_t nowMs, uint32_t nowEpoch, const SensorReadings& sens, bool relayOn);

    // Потоковий вивід JSON масивів у Print (без великих буферів у RAM).
    void streamJson(Print& out);

    // Потоковий вивід CSV у Print.
    void streamCsv(Print& out);

    // Фіксує зміни станів усіх реле для таймлайнів веб-дашборда.
    void trackRelays(uint32_t nowEpoch, const std::vector<RelayChannel>& relays);

    // Потоковий вивід JSON-масиву перемикань реле.
    void streamRelayEvents(Print& out) const;

    // Останні maxCount температур для sparkline (у °C, як float).
    uint8_t getLastSparklineTemps(float* outArr, uint8_t maxCount) const;

    // Кількість валідних точок у буфері.
    uint16_t count() const { return _count; }

private:
    static constexpr uint32_t INTERVAL_MS = 600000UL;      // 10 хв між точками
    static constexpr uint32_t FIRST_INTERVAL_MS = 60000UL; // перша точка через 60 сек
    static constexpr uint32_t SAVE_INTERVAL_MS = 3600000UL; // збереження у файл кожні 60 хв
    static constexpr const char* HISTORY_FILE = "/history.bin";

    HistoryPoint* _buf = nullptr; // alokовано у begin() через malloc
    uint16_t _head = 0;           // індекс наступного запису
    uint16_t _count = 0;          // кількість валідних точок
    uint32_t _lastWriteMs = 0;
    uint32_t _lastSaveMs = 0;
    bool _initialized = false;
    bool _allocOk = false;

    struct RelayEvent {
        uint32_t epoch;
        uint8_t relayId;
        bool isOn;
    };
    static constexpr uint8_t RELAY_EVENT_CAPACITY = 96;
    static constexpr uint8_t MAX_TRACKED_RELAYS = 16;
    RelayEvent _relayEvents[RELAY_EVENT_CAPACITY];
    uint8_t _relayEventHead = 0;
    uint8_t _relayEventCount = 0;
    uint8_t _trackedRelayIds[MAX_TRACKED_RELAYS];
    bool _trackedRelayStates[MAX_TRACKED_RELAYS];
    bool _trackedRelayValid[MAX_TRACKED_RELAYS];

    // Акумулятори між точками (за одну секунду)
    float _sumTemp = 0.0f;
    float _sumHum = 0.0f;
    float _sumVolt = 0.0f;
    uint16_t _countSamples = 0;
    uint16_t _relayOnSeconds = 0;

    void writePoint(uint32_t epoch);
    void saveToFile();
    void loadFromFile();
    void resetAccumulators();
};

#endif // HISTORYLOGGER_H
