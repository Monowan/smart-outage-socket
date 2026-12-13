#include <Arduino.h>
#include <time.h>
#include "OledDisplay.h"
#include "ConfigPins.h"

#ifdef OLED_ENABLED
static void printRight(Adafruit_SSD1306& display, const char* text, int16_t right, int16_t y) {
    int16_t x1, y1;
    uint16_t width, height;
    display.getTextBounds(text, 0, y, &x1, &y1, &width, &height);
    display.setCursor(right - (int16_t)width, y);
    display.print(text);
}
#endif

OledDisplay::OledDisplay()
    : _display(nullptr)
    , _present(false)
    , _displayOn(true)
    , _page(0)
    , _lastWakeMs(0)
    , _lastDrawMs(0)
    , _rotateMs(0)
    , _needsRedraw(true)
{}

OledDisplay::~OledDisplay() {
#ifdef OLED_ENABLED
    delete _display;
    _display = nullptr;
#endif
}

void OledDisplay::begin(const AppConfig& cfg) {
    _present = false;
    _displayOn = true;
    _page = 0;
    _lastWakeMs = 0;
    _lastDrawMs = 0;
    _rotateMs = 0;
    _needsRedraw = true;

#ifdef OLED_ENABLED
    if (!cfg.oledEnabled) return;

    Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
    Wire.beginTransmission(cfg.oledAddr);
    if (Wire.endTransmission() != 0) return;

    _display = new Adafruit_SSD1306(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RESET);
    if (_display == nullptr) return;
    if (!_display->begin(SSD1306_SWITCHCAPVCC, cfg.oledAddr)) {
        delete _display;
        _display = nullptr;
        return;
    }

    _present = true;
    _display->clearDisplay();
    _display->setTextColor(SSD1306_WHITE);
    _display->setTextSize(1);
    _display->setTextWrap(false);
    _display->setCursor(34, 28);
    _display->print(F("Smart Socket"));
    _display->display();
    delay(600);
#else
    (void)cfg;
#endif
}

void OledDisplay::wakeUp(uint32_t nowMs) {
#ifdef OLED_ENABLED
    _lastWakeMs = nowMs;
    if (!_displayOn) {
        powerOn();
        _needsRedraw = true;
    }
#else
    (void)nowMs;
#endif
}

void OledDisplay::nextPage(uint32_t nowMs) {
#ifdef OLED_ENABLED
    wakeUp(nowMs);
    _page = (_page + 1) % 6;
    _needsRedraw = true;
#else
    (void)nowMs;
#endif
}

void OledDisplay::powerOn() {
#ifdef OLED_ENABLED
    if (!_present || _displayOn) return;
    _display->dim(false);
    _displayOn = true;
#endif
}

void OledDisplay::powerOff() {
#ifdef OLED_ENABLED
    if (!_present || !_displayOn) return;
    _display->dim(true);
    _displayOn = false;
#endif
}

void OledDisplay::drawClock(uint32_t epoch, int16_t x, int16_t y) {
#ifdef OLED_ENABLED
    time_t t = (time_t)epoch;
    struct tm tm;
    _display->setCursor(x, y);
    if (localtime_r(&t, &tm) == nullptr || epoch < 1600000000UL) {
        _display->print(F("--:--"));
        return;
    }
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
    _display->print(buf);
#else
    (void)epoch; (void)x; (void)y;
#endif
}

