#ifndef CONFIGPINS_H
#define CONFIGPINS_H

// ============================================================
// Мультиплатформенні піни — ESP8266 та ESP32
// ============================================================
// Проєкт підтримує:
//   ESP8266: d1_mini, nodemcuv2, esp8266_generic
//   ESP32:   esp32dev (ESP32-WROOM-32 / DOIT ESP32 DEVKIT V1)
//           esp32-c3-devkitc-1
// Розпіновка для кожної плати — нижче, через #ifdef BOARD_*.
// ============================================================

#if defined(ESP32)

// --------------------------------------------------------
// ESP32-WROOM-32 (DOIT ESP32 DEVKIT V1 / NodeMCU-32S)
// 30-пиновий DevKit:
//   I2C: SDA=GPIO21, SCL=GPIO22
//   Вільні IO: 13, 14, 16, 17, 18, 19, 23, 25, 26, 27, 32, 33
//   АЦП (analogRead): GPIO32..GPIO39 (лише ADC1 — не конфліктує з Wi-Fi)
// --------------------------------------------------------
#define PIN_RELAY      26   // Реле #0 (default)
#define PIN_RELAY2     27   // Реле #1 (запас)
#define PIN_DHT        4    // DHT11/22 DATA
#define PIN_OLED_SDA   21   // I2C SDA
#define PIN_OLED_SCL   22   // I2C SCL
#define PIN_LED        2    // Вбудований LED (на більшості DevKit)
#define PIN_BUTTON     0    // Кнопка BOOT
#define PIN_ADC        34   // АЦП — вимірювання напруги
#define PIN_ADC_VOLT   34   // АЦП канал напруги мережі

// Максимальний GPIO для динамічних каналів (ESP32: 0..39)
#define BOARD_GPIO_MIN 0
#define BOARD_GPIO_MAX 39
// GPIO, які НЕ можна використовувати (strapping / flash / UART)
#define BOARD_GPIO_BLOCKED_MASK 0x00000003UL /* пізніше визначається точніше */
// АЦП на ESP32 — 12-бітний (0..4095), референс ~3.3V
#define BOARD_ADC_MAX   4095.0f
#define BOARD_ADC_REF_V 3.3f
// ESP32: аналоговий вхід лише ADC1 (GPIO32..39)
#define BOARD_ANALOG_MIN 32
#define BOARD_ANALOG_MAX 39

#else // ESP8266

// --------------------------------------------------------
// ESP8266 — Wemos D1 Mini (default)
// --------------------------------------------------------
#define PIN_RELAY      14   // D5 / GPIO14 — керування реле
#define PIN_RELAY2     16   // D0 / GPIO16 — другий реле (запас)
#define PIN_DHT        12   // D6 / GPIO12 — датчик температури/вологи
#define PIN_OLED_SDA    4   // D2 / GPIO4  — I2C SDA
#define PIN_OLED_SCL    5   // D1 / GPIO5  — I2C SCL
#define PIN_LED         2   // D4 / GPIO2  — вбудований LED
#define PIN_BUTTON      0   // D3 / GPIO0  — кнопка FLASH
#define PIN_ADC         17  // A0 — АЦП (вимірювання напруги/струму)
#define PIN_ADC_VOLT    17  // A0 — АЦП канал напруги мережі

#define BOARD_GPIO_MIN 0
#define BOARD_GPIO_MAX 16
#define BOARD_ADC_MAX   1023.0f
#define BOARD_ADC_REF_V 3.2f

#endif // ESP32/ESP8266

// ============================================================
// Спільні константи
// ============================================================

// Максимальна кількість точок калібрування (обмеження масиву points[20])
#define CALIB_MAX_POINTS 20

#endif // CONFIGPINS_H
