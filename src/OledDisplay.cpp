#include <Arduino.h>
#include <time.h>
#include "OledDisplay.h"
#include "ConfigPins.h"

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
    if (_display != nullptr) {
        delete _display;
        _display = nullptr;
    }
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
    if (!cfg.oledEnabled) {
        return;
    }

    Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);

    // Перевіряємо I2C-адресу: якщо немає ACK — пристрій працює без OLED без помилок
    Wire.beginTransmission(cfg.oledAddr);
    uint8_t ack = Wire.endTransmission();
    if (ack != 0) {
        _present = false;
        return;
    }

    _display = new Adafruit_SSD1306(OLED_WIDTH, OLED_HEIGHT, &Wire, OLED_RESET);
    if (_display == nullptr) {
        _present = false;
        return;
    }

    if (!_display->begin(SSD1306_SWITCHCAPVCC, cfg.oledAddr)) {
        delete _display;
        _display = nullptr;
        _present = false;
        return;
    }

    _present = true;
    _display->clearDisplay();
    _display->setTextColor(SSD1306_WHITE);
    _display->setTextSize(1);
    _display->setCursor(30, 25);
    _display->print(F("Smart Socket"));
    _display->display();
    delay(600);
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
    if (localtime_r(&t, &tm) == nullptr) {
        return;
    }
    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", tm.tm_hour, tm.tm_min);
    _display->setCursor(x, y);
    _display->print(buf);
#else
    (void)epoch; (void)x; (void)y;
#endif
}

void OledDisplay::drawNextEvent(const OutageData& outage, uint32_t epoch, int16_t x, int16_t y) {
#ifdef OLED_ENABLED
    time_t t = (time_t)epoch;
    struct tm tm;
    if (localtime_r(&t, &tm) == nullptr) {
        _display->setCursor(x, y);
        _display->print(F("No time"));
        return;
    }

    int minuteOfDay = tm.tm_hour * 60 + tm.tm_min;
    int startCell = minuteOfDay / 30;

    const int8_t* cells = (outage.validToday) ? outage.today : outage.tomorrow;
    if (!outage.validToday && !outage.validTomorrow) {
        cells = nullptr;
    }

    _display->setCursor(x, y);
    if (cells == nullptr) {
        _display->print(F("No outage data"));
        return;
    }

    for (int offset = 0; offset < 48; offset++) {
        int idx = (startCell + offset) % 48;
        int8_t state = cells[idx];
        if (state == PWR_OFF) {
            int eventMin = idx * 30;
            _display->print(F("Next OFF "));
            _display->print(eventMin / 60);
            _display->print(':');
            if (eventMin % 60 < 10) {
                _display->print('0');
            }
            _display->print(eventMin % 60);
            return;
        } else if (state == PWR_POSSIBLE) {
            int eventMin = idx * 30;
            _display->print(F("Next ? "));
            _display->print(eventMin / 60);
            _display->print(':');
            if (eventMin % 60 < 10) {
                _display->print('0');
            }
            _display->print(eventMin % 60);
            return;
        }
    }
    _display->print(F("Power OK"));
#else
    (void)outage; (void)epoch; (void)x; (void)y;
#endif
}

void OledDisplay::drawScreen0(const AppConfig& /*cfg*/, const RuntimeStatus& st, const SensorReadings& sens) {
#ifdef OLED_ENABLED
    // Top line: clock, WiFi/AP, voltage, relay
    _display->setTextSize(1);
    _display->setTextColor(SSD1306_WHITE);

    drawClock(st.currentEpoch, 0, 0);

    _display->setCursor(64, 0);
    _display->print(st.apModeActive ? F("AP") : F("WiFi"));

    char vBuf[12];
    snprintf(vBuf, sizeof(vBuf), "V:%.0fV", sens.voltageV);
    _display->setCursor(92, 0);
    _display->print(vBuf);

    _display->setCursor(112, 0);
    _display->print(st.relayOn ? F("[ON]") : F("[OFF]"));

    // Center: big temp/hum
    _display->setTextSize(2);
    _display->setCursor(28, 16);
    if (sens.dhtValid) {
        char tBuf[16];
        snprintf(tBuf, sizeof(tBuf), "%.1fC %.0f%%", sens.tempC, sens.humidity);
        _display->print(tBuf);
    } else {
        _display->print(F("DHT ERR!"));
    }

    // Bottom: set temp + boost, reason
    _display->setTextSize(1);
    _display->setCursor(0, 56);
    char setBuf[24];
    if (st.outageBoostActive) {
        snprintf(setBuf, sizeof(setBuf), "Set:%.1fC +BST", st.effectiveTargetTempC);
    } else {
        snprintf(setBuf, sizeof(setBuf), "Set:%.1fC", st.effectiveTargetTempC);
    }
    _display->print(setBuf);

    _display->setCursor(72, 56);
    _display->print(F("R:"));
    if (st.advisorNote[0] != '\0') {
        _display->print(st.advisorNote);
    } else {
        _display->print(F("IDLE"));
    }

    // Смужка станів усіх реле
    _display->setCursor(0, 48);
    _display->print(F("R:["));
    extern std::vector<RelayChannel> g_relays;
    for (size_t i = 0; i < g_relays.size() && i < 4; i++) {
        _display->print(g_relays[i].id);
        _display->print(g_relays[i].isOn ? '+' : '-');
        if (i < g_relays.size() - 1 && i < 3) _display->print(' ');
    }
    _display->print(']');
#else
    (void)st; (void)sens;
#endif
}

