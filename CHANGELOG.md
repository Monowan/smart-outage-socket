# Changelog

## [1.2.2] — 2026-12-13

### Додано
- **Реальні скріншоти веб-інтерфейсу** у `docs/assets/` — рендерені з вихідних файлів `data/index.html`, `data/style.css`, `data/app.js` через браузер: дашборд, графіки, реле та правила, розклад, налаштування
- **Скріншоти п’яти OLED-екранів** — основний, час роботи реле, історія температури, мережа та режим AP

### Змінено
- OLED-скріншоти рендеряться з координатами `src/OledDisplay.cpp` та оригінальним растровим шрифтом Adafruit 5×7 із `glcdfont.c`
- `README.md` — прибрано showcase з усіма екранами, оновлено реальні скріншоти та FAQ про підтримку ESP32

### Виправлено
- Читабельність тексту OLED-скріншотів: текст більше не виходить за межі 128×64 і не містить зайвих проміжків

## [1.2.1] — 2026-12-13

### Додано
- **`tgUserIds`** — список користувачів Telegram-боту (замість одного `tgUserId`), підтримка кількох User ID через кому

### Змінено
- `DataModels.h` — `tgUserId[16]` замінено на `tgUserIds[64]`
- `TelegramBotModule.cpp` — авторизація перевіряє `fromId` проти списку `tgUserIds`
- `WebServerManager.cpp` — `tgUserIds` у settings GET/POST з маскою `***`
- `config.example.json` — `tgUserIds` замість `tgUserId`
- `data/index.html` — поле `setTgUserIds` з підсказкою через кому
- `data/app.js` — `saveSettings`/`updateSettingsForm` оновлено для `tgUserIds`
- `README.md` — візуальний огляд оновлено, `tgUserIds` у інтеграціях

## [1.2.0] — 2026-12-13

### Видалено
- **OutageAdvisor та OutageMonitor** — повністю вилучено з бекенду, OLED та Web UI (файли `src/OutageMonitor.*`, `lib/SmartCore/OutageAdvisor.*`, endpoint `/api/outage/refresh`, `/api/outage/manual`)
- `boostDeltaC` — вилучено з `DataModels.h`, `ConfigManager.cpp`, `WebServerManager.cpp`, прикладів і UI
- `useOutageAdvisor` — прибрано з `data/automation.example.json` та `data/config.example.json`
- `outageEnabled`, `outageToday`, `outageTomorrow`, `outageBoostActive`, `outageConflictDetected` — прибрано зі стану Web UI

### Додано
- **Поле `tgUserIds`** у `AppConfig` — фільтр вхідних повідомлень Telegram-боту за списком User ID (розділені комами, лише ці користувачі можуть давати команди)
- **Таймлайн реле на веб-дашборді** — `relayTimeline` з `/api/status` (48 піво годинавних комірок), `relayEvents` з `/api/history`, відлік до наступного перемикання
- **Дії `on`/`off` для реле** у `handleRelaysPost()` на додачу до `toggle`/`auto`/`delete`/add-update
- **Синхронізація `g_scheduleSlots`** після `handleSettingsPost` (`enabled`, `startMin`, `endMin`, `daysMask = 0x7F`, `mode = 0`, `targetTempC`) — розклад застосовується без перезавантаження

### Змінено
- `data/app.js` — повне переписування без outage-API, із таймлайнами реле, відліками, динамічними реле/входами/правилами, графіками на canvas, калібруванням, розкладом, формою налаштувань (MQTT, Telegram, DHT/термостат), backup/restore/CSV/reboot
- `data/index.html` — додано поле `tgUserId` у панелі Telegram API
- `data/style.css` — мобільна адаптація (горизонтальний скрол навігації, 2-колонкові картки, touch-кнопки, без auto-zoom на iOS)
- `WebServerManager.cpp` — `calibPoints` у `/api/history` — валідний JSON-масив `[elapsedMin,tempC]`; секрети `"***"` не перезаписуються під час POST; `restartRequired` при зміні Wi-Fi/MQTT/Telegram/DHT
- `OledDisplay.cpp/.h` — 6 сторінок без outage, англійські підписи, `DHT OFF`/`DHT ERR` коли DHT відключений

