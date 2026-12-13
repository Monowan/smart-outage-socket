#include <Arduino.h>
#include <DHT.h>
#include "SensorsManager.h"
#include "ConfigPins.h"
#include "DataModels.h"
#include "PlatformCompat.h"

#define DHT_READ_INTERVAL_MS 3000u
#define VOLT_READ_INTERVAL_MS 200u
#define VOLT_SAMPLE_COUNT 16u
#define VOLT_TRIM_COUNT 2u
#define VOLT_PROTECTION_DELAY_MS 1000u
#define VOLT_ALERT_CLEAR_MS 5000u
#define VOLT_SAFE_MARGIN_V 5.0f
// ADC константи виносяться в PlatformCompat/ConfigPins
#define ADC_MAX       platAdcMax()
#define ADC_REF_V     platAdcRefV()

SensorsManager::SensorsManager()
    : _dht(nullptr)
    , _dhtType(DHT11)
    , _lastDhtMs(0)
    , _emaAdcVolt(0.0f)
    , _emaInitialized(false)
    , _lastVoltMs(0)
    , _voltSampleIdx(0)
    , _voltageOutOfRangeSinceMs(0)
{
    for (int i = 0; i < 16; i++) {
        _voltSamples[i] = 0;
    }
}

void SensorsManager::begin(const AppConfig& cfg, SensorReadings& out) {
    _dhtType = (cfg.dhtType == 22) ? DHT22 : DHT11;
    if (_dht != nullptr) {
        delete _dht;
        _dht = nullptr;
    }
    if (cfg.dhtEnabled) {
        _dht = new DHT(PIN_DHT, _dhtType);
        if (_dht != nullptr) {
            _dht->begin();
        }
    }

#if defined(ESP32)
    // ESP32 ADC: налаштування атенюації для коректного діапазону 0..3.3В
    analogSetPinAttenuation(PIN_ADC_VOLT, ADC_11db);
#endif

    _lastDhtMs = 0;
    _emaInitialized = false;
    _emaAdcVolt = 0.0f;
    _lastVoltMs = 0;
    _voltSampleIdx = 0;
    _voltageOutOfRangeSinceMs = 0;

    out.dhtValid = false;
    out.dhtFailCount = 0;
    out.tempC = 0.0f;
    out.humidity = 0.0f;
    out.voltageAlert = false;
    out.voltageOutOfRangeSinceMs = 0;
    out.rawAdcVolt = 0.0f;
    out.voltageV = 0.0f;
}

void SensorsManager::reinitDht(uint8_t dhtType) {
    _dhtType = (dhtType == 22) ? DHT22 : DHT11;
    if (_dht != nullptr) {
        delete _dht;
    }
    _dht = new DHT(PIN_DHT, _dhtType);
    _dht->begin();
    _lastDhtMs = 0;
}

static void _sortUint16(uint16_t* arr, uint8_t n) {
    for (uint8_t i = 1; i < n; i++) {
        uint16_t key = arr[i];
        int8_t j = i - 1;
        while (j >= 0 && arr[j] > key) {
            arr[j + 1] = arr[j];
            j--;
        }
        arr[j + 1] = key;
    }
}

void SensorsManager::_readDht(const AppConfig& cfg, SensorReadings& out) {
    if (!cfg.dhtEnabled) {
        out.dhtValid = false;
        return;
    }
    uint32_t now = millis();
    if (now - _lastDhtMs < DHT_READ_INTERVAL_MS) {
        return;
    }
    _lastDhtMs = now;

    if (_dht == nullptr) {
        out.dhtValid = false;
        return;
    }

    float t = _dht->readTemperature();
    float h = _dht->readHumidity();

    if (isnan(t) || isnan(h) || t < -40.0f || t > 85.0f) {
        if (out.dhtFailCount < 255) {
            out.dhtFailCount++;
        }
        if (out.dhtFailCount >= 10) {
            out.dhtValid = false;
        }
        return;
    }

    out.tempC = t + cfg.tempOffsetC;
    out.humidity = constrain(h + cfg.humOffset, 0.0f, 100.0f);
    out.dhtFailCount = 0;
    out.dhtValid = true;
}

void SensorsManager::_readVoltage(const AppConfig& cfg, SensorReadings& out) {
    uint32_t now = millis();
    if (now - _lastVoltMs < VOLT_READ_INTERVAL_MS) {
        return;
    }
    _lastVoltMs = now;

    for (uint8_t i = 0; i < VOLT_SAMPLE_COUNT; i++) {
        _voltSamples[i] = analogRead(PIN_ADC_VOLT);
        delayMicroseconds(100);
    }

    uint16_t sorted[16];
    for (int i = 0; i < 16; i++) {
        sorted[i] = _voltSamples[i];
    }
    _sortUint16(sorted, VOLT_SAMPLE_COUNT);

    uint32_t sum = 0;
    uint8_t count = 0;
    for (uint8_t i = VOLT_TRIM_COUNT; i < VOLT_SAMPLE_COUNT - VOLT_TRIM_COUNT; i++) {
        sum += sorted[i];
        count++;
    }

    float avgRaw = static_cast<float>(sum) / static_cast<float>(count);
    float pinV = (avgRaw / ADC_MAX) * ADC_REF_V;

    if (!_emaInitialized) {
        _emaAdcVolt = pinV;
        _emaInitialized = true;
    } else {
        _emaAdcVolt = 0.2f * pinV + 0.8f * _emaAdcVolt;
    }

    out.rawAdcVolt = _emaAdcVolt;
    out.voltageV = _emaAdcVolt * cfg.voltCalibFactor;
    out.rawAdcValue = (uint16_t)avgRaw;
}

void SensorsManager::_applyVoltageProtection(const AppConfig& cfg, uint32_t nowMs, SensorReadings& out) {
    if (!cfg.voltProtectEnabled) {
        out.voltageAlert = false;
        out.voltageOutOfRangeSinceMs = 0;
        return;
    }

    float v = out.voltageV;
    bool outOfRange = (v < cfg.voltMinV || v > cfg.voltMaxV);
    bool inSafeWindow = (v >= cfg.voltMinV + VOLT_SAFE_MARGIN_V) && (v <= cfg.voltMaxV - VOLT_SAFE_MARGIN_V);

    if (outOfRange) {
        if (_voltageOutOfRangeSinceMs == 0) {
            _voltageOutOfRangeSinceMs = nowMs;
        }
        if (nowMs - _voltageOutOfRangeSinceMs >= VOLT_PROTECTION_DELAY_MS) {
            out.voltageAlert = true;
        }
        out.voltageOutOfRangeSinceMs = _voltageOutOfRangeSinceMs;
    } else if (inSafeWindow) {
        _voltageOutOfRangeSinceMs = 0;
        if (out.voltageAlert) {
            out.voltageAlert = false;
        }
    }

    out.voltageOutOfRangeSinceMs = _voltageOutOfRangeSinceMs;
}

void SensorsManager::tick(uint32_t nowMs, const AppConfig& cfg, SensorReadings& out) {
    _readDht(cfg, out);
    _readVoltage(cfg, out);
    _applyVoltageProtection(cfg, nowMs, out);
}

float SensorsManager::calibrateVoltageFactor(float actualMultimeterV, const SensorReadings& out) {
    if (out.rawAdcVolt > 0.05f && actualMultimeterV > 1.0f) {
        return actualMultimeterV / out.rawAdcVolt;
    }
    return 1.0f;
}
