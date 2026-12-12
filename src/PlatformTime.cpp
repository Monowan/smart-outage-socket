#include "PlatformTime.h"
#include <time.h>

#if defined(ESP8266)
#include <sntp.h>
#include <coredecls.h>
#endif

// ============================================================
// Реалізація PlatformTime
// ============================================================

namespace PlatformTime {

#if defined(ESP32)

// ESP32 (Arduino-ESP32 2.0.x / ESP-IDF 4.4):
//   configTzTime(tz, ntp1, ntp2, ntp3) — встановлює POSIX TZ
//   (setenv + tzset) та запускає SNTP-поллінг.
//   Періодичну ресинхронізацію забезпечує власний таймер.

static uint16_t s_intervalMin = 60;
static bool s_syncedOnce = false;
static uint32_t s_lastSyncMs = 0;
static bool s_syncRequested = false;

// callback від SNTP — викликається при успішній синхронізації
static void onTimeSync(struct timeval* tv) {
    (void)tv;
    s_syncedOnce = true;
}

void applyTimezone(const char* tz) {
    // Встановлення POSIX-часового поясу (без перезапуску NTP)
    setenv("TZ", tz, 1);
    tzset();
}

void setSyncIntervalMinutes(uint16_t minutes) {
    s_intervalMin = minutes ? minutes : 60;
}

void syncNow(const char* ntp1, const char* ntp2, const char* ntp3) {
    if (!s_syncedOnce) {
        esp_sntp_set_time_sync_notification_cb(onTimeSync);
    }
    configTime(0, 0, ntp1, ntp2, ntp3);
    s_lastSyncMs = millis();
    s_syncRequested = false;
}

// Запуск NTP з урахуванням часового поясу
void start(const char* tz, const char* ntp1, const char* ntp2, const char* ntp3) {
    esp_sntp_set_time_sync_notification_cb(onTimeSync);
    configTzTime(tz, ntp1, ntp2, ntp3);
    s_lastSyncMs = millis();
    s_syncRequested = false;
}

bool tick() {
    if (s_syncRequested) {
        return true;
    }
    uint32_t intervalMs = (uint32_t)s_intervalMin * 60000UL;
    if (intervalMs < 60000UL) intervalMs = 60000UL;
    if (s_syncedOnce && (millis() - s_lastSyncMs >= intervalMs)) {
        s_syncRequested = true;
        return true;
    }
    return false;
}

#else // ESP8266

// ESP8266:
//   configTime(tz, ntp1, ntp2, ntp3) — POSIX TZ підтримується ядром.
//   Періодичний інтервал — через перехоплення
//   sntp_update_delay_MS_rfc_not_less_than_15000() (LWIP).

static uint16_t s_intervalMin = 60;
static volatile bool s_syncedOnce = false;

extern "C" uint32_t sntp_update_delay_MS_rfc_not_less_than_15000();

void applyTimezone(const char* tz) {
    (void)tz; // TZ встановлюється у NetworkManager через setenv()
}

void setSyncIntervalMinutes(uint16_t minutes) {
    s_intervalMin = minutes ? minutes : 60;
}

void syncNow(const char* ntp1, const char* ntp2, const char* ntp3) {
    sntp_stop();
    configTime("EET-2EEST,M3.5.0/3,M10.5.0/4", ntp1, ntp2, ntp3);
    sntp_init();
}

void start(const char* tz, const char* ntp1, const char* ntp2, const char* ntp3) {
    setenv("TZ", tz, 1);
    tzset();
    sntp_stop();
    configTime(tz, ntp1, ntp2, ntp3);
    sntp_init();
}

bool tick() {
    (void)s_intervalMin;
    return false;
}

#endif // ESP32 / ESP8266

} // namespace PlatformTime