void OledDisplay::drawScreen1(const AppConfig& /*cfg*/, const RuntimeStatus& st,
                              const SensorReadings& /*sens*/, const OutageData& outage)
{
#ifdef OLED_ENABLED
    int16_t baseX = 16;
    int16_t baseY = 8;
    int16_t blockH = 24;

    const int8_t* cells = nullptr;
    if (outage.validToday) {
        cells = outage.today;
    } else if (outage.validTomorrow) {
        cells = outage.tomorrow;
    }

    for (int i = 0; i < 48; i++) {
        int16_t x = baseX + i * 2;
        int8_t state = (cells != nullptr) ? cells[i] : PWR_ON;
        if (state == PWR_OFF) {
            _display->fillRect(x, baseY, 2, blockH, SSD1306_WHITE);
        } else if (state == PWR_POSSIBLE) {
            _display->drawFastVLine(x, baseY, blockH, SSD1306_WHITE);
        }
        // PWR_ON = empty
    }

    // Triangle for current time
    time_t t = (time_t)st.currentEpoch;
    struct tm tm;
    if (localtime_r(&t, &tm) != nullptr) {
        int minuteOfDay = tm.tm_hour * 60 + tm.tm_min;
        int cellIdx = minuteOfDay / 30;
        if (cellIdx >= 0 && cellIdx < 48) {
            int16_t tx = baseX + cellIdx * 2 + 1;
            _display->fillTriangle(tx, baseY + blockH + 2, tx - 3, baseY + blockH + 8, tx + 3, baseY + blockH + 8, SSD1306_WHITE);
        }
    }

    // Next event text
    _display->setTextSize(1);
    _display->setCursor(0, 40);
    drawNextEvent(outage, st.currentEpoch, 0, 40);

    // Bottom: timer / calibration
    _display->setCursor(0, 56);
    if (st.calibPhase != CALIB_IDLE) {
        _display->print(F("CALIB "));
        switch (st.calibPhase) {
            case CALIB_HEATING: _display->print(F("HEAT")); break;
            case CALIB_COOLING: _display->print(F("COOL")); break;
            case CALIB_DONE:    _display->print(F("DONE")); break;
            case CALIB_ERROR:   _display->print(F("ERR")); break;
            default:            _display->print(F("IDLE")); break;
        }
    } else {
        time_t t2 = (time_t)st.currentEpoch;
        struct tm tm2;
        if (localtime_r(&t2, &tm2) != nullptr) {
            char tBuf[12];
            snprintf(tBuf, sizeof(tBuf), "TMR %02d:%02d", tm2.tm_hour, tm2.tm_min);
            _display->print(tBuf);
        } else {
            _display->print(F("TMR --:--"));
        }
    }
#else
    (void)st; (void)outage;
#endif
}