### Виправлено
- `src/main.cpp` — додано `#include "RuleEngine.h"` для `RuleEvalContext` і `evaluateRule` ( build помилка всіх 5 env)

### Тести та збірка
- `pio test -e native` — 46/46 тестів PASSED
- Збірка всіх 5 апаратних env — SUCCESS (d1_mini, nodemcuv2, generic_esp8266, esp32dev, esp32-c3-devkitc-02)

## [1.1.0] — 2026-12-12

### Додано
- **Мультиплатформність** — підтримка ESP8266 (d1_mini, nodemcuv2, generic_esp8266) та ESP32 (esp32dev, esp32-c3-devkitc-02)
- **Платформо-незалежний шар** — PlatformCompat.h (WiFi/mDNS/WebServer/TLS/OTA), PlatformTime.h (NTP/SNTP), ConfigPins.h з board-specific пінами
- **Оновлений CI** — матриця збірки: 3 ESP8266 + 2 ESP32 envs + native tests
- **Готові пребілди** — firmware.bin + littlefs.bin для всіх 5 платформ

### Змінено
- NetworkManager, WebServerManager, TlsScheduler, OutageMonitor, MqttSmartHome, TelegramBotModule, IOControls, SensorsManager — переписано під обидві архітектури
- ADC: ESP8266 10-bit (1023/3.2V), ESP32 12-bit (4095/3.3V) з attenuation
- GPIO валідація: board-specific списки дозволених пінів
- SNTP: ESP8266 через sntp_update_delay_MS... hook, ESP32 через esp_sntp + configTzTime
- MDNS.update() — лише ESP8266; ESP32 не потребує оновлення
- TLS: BearSSL WiFiClientSecure (ESP8266) vs NetworkClientSecure (ESP32); setBufferSizes лише ESP8266
- OTA: ESP8266HTTPUpdateServer / ESP32 HTTPUpdateServer (спільний API)

### Виправлено
- ESP32 WebServer Print& reference (WiFiClient копіюється)
- ESP32 MDNS без update()
- ESP32 GPIO34-39 input-only handling
- ESP32 ADC1 only (GPIO32-39), ADC2 уникано

## [1.0.0] — 2026-12-11

### Додано
- **Мультиреле (Multi-Relay PLC)** — довільна кількість RelayChannel з незалежними налаштуваннями
- **InputChannel** — цифрові (Direct/Latch) та аналогові (Raw/Scaled) входи
- **RuleEngine** — конструктор правил-залежностей з гістерезисом, діапазонами, фронтами
- **Динамічні піни** — валідація GPIO, перевірка конфліктів, boot-піни
- **6 екранів OLED** — головний, графік відключень, sparkline, система, AP, аварія
- **MQTT Auto-Discovery** — switch, climate, sensors, binary_sensors для всіх каналів
- **Telegram-бот** — команди /on /off /auto /relays /inputs /status /temp /timer /outages /time /calibrate /reboot
- **Веб-інтерфейс** — дашборд, 5 графіків, конструктор правил, розклад, налаштування
- **Автокалібрування нагріву** — ThermalCalibrator з k_heat, lagMinutes
- **Optimal Start** — розрахунок часу ввімкнення опалення
- **OutageAdvisor** — 8 сценаріїв компенсації відключень
- **Захист напруги** — VoltProtect з гістерезисом
- **NTP + часові пояси** — POSIX TZ, періодична синхронізація
- **OTA оновлення** — /update через веб
- **Captive Portal** — AP режим для першого запуску

### Технічні деталі
- Платформа: ESP8266 (Wemos D1 Mini)
- RAM: ~49% (≤68%)
- Flash: ~55%
- Тести: 49/49 PASSED (native)
- LittleFS: компактний веб-інтерфейс без CDN

### Документація
- README.md з галереєю
- WIRING.md — схема, піни, BOM, калібрування
- SAFETY.md — електробезпека 230V
- RULES.md — конструктор правил
- OUTAGES.md — Yasno / GitHub / Custom JSON
- API.md — REST + MQTT
- TELEGRAM.md — команди бота
- WEB_UI.md — огляд вкладок
- DISPLAY_MODES.md — стани OLED
