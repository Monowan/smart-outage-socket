#include <Arduino.h>
#include "IOControls.h"
#include "ConfigPins.h"
#include "DataModels.h"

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
                // Тримання 800..3000 мс і >= 10000 мс (з урахуванням _long10Fired) — подія не генерується
            }
        } else if (pressed && _btnLastState) {
            // Ще тримається натиснутою
            if (!_long10Fired && (nowMs - _btnPressedMs >= BTN_LONG_10S_MS)) {
                event = BTN_LONG_10S;
                _long10Fired = true;
            }
        }
    }

    _btnLastState = pressed;
    return event;
}

void IOControls::setRelayPhysical(bool on, const AppConfig& cfg) {
    if (cfg.relayActiveLow) {
        digitalWrite(PIN_RELAY, on ? LOW : HIGH);
    } else {
        digitalWrite(PIN_RELAY, on ? HIGH : LOW);
    }
}

void IOControls::updateLed(uint32_t nowMs, const RuntimeStatus& st, const SensorReadings& sens) {
    static LedPattern _currentPattern = LED_IDLE_OFF;
    static uint32_t _patternStartMs = 0;
    static uint8_t _ledState = LOW;
    static uint32_t _ledToggleMs = 0;

    // Визначаємо цільовий патерн за пріоритетом
    LedPattern targetPattern;
    if (sens.voltageAlert || (!sens.dhtValid && st.calibPhase == CALIB_ERROR)) {
        targetPattern = LED_ALERT_FAST;
    } else if (st.calibPhase == CALIB_HEATING || st.calibPhase == CALIB_COOLING) {
        targetPattern = LED_CALIBRATING;
    } else if (st.apModeActive) {
        targetPattern = LED_AP_MODE;
    } else if (st.relayOn) {
        targetPattern = LED_RELAY_ON;
    } else {
        targetPattern = LED_IDLE_OFF;
    }

    // Якщо патерн змінився — скидаємо стан
    if (targetPattern != _currentPattern) {
        _currentPattern = targetPattern;
        _patternStartMs = nowMs;
        _ledState = LOW;
        _ledToggleMs = nowMs;
        digitalWrite(PIN_LED, LOW);
    }

    uint32_t elapsed = nowMs - _patternStartMs;

    switch (_currentPattern) {
        case LED_ALERT_FAST: // 150мс ON / 150мс OFF
            if (nowMs - _ledToggleMs >= LED_ALERT_PERIOD_MS) {
                _ledState = !_ledState;
                digitalWrite(PIN_LED, _ledState);
                _ledToggleMs = nowMs;
            }
            break;

        case LED_CALIBRATING: // 500мс ON / 500мс OFF
            if (nowMs - _ledToggleMs >= LED_CALIB_PERIOD_MS) {
                _ledState = !_ledState;
                digitalWrite(PIN_LED, _ledState);
                _ledToggleMs = nowMs;
            }
            break;

        case LED_AP_MODE: // 100 ON, 100 OFF, 100 ON, 1700 OFF (цикл 2000мс)
            {
                uint32_t phase = elapsed % LED_AP_CYCLE_MS;
                bool on = (phase < LED_AP_PULSE1_MS) ||
                          (phase >= LED_AP_PULSE2_START_MS && phase < LED_AP_PULSE2_END_MS);
                if (on != (_ledState == HIGH)) {
                    _ledState = on ? HIGH : LOW;
                    digitalWrite(PIN_LED, _ledState);
                }
            }
            break;

        case LED_RELAY_ON: // постійно HIGH
            digitalWrite(PIN_LED, HIGH);
            _ledState = HIGH;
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
    }
}

// ============================================================
// 14B-2.2: Динамічні канали
// ============================================================

bool IOControls::isValidGpio(int8_t pin, bool analog) {
    if (analog) {
        return pin == A0;
    }
    // D1 Mini: 0, 2, 4, 5, 12, 13, 14, 15, 16
    switch (pin) {
        case 0: case 2: case 4: case 5:
        case 12: case 13: case 14: case 15: case 16:
            return true;
        default:
            return false;
    }
}

bool IOControls::isPinBusy(int8_t pin, const AppConfig& cfg) {
    // D1/D2 (I2C) — зайняті коли OLED увімкнено
    if (cfg.oledEnabled && (pin == 4 || pin == 5)) return true;
    // D6 (DHT) — зайнятий коли DHT увімкнено
    if (cfg.dhtEnabled && pin == 12) return true;
    // D7 — системна кнопка
    if (pin == 13) return true;
    // D8 — LED
    if (pin == 15) return true;
    // D3 (GPIO0) — системна кнопка FLASH
    if (pin == 0) return true;
    return false;
}

void IOControls::initDynamicChannels(const std::vector<RelayChannel>& relays, const std::vector<InputChannel>& inputs, const AppConfig& cfg) {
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
            // A0 — аналоговий, pinMode не потрібен
            continue;
        }
        if (!isValidGpio(in.gpioPin)) continue;
        // GPIO16 (D0) — немає INPUT_PULLUP!
        if (in.gpioPin == 16) {
            pinMode(16, in.pullup ? INPUT_PULLDOWN_16 : INPUT);
        } else {
            pinMode(in.gpioPin, in.pullup ? INPUT_PULLUP : INPUT);
        }
    }
}

void IOControls::setRelayPinPhysical(const RelayChannel& ch, bool on) {
    if (ch.gpioPin < 0) return;
    digitalWrite(ch.gpioPin, ch.activeLow ? (on ? LOW : HIGH) : (on ? HIGH : LOW));
}

void IOControls::pollDynamicInputs(uint32_t nowMs, std::vector<InputChannel>& inputs, SensorReadings& sens) {
    for (auto& in : inputs) {
        if (!in.enabled) continue;
        in.justChanged = false;

        if (in.mode == IN_ANALOG_RAW || in.mode == IN_ANALOG_SCALED) {
            // Аналоговий вхід A0
            uint16_t raw = analogRead(A0);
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
                // T-тригер по фронту 0->1
                if (raw && !in.latchedState) {
                    // Фронт 0->1: перемикаємо
                    // latchedState тут використовується як "попередній стабільний стан"
                }
                // Реалізація T-тригера:
                // Зберігаємо попередній стабільний стан у lastRawState
                // Поточне значення = latchedState
                if (raw) {
                    // Кнопка натиснута (або HIGH)
                    if (!in.latchedState) {
                        // Перехід 0->1 у сирому сигналі
                        // Але нам потрібен фронт саме 0->1 для T-тригера
                    }
                }
                // Спрощена реалізація: T-тригер по фронту
                {
                    static bool _prevRaw[16] = {false}; // max 16 inputs
                    if (in.id < 16) {
                        if (raw && !_prevRaw[in.id]) {
                            // Фронт 0->1
                            in.latchedState = !in.latchedState;
                            in.justChanged = true;
                        }
                        _prevRaw[in.id] = raw;
                    }
                }
                in.currentValue = in.latchedState ? 1.0f : 0.0f;
                break;
            default:
                break;
        }
    }
}
