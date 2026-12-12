#include <Arduino.h>
#include "NetworkManager.h"
#include "PlatformTime.h"
#include <time.h>

// Static state
char NetworkManager::_tzBuf[30] = "EET-2EEST,M3.5.0/3,M10.5.0/4";
char NetworkManager::_ntp1Buf[20] = "pool.ntp.org";
char NetworkManager::_ntp2Buf[20] = "time.google.com";

uint32_t NetworkManager::_wifiStartMs = 0;
bool NetworkManager::_staTried = false;
bool NetworkManager::_apStarted = false;
uint32_t NetworkManager::_lastRouterCheckMs = 0;
uint32_t NetworkManager::_lastNtpCheckMs = 0;
DNSServer NetworkManager::_dnsServer;

#if defined(ESP8266)
// File-scope statics for SNTP polling period control (accessible by extern "C" function)
static uint16_t s_ntpIntervalMin = 60;
static volatile bool s_ntpSyncedOnce = false;

// C-сумісна функція для керування періодом SNTP-опитування (ESP8266 LWIP)
extern "C" uint32_t sntp_update_delay_MS_rfc_not_less_than_15000() {
    if (!s_ntpSyncedOnce) {
        return 15000UL;  // поки не синхронізовано — кожні 15 сек
    }
    uint32_t ms = (uint32_t)s_ntpIntervalMin * 60000UL;
    return (ms < 15000UL) ? 15000UL : ms;
}
#endif // ESP8266

void NetworkManager::begin(const AppConfig& cfg) {
    if (strlen(cfg.wifiSsid) > 0) {
        // Спроба підключення до STA
        WiFi.mode(WIFI_STA);
        platSetHostname(cfg.deviceName);
        WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
        _wifiStartMs = millis();
        _staTried = true;
        _apStarted = false;
    } else {
        // Немає налаштованої мережі — флаг, AP розпочнеться в tick()
        _staTried = false;
        _apStarted = false;
    }
}

void NetworkManager::startApMode(const AppConfig& cfg, RuntimeStatus& st) {
    WiFi.mode(WIFI_AP_STA);

    char apSsid[48];
    snprintf(apSsid, sizeof(apSsid), "%s-Setup", cfg.deviceName);

    WiFi.softAP(apSsid, cfg.apPass);
    WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));

    // DNS сервер для Captive Portal
    _dnsServer.start(53, "*", IPAddress(192, 168, 4, 1));

    _apStarted = true;
    _staTried = false;

    st.apModeActive = true;
    st.wifiConnected = false;
    st.currentEpoch = 0;
    st.timeSynced = false;
}

void NetworkManager::stopApMode() {
    if (_apStarted) {
        _dnsServer.stop();
        WiFi.mode(WIFI_STA);
        _apStarted = false;
    }
}

void NetworkManager::applyTimezoneAndNtp(const AppConfig& cfg) {
    strncpy(_tzBuf, cfg.tzString, sizeof(_tzBuf) - 1);
    _tzBuf[sizeof(_tzBuf) - 1] = '\0';

    strncpy(_ntp1Buf, cfg.ntpServer1, sizeof(_ntp1Buf) - 1);
    _ntp1Buf[sizeof(_ntp1Buf) - 1] = '\0';

    strncpy(_ntp2Buf, cfg.ntpServer2, sizeof(_ntp2Buf) - 1);
    _ntp2Buf[sizeof(_ntp2Buf) - 1] = '\0';

    // Миттєва зміна часового поясу
    PlatformTime::applyTimezone(_tzBuf);

    // Період синхронізації
    PlatformTime::setSyncIntervalMinutes(cfg.ntpSyncIntervalMin);
#if defined(ESP8266)
    s_ntpIntervalMin = cfg.ntpSyncIntervalMin ? cfg.ntpSyncIntervalMin : 60;
#endif

    if (WiFi.status() == WL_CONNECTED) {
        PlatformTime::start(_tzBuf, _ntp1Buf, _ntp2Buf, "ua.pool.ntp.org");
    }
}

void NetworkManager::syncTimeNow(const AppConfig& /*cfg*/) {
    PlatformTime::syncNow(_ntp1Buf, _ntp2Buf, "ua.pool.ntp.org");
}

