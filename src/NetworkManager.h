#ifndef NETWORKMANAGER_H
#define NETWORKMANAGER_H

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <DNSServer.h>
#include <ESP8266mDNS.h>
#include <time.h>
#include <coredecls.h>
#include <sntp.h>
#include "DataModels.h"

// Глобальна C-сумісна функція для керування періодом SNTP-опитування
extern "C" uint32_t sntp_update_delay_MS_rfc_not_less_than_15000();

class NetworkManager {
public:
    static void begin(const AppConfig& cfg);
    static void tick(uint32_t nowMs, const AppConfig& cfg, RuntimeStatus& st);
    static void applyTimezoneAndNtp(const AppConfig& cfg);
    static void syncTimeNow(const AppConfig& cfg);
    static void startManualAp(const AppConfig& cfg, RuntimeStatus& st);
    static bool getLocalTm(struct tm& out);

private:
    static void startApMode(const AppConfig& cfg, RuntimeStatus& st);
    static void stopApMode();

    static char _tzBuf[30];
    static char _ntp1Buf[20];
    static char _ntp2Buf[20];

    static uint32_t _wifiStartMs;
    static bool _staTried;
    static bool _apStarted;
    static uint32_t _lastRouterCheckMs;
    static uint32_t _lastNtpCheckMs;
    static DNSServer _dnsServer;
};

#endif // NETWORKMANAGER_H
