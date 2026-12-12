#include <Arduino.h>
#include "IOControls.h"
#include "ConfigPins.h"
#include "DataModels.h"
#include "PlatformCompat.h"

#define BTN_DEBOUNCE_MS 40u
#define BTN_SHORT_MIN_MS 40u
#define BTN_SHORT_MAX_MS 800u
#define BTN_DOUBLE_WINDOW_MS 350u
#define BTN_LONG_3S_MS 3000u
#define BTN_LONG_10S_MS 10000u

#define LED_PULSE_WIDTH_MS 50u
#define LED_IDLE_PERIOD_MS 3000u
#define LED_ALERT_PERIOD_MS 150u
#define LED_CALIB_PERIOD_MS 500u
#define LED_AP_CYCLE_MS 2000u
#define LED_AP_PULSE1_MS 100u
#define LED_AP_PULSE2_START_MS 200u
#define LED_AP_PULSE2_END_MS 300u

void IOControls::begin(const AppConfig& cfg) {
    pinMode(PIN_RELAY, OUTPUT);
    setRelayPhysical(false, cfg); // безпечний старт — реле вимкнене
    pinMode(PIN_BUTTON, INPUT_PULLUP);
    pinMode(PIN_LED, OUTPUT);
    digitalWrite(PIN_LED, LOW);
}

ButtonEvent IOControls::pollButton(uint32_t nowMs) {
    static uint8_t _btnLastState = HIGH;
    static uint32_t _btnPressedMs = 0;
    static bool _long10Fired = false;
    static bool _waitingForSecond = false;
    static uint32_t _firstPressReleaseMs = 0;
    static uint8_t _debounceState = HIGH;
    static uint32_t _debounceMs = 0;

    ButtonEvent event = BTN_NONE;

    uint8_t rawState = digitalRead(PIN_BUTTON);

    // Антидребезг 40 мс
    if (rawState != _debounceState) {
        _debounceState = rawState;
        _debounceMs = nowMs;
    }

    // Якщо ще в інтервалі дребезгу — ніякої події
    if (nowMs - _debounceMs < BTN_DEBOUNCE_MS) {
        return BTN_NONE;
    }

    uint8_t stableState = _debounceState;
    bool pressed = (stableState == LOW); // Active-LOW

    if (_waitingForSecond) {
        // Чекаємо на друге натискання в рамках 350 мс вікна
        if (pressed && !_btnLastState) {
            _waitingForSecond = false;
            event = BTN_DOUBLE_PRESS;
        } else if (nowMs - _firstPressReleaseMs >= BTN_DOUBLE_WINDOW_MS) {
            _waitingForSecond = false;
            event = BTN_SHORT_PRESS;
        }
    } else {
        if (pressed && !_btnLastState) {
            // Кнопка тільки що натиснута
            _btnPressedMs = nowMs;
            _long10Fired = false;
        } else if (!pressed && _btnLastState) {
            // Кнопка тільки що відпущена
            uint32_t duration = nowMs - _btnPressedMs;
            if (duration >= BTN_SHORT_MIN_MS) {
                if (duration >= BTN_LONG_3S_MS && duration < BTN_LONG_10S_MS) {
                    event = BTN_LONG_3S;
                } else if (duration >= BTN_SHORT_MIN_MS && duration <= BTN_SHORT_MAX_MS) {
                    _waitingForSecond = true;
                    _firstPressReleaseMs = nowMs;
                }
            }
        }
    }

    _btnLastState = stableState;

    if (event == BTN_LONG_10S) {
        _long10Fired = true;
    }

    return event;
}

void IOControls::setRelayPhysical(bool on, const AppConfig& cfg) {
    (void)cfg;
    digitalWrite(PIN_RELAY, on ? HIGH : LOW);
}

// ============================================================
// LED керування — updateLed (викликається з main loop)
// ============================================================