void OledDisplay::drawScreen2(const AppConfig& /*cfg*/, const RuntimeStatus& /*st*/,
                              const SensorReadings& /*sens*/, const HistoryLogger& history)
{
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setTextColor(SSD1306_WHITE);
    _display->setCursor(0, 0);
    _display->print(F("Temp Sparkline"));

    float temps[24];
    uint8_t count = history.getLastSparklineTemps(temps, 24);

    if (count < 2) {
        _display->setCursor(0, 20);
        _display->print(F("No data"));
        return;
    }

    float tMin = temps[0];
    float tMax = temps[0];
    for (uint8_t i = 1; i < count; i++) {
        if (temps[i] < tMin) tMin = temps[i];
        if (temps[i] > tMax) tMax = temps[i];
    }

    int16_t gx = 2;
    int16_t gy = 16;
    int16_t gw = 100;
    int16_t gh = 32;

    // Min/max labels on right
    _display->setCursor(105, gy);
    char maxBuf[10];
    snprintf(maxBuf, sizeof(maxBuf), "%.1f", tMax);
    _display->print(maxBuf);

    _display->setCursor(105, gy + gh - 8);
    char minBuf[10];
    snprintf(minBuf, sizeof(minBuf), "%.1f", tMin);
    _display->print(minBuf);

    float range = tMax - tMin;
    if (range < 0.5f) range = 0.5f;
    int denom = (count > 1) ? (int)count - 1 : 1;

    for (uint8_t i = 0; i < count; i++) {
        int16_t x = gx + (i * gw) / denom;
        int16_t y = gy + gh - 1 - (int16_t)((temps[i] - tMin) / range * (gh - 1));
        _display->drawPixel(x, y, SSD1306_WHITE);
        if (i > 0) {
            int16_t px = gx + ((i - 1) * gw) / denom;
            int16_t py = gy + gh - 1 - (int16_t)((temps[i - 1] - tMin) / range * (gh - 1));
            _display->drawLine(px, py, x, y, SSD1306_WHITE);
        }
    }
#else
    (void)history;
#endif
}