void OledDisplay::drawScreen0(const AppConfig& cfg, const RuntimeStatus& st,
                              const SensorReadings& sens) {
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setTextColor(SSD1306_WHITE);

    // Верхній рядок: час, стан основного реле й напруга — без перетину областей.
    drawClock(st.currentEpoch, 0, 0);
    _display->setCursor(42, 0);
    _display->print(st.relayOn ? F("ON") : F("OFF"));
    char valueBuf[16];
    snprintf(valueBuf, sizeof(valueBuf), "%.0fV", sens.voltageV);
    printRight(*_display, valueBuf, OLED_WIDTH, 0);

    _display->setCursor(0, 10);
    _display->print(st.apModeActive ? F("AP") : (st.wifiConnected ? F("WiFi") : F("Offline")));
    snprintf(valueBuf, sizeof(valueBuf), "%lddBm", (long)st.rssi);
    printRight(*_display, valueBuf, OLED_WIDTH, 10);

    // Температура й вологість на одному рядку, кожна у власній області.
    _display->setTextSize(2);
    if (sens.dhtValid) {
        snprintf(valueBuf, sizeof(valueBuf), "%.1fC", sens.tempC);
        _display->setCursor(0, 22);
        _display->print(valueBuf);
        snprintf(valueBuf, sizeof(valueBuf), "%.0f%%", sens.humidity);
        printRight(*_display, valueBuf, OLED_WIDTH, 22);
    } else {
        _display->setCursor(16, 22);
        _display->print(cfg.dhtEnabled ? F("DHT ERR") : F("DHT OFF"));
    }

    _display->setTextSize(1);
    _display->setCursor(0, 44);
    _display->print(F("R:"));
    extern std::vector<RelayChannel> g_relays;
    for (size_t i = 0; i < g_relays.size() && i < 6; i++) {
        _display->print(g_relays[i].id);
        _display->print(g_relays[i].isOn ? '+' : '-');
        if (i + 1 < g_relays.size() && i < 5) _display->print(' ');
    }

    _display->setCursor(0, 56);
    snprintf(valueBuf, sizeof(valueBuf), "Set:%.1fC", st.effectiveTargetTempC);
    _display->print(valueBuf);
    char reasonBuf[9];
    strlcpy(reasonBuf, st.advisorNote[0] ? st.advisorNote : "IDLE", sizeof(reasonBuf));
    printRight(*_display, reasonBuf, OLED_WIDTH, 56);
#else
    (void)cfg; (void)st; (void)sens;
#endif
}

void OledDisplay::drawScreen1(const AppConfig& /*cfg*/, const RuntimeStatus& /*st*/,
                              const SensorReadings& /*sens*/) {
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setCursor(0, 0);
    _display->print(F("Relay ON time / 24h"));

    extern std::vector<RelayChannel> g_relays;
    size_t shown = g_relays.size() < 4 ? g_relays.size() : 4;
    for (size_t i = 0; i < shown; i++) {
        const RelayChannel& relay = g_relays[i];
        int16_t y = 16 + (int16_t)i * 12;
        _display->setCursor(0, y);
        _display->print('#');
        _display->print(relay.id);
        _display->setCursor(20, y);
        _display->print(relay.isOn ? F("ON") : F("OFF"));

        const int16_t barX = 46;
        const int16_t barW = 78;
        _display->drawRect(barX, y, barW, 8, SSD1306_WHITE);
        uint32_t seconds = relay.onSecondsToday > 86400UL ? 86400UL : relay.onSecondsToday;
        int16_t filled = (int16_t)((seconds * (uint32_t)(barW - 2)) / 86400UL);
        if (relay.isOn && filled < 1) filled = 1;
        if (filled > 0) {
            _display->fillRect(barX + 1, y + 1, filled, 6, SSD1306_WHITE);
        }
    }
    if (shown == 0) {
        _display->setCursor(0, 28);
        _display->print(F("No relays configured"));
    }
#endif
}