void IOControls::updateLed(uint32_t nowMs, const RuntimeStatus& st, const SensorReadings& sens) {
    static LedPattern _ledPattern = LED_IDLE_OFF;
    static bool _ledState = LOW;
    static uint32_t _ledToggleMs = 0;

    // Визначаємо бажаний патерн на основі стану системи
    LedPattern desiredPattern = LED_IDLE_OFF;

    if (!st.wifiConnected && st.apModeActive) {
        desiredPattern = LED_AP_MODE;
    } else if (sens.voltageAlert) {
        desiredPattern = LED_ALERT_FAST;
    } else if (sens.dhtValid && st.relayOn) {
        desiredPattern = LED_RELAY_ON;
    } else {
        desiredPattern = LED_IDLE_OFF;
    }

    if (desiredPattern != _ledPattern) {
        _ledPattern = desiredPattern;
        _ledToggleMs = nowMs;
        _ledState = LOW;
    }

    switch (_ledPattern) {
        case LED_AP_MODE: // 100 ON, 100 OFF, 100 ON, 1700 OFF (цикл 2000мс)
            {
                uint32_t phase = (nowMs - _ledToggleMs) % LED_AP_CYCLE_MS;
                bool on = (phase < LED_AP_PULSE1_MS) ||
                          (phase >= LED_AP_PULSE2_START_MS && phase < LED_AP_PULSE2_END_MS);
                if (on != _ledState) {
                    _ledState = on;
                    digitalWrite(PIN_LED, _ledState);
                }
            }
            break;

        case LED_ALERT_FAST: // швидке миготіння 150 мс
            if (nowMs - _ledToggleMs >= LED_ALERT_PERIOD_MS) {
                _ledState = !_ledState;
                digitalWrite(PIN_LED, _ledState);
                _ledToggleMs = nowMs;
            }
            break;

        case LED_RELAY_ON: // постійно HIGH
            if (_ledState != HIGH) {
                _ledState = HIGH;
                digitalWrite(PIN_LED, HIGH);
            }
            break;

        case LED_IDLE_OFF: // короткий пульс 50мс раз на 3000мс
            if (_ledState == LOW) {
                if (nowMs - _ledToggleMs >= LED_IDLE_PERIOD_MS) {
                    digitalWrite(PIN_LED, HIGH);
                    _ledState = HIGH;
                    _ledToggleMs = nowMs;
                }
            } else {
                if (nowMs - _ledToggleMs >= LED_PULSE_WIDTH_MS) {
                    digitalWrite(PIN_LED, LOW);
                    _ledState = LOW;
                    _ledToggleMs = nowMs;
                }
            }
            break;

        case LED_CALIBRATING: // середнє миготіння 500 мс
            if (nowMs - _ledToggleMs >= LED_CALIB_PERIOD_MS) {
                _ledState = !_ledState;
                digitalWrite(PIN_LED, _ledState);
                _ledToggleMs = nowMs;
            }
            break;

        default:
            if (_ledState != LOW) {
                _ledState = LOW;
                digitalWrite(PIN_LED, LOW);
            }
            break;
    }
}

// ============================================================
// 14B-2.2: Динамічні канали — мультиплатформенне
// ============================================================

bool IOControls::isValidGpio(int8_t pin, bool analog) {
    if (analog) {
        // Тільки A0 (аналоговий вхід)
        return pin == PIN_ADC_VOLT;
    }

#if defined(ESP32)
    // ESP32: GPIO 0..39, виключаючи strapping/flash/ADC2/pin-специфічні
    // Заборонені: 0 (BOOT), 1 (TX), 2 (BOOT/LED), 3 (RX), 4, 5 (strapping),
    // 6-11 (flash), 12 (MTDI), 13, 14, 15 (strapping), 16, 17, 18, 19,
    // 21, 22, 23, 25, 26, 27, 32-39 (ADC1 — лише для аналогових, як вихід непридатні)
    // Дозволені як вихід: 13, 14, 16, 17, 17, 18, 19, 23, 25, 26, 27, 32, 33
    switch (pin) {
        case 13: case 14: case 16: case 17: case 18: case 19:
        case 23: case 25: case 26: case 27:
            return true;
        default:
            return false;
    }
#else
    // ESP8266: D1 Mini: 0, 2, 4, 5, 12, 13, 14, 15, 16
    switch (pin) {
        case 0: case 2: case 4: case 5:
        case 12: case 13: case 14: case 15: case 16:
            return true;
        default:
            return false;
    }
#endif
}

