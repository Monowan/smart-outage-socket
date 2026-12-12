#ifndef NETWORKMANAGER_H
#define NETWORKMANAGER_H

#include <Arduino.h>
#include "PlatformCompat.h"
#include <time.h>
#include "DataModels.h"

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
