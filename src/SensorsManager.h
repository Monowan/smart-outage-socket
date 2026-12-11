#ifndef SENSORSMANAGER_H
#define SENSORSMANAGER_H

#include <Arduino.h>
#include <DHT.h>
#include "DataModels.h"
#include "ConfigPins.h"

class SensorsManager {
public:
    SensorsManager();

    void begin(const AppConfig& cfg, SensorReadings& out);
    void reinitDht(uint8_t dhtType);

    void tick(uint32_t nowMs, const AppConfig& cfg, SensorReadings& out);

    static float calibrateVoltageFactor(float actualMultimeterV, const SensorReadings& out);

private:
    DHT* _dht;
    uint8_t _dhtType;
    uint32_t _lastDhtMs;
    float _emaAdcVolt;
    bool _emaInitialized;
    uint32_t _lastVoltMs;
    uint8_t _voltSampleIdx;
    uint16_t _voltSamples[16];
    uint32_t _voltageOutOfRangeSinceMs;

    void _readDht(const AppConfig& cfg, SensorReadings& out);
    void _readVoltage(const AppConfig& cfg, SensorReadings& out);
    void _applyVoltageProtection(const AppConfig& cfg, uint32_t nowMs, SensorReadings& out);
};

#endif // SENSORSMANAGER_H
