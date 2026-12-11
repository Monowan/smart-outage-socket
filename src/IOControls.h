#ifndef IOCONTROLS_H
#define IOCONTROLS_H

#include <Arduino.h>
#include "DataModels.h"
#include "ConfigPins.h"
#include <vector>

enum ButtonEvent : uint8_t {
    BTN_NONE = 0,
    BTN_SHORT_PRESS,
    BTN_DOUBLE_PRESS,
    BTN_LONG_3S,
    BTN_LONG_10S
};

enum LedPattern : uint8_t {
    LED_IDLE_OFF = 0,
    LED_RELAY_ON,
    LED_CALIBRATING,
    LED_AP_MODE,
    LED_ALERT_FAST
};

class IOControls {
public:
    void begin(const AppConfig& cfg);
    ButtonEvent pollButton(uint32_t nowMs);
    void setRelayPhysical(bool on, const AppConfig& cfg);
    void updateLed(uint32_t nowMs, const RuntimeStatus& st, const SensorReadings& sens);

    // 14B-2: Динамічні канали
    static bool isValidGpio(int8_t pin, bool analog = false);
    static bool isPinBusy(int8_t pin, const AppConfig& cfg);
    void initDynamicChannels(const std::vector<RelayChannel>& relays, const std::vector<InputChannel>& inputs, const AppConfig& cfg);
    void setRelayPinPhysical(const RelayChannel& ch, bool on);
    void pollDynamicInputs(uint32_t nowMs, std::vector<InputChannel>& inputs, SensorReadings& sens);
};

#endif // IOCONTROLS_H
