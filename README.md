# Smart Outage Socket

Розумна Wi-Fi розетка / міні-ПЛК на **ESP8266 (Wemos D1 Mini, NodeMCU v2/v3, ESP-12E)** та **ESP32 (ESP32-WROOM-32 DevKit V1, ESP32-C3 DevKitC-02)** з контролем напруги, автокалібруванням нагріву, моніторингом відключень світла, мультиреле, OLED, Web UI та Telegram.

![CI](https://github.com/Monowan/smart-outage-socket/actions/workflows/ci.yml/badge.svg)
![Release](https://img.shields.io/github/v/release/Monowan/smart-outage-socket)
![License](https://img.shields.io/badge/license-MIT-green)
![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP8266%20%7C%20ESP32-blue)
![Multi-Relay](https://img.shields.io/badge/Multi--Relay-PLC-orange)
![Home Assistant](https://img.shields.io/badge/Home%20Assistant-MQTT-blue)
![Telegram](https://img.shields.io/badge/Telegram-Bot-blue)

## Підтримувані платформи

| Платформа | Плата | MCU | RAM | Flash | Статус |
|-----------|-------|-----|-----|-------|--------|
| **ESP8266** | `d1_mini` (Wemos D1 Mini) | ESP8266EX | 80 KB | 1 MB | ✅ |
| **ESP8266** | `nodemcuv2` (NodeMCU v2/v3) | ESP8266EX | 80 KB | 4 MB | ✅ |
| **ESP8266** | `generic_esp8266` (ESP-12E) | ESP8266EX | 80 KB | 4 MB | ✅ |
| **ESP32** | `esp32dev` (DOIT ESP32 DEVKIT V1) | ESP32-WROOM-32 | 320 KB | 4 MB | ✅ |
| **ESP32** | `esp32-c3-devkitc-02` | ESP32-C3 | 320 KB | 4 MB | ✅ |

Усі збірки проходять CI (native tests + firmware + LittleFS). Готові пребілди доступні у [Releases](https://github.com/Monowan/smart-outage-socket/releases).

## Зміст

- [Візуальний огляд](#візуальний-огляд)
- [Можливості](#можливості)
- [Архітектура](#архітектура)
- [Схема підключення](#схема-підключення)
- [Швидкий старт](#швидкий-старт)
- [Документація](#документація)
- [FAQ](#faq)

## Візуальний огляд

| Дашборд | Графіки |
|---------|---------|
| ![Дашборд](docs/assets/ui_dashboard.png) | ![Графіки](docs/assets/ui_charts.png) |
| **Конструктор Реле і Правил** | **Мобільна версія** |
| ![Правила](docs/assets/ui_rules.png) | ![Мобільна](docs/assets/ui_mobile.png) |

[Усі екрани Web UI](docs/WEB_UI.md)

### Режими OLED-дисплея

![Стани OLED](docs/assets/oled_states_showcase.png)

[Опис усіх режимів OLED та LED](docs/DISPLAY_MODES.md)

## Можливості

### Незалежні модулі
- **Термостат** — гістерезис, цільова температура, режим heat/cool
- **Таймер** — зворотний відлік, циклічний
- **Розклад** — 8 слотів на тиждень, дні тижня, режим thermostat/switch
- **Optimal Start** — розрахунок часу ввімкнення опалення

### Мультиреле та Конструктор правил
- **Довільна кількість реле** — RelayChannel з незалежними модулями
- **InputChannel** — цифрові (Direct/Latch), аналогові (Raw/Scaled)
- **RuleEngine** — правила-залежності з гістерезисом, діапазонами, фронтами

### Автокалібрування + Optimal Start
- Вимірювання швидкості нагріву/охолодження
- Розрахунок lagMinutes
- Автоматичний оптимальний старт

### Моніторинг відключень + 8 сценаріїв
- Yasno API / GitHub outage-data-ua / Custom JSON
- Сценарії: раніше+перегрів, лише перегрів, пропуск марних, повідомлення

### Періодичний NTP + Часові пояси
- POSIX TZ рядки (EET-2EEST для України)
- Періодична синхронізація

### Захист напруги й DHT11
- VoltProtect — вимкнення при виході за межі
- DHT11/22 — температура, вологість, dhtEnabled toggle

### Інтеграції
- **MQTT** — Home Assistant Auto-Discovery (switch, climate, sensors, binary_sensors)
- **Telegram** — команди /on /off /auto /relays /inputs /status /temp /timer /outages /time /calibrate /reboot
- **OLED** — 6 екранів станів
- **Web UI** — дашборд, графіки, конструктор, розклад, налаштування

## Архітектура

```mermaid
flowchart TD
    subgraph S1 ["Шар 1: Вхід і сенсори"]
        DHT11[("DHT11")]
        ADC[("ADC A0")]
        BTN[("Кнопка")]
        INPUTS[("InputChannel")]
        NTP[("NTP")]
        OUTAGE[("Outage API")]
        WEB[("Web UI")]
        MQTT[("MQTT")]
        TG[("Telegram")]
    end

    subgraph S2 ["Шар 2: Логіка"]
        RE[("RuleEngine")]
        VP[("VoltProtect")]
        TC[("ThermalCalibrator")]
        MO[("ManualOverride")]
        TM[("TimerModule")]
        OA[("OutageAdvisor")]
        OS[("OptimalStart")]
        ST[("Schedule + Thermostat")]
    end

    subgraph S3 ["Шар 3: Арбітр і вихід"]
        RA[("RelayArbiter")]
        IO[("IOControls")]
        HL[("HistoryLogger")]
        OD[("OLED")]
        UI[("Web UI / HA / Telegram")]
    end

    DHT11 --> ST
    DHT11 --> RE
    ADC --> VP
    ADC --> RE
    VP --> RA
    BTN --> MO
    INPUTS --> RE
    MO --> RA
    TM --> RA
    OS --> ST
    ST --> RA
    RE --> RA
    OUTAGE --> OA
    NTP --> OA
    OA --> RA
    TC --> RA
    WEB --> MO
    MQTT --> MO
    TG --> MO
    RA --> IO
    RA --> HL
    IO --> OD
    HL --> UI
    OD --> UI
```

## Схема підключення

### Дефолтна розпіновка Wemos D1 Mini

| Пін | GPIO | Призначення | Примітка |
|-----|------|-------------|----------|
| **D0** | 16 | Вільний / Реле #2 | Не використовується за замовчуванням |
| **D1** | 5 | I2C SCL (OLED) | Обов'язково для дисплея |
| **D2** | 4 | I2C SDA (OLED) | Обов'язково для дисплея |
| **D3** | 0 | Системна кнопка FLASH | Вбудована кнопка, boot-режим |
| **D4** | 2 | Вбудований LED | Синій LED на платі |
| **D5** | 14 | **Реле #0 (default)** | Основне реле, можна перепризначити |
| **D6** | 12 | DHT11/22 | Датчик температури/вологості |
| **D7** | 13 | Системна кнопка | Зовнішня кнопка (опціонально) |
| **D8** | 15 | LED (зовнішній) | Індикатор стану (опціонально) |
| **A0** | A0 | АЦП — напруга/фоторезистор | Дільник напруги або аналоговий датчик |

### Схема з'єднань (текстова)

```
Wemos D1 Mini
┌─────────────────┐
│  D0 (GPIO16) ───┼─── Вільний / Реле #2
│  D1 (GPIO5)  ───┼─── I2C SCL ─── OLED SSD1306
│  D2 (GPIO4)  ───┼─── I2C SDA ─── OLED SSD1306
│  D3 (GPIO0)  ───┼─── Кнопка FLASH (вбудована)
│  D4 (GPIO2)  ───┼─── LED (вбудований, синій)
│  D5 (GPIO14) ───┼─── Реле #0 (IN)
│  D6 (GPIO12) ───┼─── DHT11/22 (DATA)
│  D7 (GPIO13) ───┼─── Кнопка (зовнішня, до GND)
│  D8 (GPIO15) ───┼─── LED (зовнішній, через резистор)
│  A0          ───┼─── АЦП (дільник напруги / фоторезистор)
│  3V3         ───┼─── Живлення 3.3V (OLED, DHT11)
│  5V          ───┼─── Живлення 5V (реле, якщо потрібно)
│  GND         ───┼─── Загальний (GND)
└─────────────────┘
```

### Живлення

| Компонент | Напруга | Підключення |
|-----------|---------|-------------|
| Wemos D1 Mini | 5V (USB) або 3.3V | USB / пін 5V |
| OLED SSD1306 | 3.3V | 3V3 + GND |
| DHT11/22 | 3.3V–5V | 3V3 + GND |
| Реле (модуль) | 5V | 5V + GND |
| LED зовнішній | 3.3V | D8 → резистор → LED → GND |

## Швидкий старт

### Вимоги
- PlatformIO Core
- Python 3.11+
- Wemos D1 Mini (ESP8266)

### Збірка і прошивка

```bash
# Прошивка
pio run -e d1_mini -t upload

# Файлова система (веб-інтерфейс)
pio run -e d1_mini -t uploadfs
```

### Перший запуск

1. Увімкніть пристрій
2. Підключіться до AP `smart-socket-Setup` (пароль: `12345678`)
3. Відкрийте `http://192.168.4.1`
4. Налаштуйте Wi-Fi у вкладці **Система**

### OTA оновлення

Відкрийте `http://<ip>/update` і завантажте новий `firmware.bin`.

## Документація

- [Детальна схема, піни розширення та BOM](docs/WIRING.md)
- [Електробезпека 230В](docs/SAFETY.md)
- [Конструктор залежностей і правил](docs/RULES.md)
- [Графіки відключень](docs/OUTAGES.md)
- [Веб-інтерфейс](docs/WEB_UI.md)
- [Режими OLED](docs/DISPLAY_MODES.md)
- [REST API та MQTT](docs/API.md)
- [Telegram-бот](docs/TELEGRAM.md)
- [Наклейка на корпус для друку](docs/enclosure_label.html)

## FAQ

| Питання | Відповідь |
|---------|-----------|
| Чи можна використовувати ESP32? | Ні, тільки ESP8266 (Wemos D1 Mini) |
| Чи потрібен зовнішній CDN? | Ні, все офлайн, без зовнішніх залежностей |
| Скільки реле можна додати? | Довільна кількість (обмежено GPIO) |
| Чи працює без OLED? | Так, OLED опціональний |
| Чи можна керувати без Telegram? | Так, Telegram опціональний |
| Як калібрувати напругу? | Мультиметром у вкладці Система |

## Ліцензія

MIT License — див. [LICENSE](LICENSE)
