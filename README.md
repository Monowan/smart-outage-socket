# Smart Outage Socket

Розумна Wi-Fi розетка / міні-ПЛК на **ESP8266 (Wemos D1 Mini, NodeMCU v2/v3, ESP-12E)** та **ESP32 (ESP32-WROOM-32 DevKit V1, ESP32-C3 DevKitC-02)** з контролем напруги, автокалібруванням нагріву, мультиреле, OLED, Web UI та Telegram.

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
| ![Дашборд](docs/assets/ui_dashboard_2.png) | ![Графіки](docs/assets/ui_charts_2.png) |
| **Таймлайн реле (24 години)** | **Мобільна версія** |
| ![Таймлайн реле](docs/assets/ui_relay_timeline.png) | ![Мобільна](docs/assets/ui_mobile_2.png) |
| **Конструктор Реле і Правил** | **Налаштування Telegram** |
| ![Правила](docs/assets/ui_rules_2.png) | ![Telegram](docs/assets/ui_telegram.png) |

[Усі екрани Web UI](docs/WEB_UI.md)

### Режими OLED-дисплея

![Стани OLED](docs/assets/oled_states_showcase_2.png)

**Екран 0 — Основний:** час, стан реле, напруга, температура/вологість, перелік реле, цільова температура, причина стану.

![OLED екран 0](docs/assets/oled_screen0.png)

**Екран 1 — Час роботи реле за 24 год:** стовпчикові діаграми відсотку роботи кожного реле за добу.

![OLED екран 1](docs/assets/oled_screen1.png)

**Екран 2 — Історія температури:** sparkline графік температури з мінімальними та максимальними значеннями.

![OLED екран 2](docs/assets/oled_screen2.png)

**Екран 3 — Мережа:** IP-адреса, RSSI, стан MQTT та Telegram, поточна дата.

![OLED екран 3](docs/assets/oled_screen3.png)

**Екран 4 — Режим AP:** SSID, пароль, IP 192.168.4.1 для першого налаштування через Captive Portal.

![OLED екран 4](docs/assets/oled_screen4.png)

**Екран 5 — Енергія:** спожито кВт·год, вільна пам'ять, стани вхідів IN0–IN3.

![OLED екран 5](docs/assets/oled_screen5.png)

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

### Мінімальне наявне управління

- **VoltProtect** — вимкнення при виході напруги за межі
- **DHT11/22** — температура, вологість, dhtEnabled toggle

### Інтеграції
- **MQTT** — Home Assistant Auto-Discovery (switch, climate, sensors, binary_sensors)
- **Telegram** — команди /on /off /auto /relays /inputs /status /temp /timer /time /calibrate /reboot, фільтр за списком користувачів (tgUserIds — через кому)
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
    NTP --> ST
    ST --> RA
    RE --> RA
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
| Чи є моніторинг відключень світла? | Ні, функція видалена у v1.2.0. Залишений 24-годинний таймлайн реле на веб-дашборді. |
| Як калібрувати напругу? | Мультиметром у вкладці Система |

## Ліцензія

MIT License — див. [LICENSE](LICENSE)
