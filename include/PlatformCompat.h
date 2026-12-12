#ifndef PLATFORMCOMPAT_H
#define PLATFORMCOMPAT_H

// ============================================================
// Платформо-незалежний шар: ESP8266 та ESP32
// ============================================================
// Мета: один і той самий код проєкту має збиратися і працювати
// на ESP8266 (Wemos D1 Mini, NodeMCU v2/v3, ESP-12E) та
// ESP32 (ESP32-WROOM-32 DevKit).
//
// Відмінності, які тут зведено:
//   * WiFi / mDNS / WebServer / OTA-сервер / TLS-клієнт — різні класи
//   * MDNS.update() є лише на ESP8266
//   * configTime() — різні сигнатури
//   * SNTP-період — ESP8266 через sntp_update_delay_MS..., ESP32 через esp_sntp
//   * ADC — 10 біт (ESP8266) / 12 біт (ESP32)
//   * setBufferSizes() — лише BearSSL (ESP8266)
//   * setenv("TZ")/tzset() — лише ESP8266 (ESP32 потребує esp_sntp.h)
// ============================================================

#include <Arduino.h>

#if defined(ESP32)

// --------------------------------------------------------
// ESP32 (Arduino-ESP32)
// --------------------------------------------------------
#include <WiFi.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <HTTPUpdateServer.h>
#include <WiFiClientSecure.h>
#include <DNSServer.h>
#include <LittleFS.h>
#include <esp_sntp.h>

typedef WebServer            PlatWebServer;
typedef HTTPUpdateServer     PlatUpdateServer;
typedef WiFiClientSecure     PlatTlsClient;

// ESP32: HTTP-сервер не має arg("plain") у вигляді POST-тіла,
// але WebServer ESP32 підтримує це через _parseRequest → body.
#define PLAT_HAS_MDNS_UPDATE   0

// АЦП ESP32 — 12 біт (0..4095)
#define PLAT_ADC_MAX           4095.0f
#define PLAT_ADC_REF_V         3.3f

// ESP32 не має INPUT_PULLDOWN_16 (GPIO16 — лише ESP8266)
#define PLAT_HAS_PULLDOWN_16   0

#else

// --------------------------------------------------------
// ESP8266 (Arduino-ESP8266)
// --------------------------------------------------------
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPUpdateServer.h>
#include <WiFiClientSecure.h>
#include <DNSServer.h>
#include <LittleFS.h>

typedef ESP8266WebServer        PlatWebServer;
typedef ESP8266HTTPUpdateServer PlatUpdateServer;
typedef WiFiClientSecure        PlatTlsClient;

#define PLAT_HAS_MDNS_UPDATE   1

// АЦП ESP8266 — 10 біт (0..1023)
#define PLAT_ADC_MAX           1023.0f
#define PLAT_ADC_REF_V         3.2f

#define PLAT_HAS_PULLDOWN_16   1

#endif // ESP32 / ESP8266

// ============================================================
// Спільні хелпери
// ============================================================

// Ім'я WiFi-хоста (ESP32 — setHostname, ESP8266 — hostname)
inline void platSetHostname(const char* name) {
#if defined(ESP32)
    WiFi.setHostname(name);
#else
    WiFi.hostname(name);
#endif
}

// mDNS.update() — лише ESP8266
inline void platMdnsUpdate() {
#if PLAT_HAS_MDNS_UPDATE
    MDNS.update();
#endif
}

// TLS: налаштування буферів є лише у BearSSL (ESP8266)
inline void platTlsTune(PlatTlsClient& c) {
    c.setInsecure();
    c.setTimeout(4500);
#if defined(ESP8266)
    // BearSSL: обмеження розміру буферів для економії RAM
    if (ESP.getFreeHeap() >= 20000) {
        c.setBufferSizes(4096, 1024);
    }
#endif
}

// АЦП: максимальне значення сирого коду
inline float platAdcMax() { return PLAT_ADC_MAX; }
inline float platAdcRefV() { return PLAT_ADC_REF_V; }

#endif // PLATFORMCOMPAT_H
