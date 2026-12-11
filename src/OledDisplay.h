#ifndef OLED_DISPLAY_H
#define OLED_DISPLAY_H

#include <Arduino.h>
#include "DataModels.h"
#include "HistoryLogger.h"

#ifdef OLED_ENABLED
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#endif

#define OLED_WIDTH  128
#define OLED_HEIGHT 64
#define OLED_RESET  -1

class Adafruit_SSD1306;

class OledDisplay {
public:
    OledDisplay();
    ~OledDisplay();

    void begin(const AppConfig& cfg);
    void tick(uint32_t nowMs, const AppConfig& cfg,
              const RuntimeStatus& st, const SensorReadings& sens,
              const HistoryLogger& history, const OutageData& outage);
    void wakeUp(uint32_t nowMs);
    void nextPage(uint32_t nowMs);

    bool isPresent() const { return _present; }
    bool isOn() const { return _displayOn; }
    uint8_t page() const { return _page; }

private:
    Adafruit_SSD1306* _display;
    bool _present;
    bool _displayOn;
    uint8_t _page;
    uint32_t _lastWakeMs;
    uint32_t _lastDrawMs;
    uint32_t _rotateMs;
    bool _needsRedraw;

    void drawScreen0(const AppConfig& cfg, const RuntimeStatus& st, const SensorReadings& sens);
    void drawScreen1(const AppConfig& cfg, const RuntimeStatus& st, const SensorReadings& sens, const OutageData& outage);
    void drawScreen2(const AppConfig& cfg, const RuntimeStatus& st, const SensorReadings& sens, const HistoryLogger& history);
    void drawScreen3(const AppConfig& cfg, const RuntimeStatus& st, const SensorReadings& sens);
    void drawScreen4(const AppConfig& cfg, const RuntimeStatus& st, const SensorReadings& sens);
    void drawScreen5(const AppConfig& cfg, const RuntimeStatus& st, const SensorReadings& sens);
    void drawOverlayAlert(const SensorReadings& sens);
    void drawOverlayAp(const AppConfig& cfg, const RuntimeStatus& st);
    void drawNow(const AppConfig& cfg, const RuntimeStatus& st, const SensorReadings& sens,
                 const HistoryLogger& history, const OutageData& outage);
    void drawClock(uint32_t epoch, int16_t x, int16_t y);
    void drawNextEvent(const OutageData& outage, uint32_t epoch, int16_t x, int16_t y);
    void powerOn();
    void powerOff();
};

#endif // OLED_DISPLAY_H
