# Changelog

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