void NetworkManager::tick(uint32_t nowMs, const AppConfig& cfg, RuntimeStatus& st) {
    // Оновлюємо поточний час
    st.currentEpoch = (uint32_t)time(nullptr);
    st.timeSynced = (st.currentEpoch > 1700000000UL);

    if (st.timeSynced) {
#if defined(ESP8266)
        s_ntpSyncedOnce = true;
#endif
    }

    // Оновлюємо mDNS
    platMdnsUpdate();

    // Обробка DNS запитів (якщо в AP режимі)
    if (_apStarted) {
        _dnsServer.processNextRequest();
    }

    // ========================================================================
    // Wi-Fi менеджер
    // ========================================================================
    if (strlen(cfg.wifiSsid) == 0) {
        // Немає налаштованої мережі — залишаємось в AP
        if (!_apStarted) {
            startApMode(cfg, st);
        }
        st.wifiConnected = false;
        st.apModeActive = _apStarted;
        st.rssi = 0;
        st.ipStr[0] = '\0';
        return;
    }

    wl_status_t wifiStatus = WiFi.status();

    if (!_staTried && !_apStarted) {
        // Перший запуск — підключення до STA вже виконано в begin()
        _staTried = true;
        _wifiStartMs = nowMs;
    }

    if (wifiStatus == WL_CONNECTED) {
        // STA підключено — зупиняємо AP якщо був
        if (_apStarted) {
            stopApMode();
        }

        st.wifiConnected = true;
        st.apModeActive = false;
        st.rssi = WiFi.RSSI();

        IPAddress ip = WiFi.localIP();
        snprintf(st.ipStr, sizeof(st.ipStr), "%d.%d.%d.%d",
                 ip[0], ip[1], ip[2], ip[3]);

        // mDNS + NTP
        if (!MDNS.begin(cfg.deviceName)) {
            // mDNS не запущено — спробуємо ще раз пізніше
        } else {
            applyTimezoneAndNtp(cfg);
        }

        // NTP страховий таймер
        uint32_t ntpIntervalMs = (uint32_t)cfg.ntpSyncIntervalMin * 60000UL;
        if (ntpIntervalMs < 15000UL) ntpIntervalMs = 15000UL;

        bool ntpNeeded = false;
        if (!st.timeSynced) {
            if (nowMs - _lastNtpCheckMs >= 60000UL) {
                ntpNeeded = true;
            }
        } else if (nowMs - _lastNtpCheckMs >= ntpIntervalMs) {
            ntpNeeded = true;
        }

        // ESP32: власний таймер ресинхронізації
        if (PlatformTime::tick()) {
            ntpNeeded = true;
        }

        if (ntpNeeded) {
            syncTimeNow(cfg);
            _lastNtpCheckMs = nowMs;
        }
    } else {
        // STA не підключено
        if (!_apStarted) {
            // Чи минув таймаут 20 сек для спроби підключення?
            if (nowMs - _wifiStartMs >= 20000UL) {
                // Переходимо в AP режим
                startApMode(cfg, st);
            } else {
                // Ще чекаємо на STA підключення
                st.wifiConnected = false;
                st.apModeActive = false;
                st.rssi = 0;
                st.ipStr[0] = '\0';
            }
        } else {
            // В AP режимі — перевіряємо чи з'явиться роутер кожні 5 хв
            if (nowMs - _lastRouterCheckMs >= 300000UL) {
                _lastRouterCheckMs = nowMs;
                // Спроба реконекту до STA без скидання AP
                WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
                _staTried = true;
            }

            st.wifiConnected = false;
            st.apModeActive = true;
            st.rssi = 0;

            IPAddress apIp = WiFi.softAPIP();
            snprintf(st.ipStr, sizeof(st.ipStr), "%d.%d.%d.%d",
                     apIp[0], apIp[1], apIp[2], apIp[3]);
        }
    }
}

void NetworkManager::startManualAp(const AppConfig& cfg, RuntimeStatus& st) {
    // Для утримання кнопки 10 сек — примусовий AP режим
    WiFi.disconnect(true);
    delay(100);  // коротка пауза для від'єднання (допустимо тут, не в loop)
    startApMode(cfg, st);
}

bool NetworkManager::getLocalTm(struct tm& out) {
    time_t now = time(nullptr);
    if (now < 1700000000UL) {
        return false;
    }
    localtime_r(&now, &out);
    return true;
}