void OledDisplay::drawScreen3(const AppConfig& /*cfg*/, const RuntimeStatus& st,
                              const SensorReadings& /*sens*/)
{
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setTextColor(SSD1306_WHITE);

    _display->setCursor(0, 0);
    _display->print(F("IP: "));
    _display->print(st.ipStr);

    _display->setCursor(0, 10);
    _display->print(F("RSSI: "));
    _display->print(st.rssi);
    _display->print(F(" dBm"));

    _display->setCursor(0, 20);
    _display->print(F("kWh: --"));

    _display->setCursor(0, 30);
    _display->print(F("MQTT:OK TG:OK"));

    _display->setCursor(0, 40);
    _display->print(F("Heap: "));
    _display->print(ESP.getFreeHeap());
    _display->print(F(" B"));

    _display->setCursor(0, 56);
    time_t t = (time_t)st.currentEpoch;
    struct tm tm;
    if (localtime_r(&t, &tm) != nullptr) {
        char dateBuf[12];
        snprintf(dateBuf, sizeof(dateBuf), "%02d.%02d.%d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
        _display->print(dateBuf);
    } else {
        _display->print(F("--.--.--"));
    }
#else
    (void)st;
#endif
}

void OledDisplay::drawScreen4(const AppConfig& cfg, const RuntimeStatus& st, const SensorReadings& /*sens*/) {
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setTextColor(SSD1306_WHITE);
    _display->setCursor(0, 0);
    _display->print(F("AP MODE ACTIVE"));
    _display->setCursor(0, 16);
    _display->print(F("SSID: "));
    _display->print(cfg.deviceName);
    _display->print(F("-Setup"));
    _display->setCursor(0, 28);
    _display->print(F("Pass: "));
    _display->print(cfg.apPass);
    _display->setCursor(0, 40);
    _display->print(F("IP: 192.168.4.1"));
    _display->setCursor(0, 56);
    _display->print(st.wifiConnected ? F("WiFi OK") : F("No WiFi"));
#else
    (void)cfg; (void)st;
#endif
}

void OledDisplay::drawScreen5(const AppConfig& /*cfg*/, const RuntimeStatus& st, const SensorReadings& /*sens*/) {
#ifdef OLED_ENABLED
    _display->setTextSize(1);
    _display->setTextColor(SSD1306_WHITE);
    _display->setCursor(0, 0);
    _display->print(st.ipStr);
    _display->setCursor(70, 0);
    _display->print(st.rssi);
    _display->print(F("dBm"));

    _display->setCursor(0, 12);
    _display->print(F("kWh: "));
    extern AppContext g_ctx;
    _display->print(g_ctx.totalWh / 1000.0, 2);

    _display->setCursor(0, 24);
    _display->print(F("MQTT:OK TG:OK"));

    _display->setCursor(0, 36);
    _display->print(F("Heap: "));
    _display->print(ESP.getFreeHeap() / 1024);
    _display->print(F("KB"));

    _display->setCursor(0, 48);
    extern std::vector<InputChannel> g_inputs;
    _display->print(F("IN"));
    for (size_t i = 0; i < g_inputs.size() && i < 3; i++) {
        _display->print(g_inputs[i].id);
        _display->print(':');
        if (g_inputs[i].mode == IN_ANALOG_RAW || g_inputs[i].mode == IN_ANALOG_SCALED) {
            _display->print((int)g_inputs[i].currentValue);
        } else {
            _display->print(g_inputs[i].latchedState ? '1' : '0');
        }
        if (i < g_inputs.size() - 1 && i < 2) _display->print(' ');
    }
#else
    (void)st;
#endif
}

void OledDisplay::drawOverlayAlert(const SensorReadings& sens) {
#ifdef OLED_ENABLED
    _display->fillRect(0, 20, 128, 24, SSD1306_BLACK);
    _display->drawRect(0, 20, 128, 24, SSD1306_WHITE);
    _display->setTextSize(1);
    _display->setTextColor(SSD1306_WHITE);
    _display->setCursor(4, 24);
    if (sens.voltageAlert) {
        char buf[24];
        snprintf(buf, sizeof(buf), "! ALERT: VOLT %.0fV !", sens.voltageV);
        _display->print(buf);
    } else {
        _display->print(F("! DHT11 ERROR !"));
    }
    _display->setCursor(4, 34);
    _display->print(F("[FORCE OFF]"));
#else
    (void)sens;
#endif
}

void OledDisplay::drawOverlayAp(const AppConfig& cfg, const RuntimeStatus& /*st*/) {
#ifdef OLED_ENABLED
    _display->fillRect(0, 0, 128, 64, SSD1306_BLACK);
    _display->setTextSize(1);
    _display->setTextColor(SSD1306_WHITE);
    _display->setCursor(10, 8);
    _display->print(F("AP MODE"));
    _display->setCursor(0, 24);
    _display->print(F("SSID:"));
    _display->print(cfg.deviceName);
    _display->setCursor(0, 36);
    _display->print(F("Pass:"));
    _display->print(cfg.apPass);
    _display->setCursor(0, 52);
    _display->print(F("192.168.4.1"));
#else
    (void)cfg;
#endif
}

void OledDisplay::drawNow(const AppConfig& cfg, const RuntimeStatus& st,
                          const SensorReadings& sens, const HistoryLogger& history,
                          const OutageData& outage)
{
#ifdef OLED_ENABLED
    _display->clearDisplay();

    // Оверлей AP режиму (пріоритет)
    if (st.apModeActive) {
        drawOverlayAp(cfg, st);
        _display->display();
        return;
    }

    switch (_page) {
        case 0: drawScreen0(cfg, st, sens); break;
        case 1: drawScreen1(cfg, st, sens, outage); break;
        case 2: drawScreen2(cfg, st, sens, history); break;
        case 3: drawScreen3(cfg, st, sens); break;
        case 4: drawScreen4(cfg, st, sens); break;
        case 5: drawScreen5(cfg, st, sens); break;
    }

    // Оверлей тривоги
    if (sens.voltageAlert || (!sens.dhtValid && sens.dhtFailCount >= 10)) {
        drawOverlayAlert(sens);
    }

    _display->display();
#else
    (void)cfg; (void)st; (void)sens; (void)history; (void)outage;
#endif
}

void OledDisplay::tick(uint32_t nowMs, const AppConfig& cfg,
                       const RuntimeStatus& st, const SensorReadings& sens,
                       const HistoryLogger& history, const OutageData& outage)
{
#ifdef OLED_ENABLED
    if (!_present) return;

    // Auto-off від вигоряння
    if (cfg.oledTimeoutSec > 0 && _displayOn) {
        uint32_t idleMs = nowMs - _lastWakeMs;
        if (idleMs >= (uint32_t)cfg.oledTimeoutSec * 1000UL) {
            powerOff();
        }
    }

    // Авто-прокрутка сторінок кожні 5 сек
    if (_displayOn && cfg.oledAutoRotate && (nowMs - _rotateMs >= 5000UL)) {
        _page = (_page + 1) % 6;
        _rotateMs = nowMs;
        _needsRedraw = true;
    }

    // Оновлення роз на 1000 мс або миттєво при зміні
    if (_displayOn && (_needsRedraw || (nowMs - _lastDrawMs >= 1000UL))) {
        drawNow(cfg, st, sens, history, outage);
        _lastDrawMs = nowMs;
        _needsRedraw = false;
    }
#else
    (void)nowMs; (void)cfg; (void)st; (void)sens; (void)history; (void)outage;
#endif
}