void OledDisplay::drawScreen2(const AppConfig& /*cfg*/, const RuntimeStatus& /*st*/,
                              const SensorReadings& /*sens*/, const HistoryLogger& history) {
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setCursor(0, 0);
    _display->print(F("Temperature history"));

    float temps[24];
    uint8_t count = history.getLastSparklineTemps(temps, 24);
    if (count < 2) {
        _display->setCursor(0, 28);
        _display->print(F("No data yet"));
        return;
    }

    float tMin = temps[0];
    float tMax = temps[0];
    for (uint8_t i = 1; i < count; i++) {
        if (temps[i] < tMin) tMin = temps[i];
        if (temps[i] > tMax) tMax = temps[i];
    }

    const int16_t gx = 2, gy = 16, gw = 100, gh = 38;
    char label[12];
    _display->setCursor(105, gy);
    snprintf(label, sizeof(label), "%.1f", tMax);
    _display->print(label);
    _display->setCursor(105, gy + gh - 8);
    snprintf(label, sizeof(label), "%.1f", tMin);
    _display->print(label);

    float range = tMax - tMin;
    if (range < 0.5f) range = 0.5f;
    int denom = count > 1 ? (int)count - 1 : 1;
    for (uint8_t i = 0; i < count; i++) {
        int16_t x = gx + (i * gw) / denom;
        int16_t y = gy + gh - 1 - (int16_t)((temps[i] - tMin) / range * (gh - 1));
        if (i > 0) {
            int16_t px = gx + ((i - 1) * gw) / denom;
            int16_t py = gy + gh - 1 - (int16_t)((temps[i - 1] - tMin) / range * (gh - 1));
            _display->drawLine(px, py, x, y, SSD1306_WHITE);
        } else {
            _display->drawPixel(x, y, SSD1306_WHITE);
        }
    }
#else
    (void)history;
#endif
}