bool IOControls::isPinBusy(int8_t pin, const AppConfig& cfg) {
#if defined(ESP32)
    // ESP32: I2C піни, DHT, системна кнопка BOOT(0), вбудований LED(2)
    if (cfg.oledEnabled && (pin == PIN_OLED_SDA || pin == PIN_OLED_SCL)) return true;
    if (cfg.dhtEnabled && pin == PIN_DHT) return true;
    if (pin == PIN_BUTTON) return true;  // BOOT
    if (pin == PIN_LED) return true;     // вбудований LED
    if (pin == 0) return true;           // BOOT strapping
    return false;
#else
    // ESP8266 D1 Mini
    if (cfg.oledEnabled && (pin == PIN_OLED_SDA || pin == PIN_OLED_SCL)) return true;
    if (cfg.dhtEnabled && pin == PIN_DHT) return true;
    if (pin == 13) return true;  // D7 — системна кнопка
    if (pin == 15) return true;  // D8 — LED
    if (pin == 0) return true;   // D3 (GPIO0) — системна кнопка FLASH
    return false;
#endif
}

void IOControls::initDynamicChannels(const std::vector<RelayChannel>& relays, const std::vector<InputChannel>& inputs, const AppConfig& cfg) {
    (void)cfg;
    // Ініціалізація реле
    for (const auto& r : relays) {
        if (!r.enabled || r.gpioPin < 0) continue;
        if (!isValidGpio(r.gpioPin)) continue;
        pinMode(r.gpioPin, OUTPUT);
        // Безпечний OFF
        digitalWrite(r.gpioPin, r.activeLow ? HIGH : LOW);
    }
    // Ініціалізація входів
    for (const auto& in : inputs) {
        if (!in.enabled || in.gpioPin < 0) continue;
        if (in.mode == IN_ANALOG_RAW || in.mode == IN_ANALOG_SCALED) {
            // Аналоговий вхід — pinMode не потрібен, перевіряємо чи це A0
            if (in.gpioPin != PIN_ADC_VOLT) continue;
            continue;
        }
        if (!isValidGpio(in.gpioPin)) continue;
#if defined(ESP8266)
        // GPIO16 (D0) — немає INPUT_PULLUP!
        if (in.gpioPin == 16) {
            pinMode(16, in.pullup ? INPUT_PULLDOWN_16 : INPUT);
        } else {
            pinMode(in.gpioPin, in.pullup ? INPUT_PULLUP : INPUT);
        }
#else
        // ESP32: GPIO34-39 input-only, без pull-up
        if (in.gpioPin >= 34 && in.gpioPin <= 39) {
            pinMode(in.gpioPin, INPUT); // pull-up не підтримується
        } else {
            pinMode(in.gpioPin, in.pullup ? INPUT_PULLUP : INPUT);
        }
#endif
    }
}

void IOControls::setRelayPinPhysical(const RelayChannel& ch, bool on) {
    if (ch.gpioPin < 0) return;
    digitalWrite(ch.gpioPin, ch.activeLow ? (on ? LOW : HIGH) : (on ? HIGH : LOW));
}

void IOControls::pollDynamicInputs(uint32_t nowMs, std::vector<InputChannel>& inputs, SensorReadings& sens) {
    (void)sens;
    for (auto& in : inputs) {
        if (!in.enabled) continue;
        in.justChanged = false;

        if (in.mode == IN_ANALOG_RAW || in.mode == IN_ANALOG_SCALED) {
            // Аналоговий вхід — читаємо з PIN_ADC_VOLT
            uint16_t raw = analogRead(PIN_ADC_VOLT);
            if (in.mode == IN_ANALOG_RAW) {
                in.currentValue = (float)raw;
            } else {
                in.currentValue = raw * in.scale + in.offset;
            }
            continue;
        }

        // Цифровий вхід
        bool raw = digitalRead(in.gpioPin);
        if (in.invert) raw = !raw;

        // Антидребезг
        if (raw != in.lastRawState) {
            in.lastEdgeMs = nowMs;
            in.lastRawState = raw;
        }

        if (nowMs - in.lastEdgeMs < in.debounceMs) {
            continue;
        }

        switch (in.mode) {
            case IN_DIGITAL_DIRECT:
                in.currentValue = raw ? 1.0f : 0.0f;
                break;
            case IN_DIGITAL_LATCH:
                if (raw && !in.latchedState) {
                    in.latchedState = true;
                    in.currentValue = 1.0f;
                } else if (!raw) {
                    in.latchedState = false;
                }
                break;
            default:
                break;
        }
    }
}
