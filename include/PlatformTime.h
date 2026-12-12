#ifndef PLATFORMTIME_H
#define PLATFORMTIME_H

#include <Arduino.h>
#include "PlatformCompat.h"

// ============================================================
// Час і часовий пояс — абстракція для ESP8266 / ESP32
// ============================================================
// ESP8266:
//   configTime(tz, ntp1, ntp2, ntp3) + перехоплення
//   sntp_update_delay_MS_rfc_not_less_than_15000() для інтервалу.
// ESP32:
//   configTime(0,0,ntp...) + setenv("TZ", ...) / tzset()
//   (POSIX-рядок підтримується libc ESP32) та esp_sntp_set_time_sync_notification_cb
//   для періодичної пересинхронізації.
// ============================================================

namespace PlatformTime {

// Перезапустити NTP-синхронізацію (негайно).
void syncNow(const char* ntp1, const char* ntp2, const char* ntp3);

// Запустити NTP-синхронізацію з урахуванням часового поясу (tz — POSIX-рядок).
void start(const char* tz, const char* ntp1, const char* ntp2, const char* ntp3);

// Встановити часовий пояс (POSIX TZ, наприклад "EET-2EEST,M3.5.0/3,M10.5.0/4").
// Викликається після setenv("TZ") на ESP8266.
void applyTimezone(const char* tz);

// Задати інтервал повторної NTP-синхронізації (хвилини).
void setSyncIntervalMinutes(uint16_t minutes);

// Tick — викликається щосекунди; повертає true, якщо потрібна ресинхронізація.
bool tick();

} // namespace PlatformTime

#endif // PLATFORMTIME_H