void OledDisplay::drawScreen3(const AppConfig& cfg, const RuntimeStatus& st,
                              const SensorReadings& /*sens*/) {
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setCursor(0, 0);
    _display->print(F("Network"));
    _display->setCursor(0, 14);
    _display->print(F("IP:"));
    _display->print(st.ipStr);
    _display->setCursor(0, 26);
    _display->print(F("RSSI:"));
    _display->print(st.rssi);
    _display->print(F("dBm"));
    _display->setCursor(0, 38);
    _display->print(F("MQTT:"));
    _display->print(cfg.mqttEnabled ? F("ON") : F("OFF"));
    _display->print(F(" TG:"));
    _display->print(cfg.tgEnabled ? F("ON") : F("OFF"));
    _display->setCursor(0, 54);
    time_t t = (time_t)st.currentEpoch;
    struct tm tm;
    if (localtime_r(&t, &tm) != nullptr && st.currentEpoch >= 1600000000UL) {
        char dateBuf[12];
        snprintf(dateBuf, sizeof(dateBuf), "%02d.%02d.%04d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
        _display->print(dateBuf);
    } else {
        _display->print(F("--.--.----"));
    }
#else
    (void)cfg; (void)st;
#endif
}

void OledDisplay::drawScreen4(const AppConfig& cfg, const RuntimeStatus& st,
                              const SensorReadings& /*sens*/) {
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setCursor(0, 0);
    _display->print(F("AP SETUP"));
    _display->setCursor(0, 16);
    _display->print(F("SSID:"));
    _display->print(cfg.deviceName);
    _display->print(F("-Setup"));
    _display->setCursor(0, 30);
    _display->print(F("Pass:"));
    _display->print(cfg.apPass);
    _display->setCursor(0, 44);
    _display->print(F("IP:192.168.4.1"));
    _display->setCursor(0, 56);
    _display->print(st.wifiConnected ? F("WiFi connected") : F("WiFi offline"));
#else
    (void)cfg; (void)st;
#endif
}

void OledDisplay::drawScreen5(const AppConfig& /*cfg*/, const RuntimeStatus& /*st*/,
                              const SensorReadings& /*sens*/) {
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    extern AppContext g_ctx;
    _display->setCursor(0, 0);
    _display->print(F("Energy:"));
    _display->print(g_ctx.totalWh / 1000.0, 2);
    _display->print(F("kWh"));
    _display->setCursor(0, 12);
    _display->print(F("Heap:"));
    _display->print(ESP.getFreeHeap() / 1024);
    _display->print(F("KB"));

    extern std::vector<InputChannel> g_inputs;
    size_t shown = g_inputs.size() < 4 ? g_inputs.size() : 4;
    for (size_t i = 0; i < shown; i++) {
        const InputChannel& input = g_inputs[i];
        _display->setCursor(0, 28 + (int16_t)i * 9);
        _display->print(F("IN"));
        _display->print(input.id);
        _display->print(':');
        if (input.mode == IN_ANALOG_RAW || input.mode == IN_ANALOG_SCALED) {
            _display->print((int)input.currentValue);
        } else {
            _display->print(input.latchedState ? '1' : '0');
        }
    }
    if (shown == 0) {
        _display->setCursor(0, 32);
        _display->print(F("No inputs"));
    }
#endif
}

void OledDisplay::drawOverlayAlert(const SensorReadings& sens) {
#ifdef OLED_ENABLED
    _display->fillRect(0, 20, OLED_WIDTH, 24, SSD1306_BLACK);
    _display->drawRect(0, 20, OLED_WIDTH, 24, SSD1306_WHITE);
    _display->setTextSize(1);
    _display->setCursor(4, 24);
    if (sens.voltageAlert) {
        char buf[24];
        snprintf(buf, sizeof(buf), "! VOLT ALERT %.0fV !", sens.voltageV);
        _display->print(buf);
    } else {
        _display->print(F("! DHT SENSOR ERROR !"));
    }
    _display->setCursor(34, 34);
    _display->print(F("[FORCE OFF]"));
#else
    (void)sens;
#endif
}

void OledDisplay::drawOverlayAp(const AppConfig& cfg, const RuntimeStatus& /*st*/) {
#ifdef OLED_ENABLED
    _display->clearDisplay();
    _display->setTextSize(1);
    _display->setCursor(34, 4);
    _display->print(F("AP MODE"));
    _display->setCursor(0, 22);
    _display->print(F("SSID:"));
    _display->print(cfg.deviceName);
    _display->setCursor(0, 36);
    _display->print(F("Pass:"));
    _display->print(cfg.apPass);
    _display->setCursor(22, 54);
    _display->print(F("192.168.4.1"));
#else
    (void)cfg;
#endif
}

void OledDisplay::drawNow(const AppConfig& cfg, const RuntimeStatus& st,
                          const SensorReadings& sens, const HistoryLogger& history) {
#ifdef OLED_ENABLED
    _display->clearDisplay();
    if (st.apModeActive) {
        drawOverlayAp(cfg, st);
        _display->display();
        return;
    }

    switch (_page) {
        case 0: drawScreen0(cfg, st, sens); break;
        case 1: drawScreen1(cfg, st, sens); break;
        case 2: drawScreen2(cfg, st, sens, history); break;
        case 3: drawScreen3(cfg, st, sens); break;
        case 4: drawScreen4(cfg, st, sens); break;
        case 5: drawScreen5(cfg, st, sens); break;
        default: _page = 0; drawScreen0(cfg, st, sens); break;
    }

    if (sens.voltageAlert || (cfg.dhtEnabled && !sens.dhtValid && sens.dhtFailCount >= 10)) {
        drawOverlayAlert(sens);
    }
    _display->display();
#else
    (void)cfg; (void)st; (void)sens; (void)history;
#endif
}

void OledDisplay::tick(uint32_t nowMs, const AppConfig& cfg,
                       const RuntimeStatus& st, const SensorReadings& sens,
                       const HistoryLogger& history) {
#ifdef OLED_ENABLED
    if (!_present) return;

    if (cfg.oledTimeoutSec > 0 && _displayOn &&
        nowMs - _lastWakeMs >= (uint32_t)cfg.oledTimeoutSec * 1000UL) {
        powerOff();
    }

    if (_displayOn && cfg.oledAutoRotate && nowMs - _rotateMs >= 5000UL) {
        _page = (_page + 1) % 6;
        _rotateMs = nowMs;
        _needsRedraw = true;
    }

    if (_displayOn && (_needsRedraw || nowMs - _lastDrawMs >= 1000UL)) {
        drawNow(cfg, st, sens, history);
        _lastDrawMs = nowMs;
        _needsRedraw = false;
    }
#else
    (void)nowMs; (void)cfg; (void)st; (void)sens; (void)history;
#endif
}
