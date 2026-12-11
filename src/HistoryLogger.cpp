#include "HistoryLogger.h"

HistoryLogger::HistoryLogger() {}

void HistoryLogger::begin() {
    if (!_initialized) {
        if (!_buf) {
            _buf = (HistoryPoint*)malloc(sizeof(HistoryPoint) * HISTORY_CAPACITY);
            _allocOk = (_buf != nullptr);
        }
        if (_allocOk && LittleFS.begin()) {
            loadFromFile();
        }
        _initialized = true;
        _lastWriteMs = 0;
        _lastSaveMs = 0;
        resetAccumulators();
    }
}

void HistoryLogger::resetAccumulators() {
    _sumTemp = 0.0f;
    _sumHum = 0.0f;
    _sumVolt = 0.0f;
    _countSamples = 0;
    _relayOnSeconds = 0;
}

void HistoryLogger::tick(uint32_t nowMs, uint32_t nowEpoch, const SensorReadings& sens, bool relayOn) {
    // Перший запуск: ініціалізуємо _lastWriteMs поточним часом
    if (_lastWriteMs == 0) {
        _lastWriteMs = nowMs;
        _lastSaveMs = nowMs;
    }

    // Накопичуємо за секунду
    if (sens.dhtValid) {
        _sumTemp += sens.tempC;
        _sumHum += sens.humidity;
    }
    _sumVolt += sens.voltageV;
    _countSamples++;
    if (relayOn) {
        _relayOnSeconds++;
    }

    // Чи є час записати нову точку?
    uint32_t intervalMs = (_count == 0) ? FIRST_INTERVAL_MS : INTERVAL_MS;
    if (nowMs - _lastWriteMs >= intervalMs) {
        uint32_t epoch = nowEpoch;
        writePoint(epoch);
        _lastWriteMs = nowMs;
        resetAccumulators();
    }

    // Збереження у файл кожні 60 хв
    if (nowMs - _lastSaveMs >= SAVE_INTERVAL_MS) {
        saveToFile();
        _lastSaveMs = nowMs;
    }
}

void HistoryLogger::writePoint(uint32_t epoch) {
    HistoryPoint p;
    p.epoch = epoch;

    if (_countSamples > 0) {
        p.tempX10 = (int16_t)(_sumTemp / _countSamples * 10.0f);
        p.hum = (uint8_t)(_sumHum / _countSamples);
        p.voltX10 = (uint16_t)(_sumVolt / _countSamples * 10.0f);
    } else {
        p.tempX10 = 0;
        p.hum = 0;
        p.voltX10 = 0;
    }

    p.relayPct = (_countSamples > 0) ? (uint8_t)((_relayOnSeconds * 100) / _countSamples) : 0;

    _buf[_head] = p;
    _head = (_head + 1) % HISTORY_CAPACITY;
    if (_count < HISTORY_CAPACITY) {
        _count++;
    }
}

void HistoryLogger::saveToFile() {
    File f = LittleFS.open(HISTORY_FILE, "w");
    if (!f) {
        return;
    }
    f.write((const uint8_t*)_buf, sizeof(HistoryPoint) * _count);
    f.close();
}

void HistoryLogger::loadFromFile() {
    File f = LittleFS.open(HISTORY_FILE, "r");
    if (!f) {
        return;
    }
    size_t fileSize = f.size();
    uint16_t pointsToRead = (uint16_t)(fileSize / sizeof(HistoryPoint));
    if (pointsToRead > HISTORY_CAPACITY) {
        pointsToRead = HISTORY_CAPACITY;
    }
    if (pointsToRead > 0) {
        f.read((uint8_t*)_buf, sizeof(HistoryPoint) * pointsToRead);
        _head = pointsToRead % HISTORY_CAPACITY;
        _count = pointsToRead;
    }
    f.close();
}

void HistoryLogger::streamJson(Print& out) {
    out.print(F("{\"t\":["));
    for (uint16_t i = 0; i < _count; i++) {
        uint16_t idx = (i < _head) ? (HISTORY_CAPACITY - _head + i) : (i - _head);
        if (i > 0) out.print(',');
        out.print(_buf[idx].epoch);
    }
    out.print(F("],\"temp\":["));
    for (uint16_t i = 0; i < _count; i++) {
        uint16_t idx = (i < _head) ? (HISTORY_CAPACITY - _head + i) : (i - _head);
        if (i > 0) out.print(',');
        out.print(_buf[idx].tempX10 / 10.0f, 1);
    }
    out.print(F("],\"hum\":["));
    for (uint16_t i = 0; i < _count; i++) {
        uint16_t idx = (i < _head) ? (HISTORY_CAPACITY - _head + i) : (i - _head);
        if (i > 0) out.print(',');
        out.print(_buf[idx].hum);
    }
    out.print(F("],\"volt\":["));
    for (uint16_t i = 0; i < _count; i++) {
        uint16_t idx = (i < _head) ? (HISTORY_CAPACITY - _head + i) : (i - _head);
        if (i > 0) out.print(',');
        out.print(_buf[idx].voltX10 / 10.0f, 1);
    }
    out.print(F("],\"duty\":["));
    for (uint16_t i = 0; i < _count; i++) {
        uint16_t idx = (i < _head) ? (HISTORY_CAPACITY - _head + i) : (i - _head);
        if (i > 0) out.print(',');
        out.print(_buf[idx].relayPct);
    }
    out.print(F("]}"));
}

void HistoryLogger::streamCsv(Print& out) {
    out.print(F("epoch,temp_c,humidity_pct,voltage_v,relay_duty_pct\n"));
    for (uint16_t i = 0; i < _count; i++) {
        uint16_t idx = (i < _head) ? (HISTORY_CAPACITY - _head + i) : (i - _head);
        char line[96];
        snprintf(line, sizeof(line), "%lu,%.1f,%u,%.1f,%u\n",
                 (unsigned long)_buf[idx].epoch,
                 _buf[idx].tempX10 / 10.0f,
                 _buf[idx].hum,
                 _buf[idx].voltX10 / 10.0f,
                 _buf[idx].relayPct);
        out.print(line);
    }
}

uint8_t HistoryLogger::getLastSparklineTemps(float* outArr, uint8_t maxCount) const {
    uint8_t n = (_count < maxCount) ? _count : maxCount;
    for (uint8_t i = 0; i < n; i++) {
        // idти з кінця буфера (останні точки)
        int16_t pos = (int16_t)_count - 1 - (int16_t)i;
        if (pos < 0) break;
        uint16_t idx = (pos < _head) ? (HISTORY_CAPACITY - _head + pos) : (pos - _head);
        outArr[i] = _buf[idx].tempX10 / 10.0f;
    }
    return n;
}
