# Smart Outage Socket

Розумна Wi-Fi розетка / міні-ПЛК на **ESP8266 (Wemos D1 Mini)** з контролем напруги, автокалібруванням нагріву, моніторингом відключень світла, мультиреле, OLED, Web UI та Telegram.

![CI](https://github.com/Monowan/smart-outage-socket/actions/workflows/ci.yml/badge.svg)
![Release](https://img.shields.io/github/v/release/Monowan/smart-outage-socket)
![License](https://img.shields.io/badge/license-MIT-green)
![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP8266-blue)
![Multi-Relay](https://img.shields.io/badge/Multi--Relay-PLC-orange)
![Home Assistant](https://img.shields.io/badge/Home%20Assistant-MQTT-blue)
![Telegram](https://img.shields.io/badge/Telegram-Bot-blue)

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

![Принципова схема](docs/schematic.png)

| Пін | GPIO | Призначення |
|-----|------|-------------|
| D0 | 16 | Вільний / Реле #2 |
| D1 | 5 | I2C SCL (OLED) |
| D2 | 4 | I2C SDA (OLED) |
| D3 | 0 | Системна кнопка FLASH |
| D4 | 2 | Вбудований LED |
| D5 | 14 | Реле #0 (default) |
| D6 | 12 | DHT11/22 |
| D7 | 13 | Системна кнопка |
| D8 | 15 | LED (зовнішній) |
| A0 | A0 | АЦП — напруга/фоторезистор |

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
