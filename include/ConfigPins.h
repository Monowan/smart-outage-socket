#ifndef CONFIGPINS_H
#define CONFIGPINS_H

// Wemos D1 Mini (ESP8266) — розповіdinювання пінів
#define PIN_RELAY      14  // D5 / GPIO14 — керування реле
#define PIN_DHT        12  // D6 / GPIO12 — датчик температури/вологи
#define PIN_OLED_SDA    4  // D2 / GPIO4  — I2C SDA
#define PIN_OLED_SCL    5  // D1 / GPIO5  — I2C SCL
#define PIN_LED         2  // D4 / GPIO2  — вбудований LED
#define PIN_BUTTON      0  // D3 / GPIO0  — кнопка FLASH
#define PIN_ADC         A0 // АЦП — вимірювання напруги/струму
#define PIN_ADC_VOLT    A0 // АЦП канал напруги мережі

#endif // CONFIGPINS_H
