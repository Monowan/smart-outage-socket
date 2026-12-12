# Changelog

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
