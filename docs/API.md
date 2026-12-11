# REST API та MQTT Smart Outage Socket

## REST Endpoints

### GET /api/status

Поточний стан пристрою.

**Відповідь:**
```json
{
  "tempC": 22.4, "humidity": 48, "dhtValid": true,
  "voltageV": 229.1, "voltageAlert": false,
  "relayOn": true, "relayReason": "THM_HEAT",
  "effectiveTargetTempC": 22.0,
  "wifiConnected": true, "apModeActive": false,
  "ipStr": "192.168.1.45", "rssi": -58,
  "timeSynced": true, "currentEpoch": 1733900000,
  "totalWh": 2840.5, "freeHeap": 29696,
  "manualOverrideActive": false, "manualOverrideOn": false,
  "thermostatEnabled": true, "schedulesEnabled": true, "outageEnabled": true
}
```

### GET /api/history

Історія вимірювань за 24 години.

**Відповідь:**
```json
{
  "history": {
    "t": [1733900000, ...],
    "temp": [22.1, 22.3, ...],
    "hum": [48, 49, ...],
    "volt": [229.0, 229.2, ...],
    "duty": [50, 60, ...]
  },
  "calibPoints": [[0, 19.0], [2, 19.3], ...],
  "outageToday": [0,0,0,...],
  "outageTomorrow": [0,0,0,...]
}
```

### GET /api/automation

Динамічні канали: реле, входи, правила.

**Відповідь:**
```json
{
  "relays": [{"id":0,"name":"Обігрівач","gpioPin":14,"isOn":true,...}],
  "inputs": [{"id":0,"name":"Кнопка","mode":1,"currentValue":1.0,...}],
  "rules": [{"id":0,"name":"Витяжка","targetRelayId":1,...}]
}
```

### GET /api/pins

Статус пінів D1 Mini.

**Відповідь:**
```json
{
  "pins": [
    {"gpio":0,"name":"D3","note":"Boot pin!","busy":true},
    {"gpio":14,"name":"D5","note":"Relay","busy":false}
  ]
}
```

### GET /api/settings

Поточна конфігурація (паролі маскуються `***`).

### POST /api/settings

Зберегти конфігурацію. Поля оновлюються частково.

### POST /api/relay

Керування основним реле.

**Тіло:**
```json
{"mode": "on|off|auto"}
```

### POST /api/relays

Керування динамічними реле.

**Тіло:**
```json
{"action": "add|update|delete|toggle|auto", "id": 0, "name": "...", "gpioPin": 14}
```

### POST /api/inputs

Керування входами.

**Тіло:**
```json
{"action": "add|update|delete|resetLatch", "id": 0, "mode": 1}
```

### POST /api/rules

Керування правилами.

**Тіло:**
```json
{"action": "add|update|delete", "id": 0, "targetRelayId": 1}
```

### POST /api/timer

Таймер.

**Тіло:**
```json
{"mode": "countdown|cyclic|stop", "remainingSec": 300}
```

### POST /api/time/sync

Примусова NTP-синхронізація.

### POST /api/calibrate/start

Запустити автокалібрування нагріву.

**Тіло:**
```json
{"durationMin": 30}
```

### POST /api/calibrate/stop

Зупинити калібрування.

### POST /api/voltage/calibrate

Калібрування напруги мультиметром.

**Тіло:**
```json
{"actualVolt": 228.5}
```

### POST /api/outage/refresh

Примусове оновлення графіка відключень.

### POST /api/outage/manual

Ручне встановлення слотів відключень.

### GET /api/export/csv

Експорт історії у CSV.

### GET /api/backup

Завантажити конфігурацію у JSON.

### POST /api/restore

Відновити конфігурацію з JSON.

### POST /api/reboot

Перезавантаження пристрою.

## MQTT Auto-Discovery

Пристрою автоматично публікують конфігурацію Home Assistant:

### Switch (реле)

```json
{
  "name": "Relay 0",
  "unique_id": "smart-socket_relay_0",
  "command_topic": "smart_socket/relay/0/set",
  "state_topic": "smart_socket/relay/0/state",
  "availability_topic": "smart_socket/availability",
  "payload_on": "ON",
  "payload_off": "OFF"
}
```

### Climate (термостат)

```json
{
  "name": "Thermostat",
  "mode_command_topic": "smart_socket/set",
  "temperature_command_topic": "smart_socket/thermostat/set_temp",
  "current_temperature_topic": "smart_socket/temperature",
  "modes": ["off", "heat"],
  "min_temp": 5.0, "max_temp": 35.0, "temp_step": 0.5
}
```

### Sensors

- `temperature` — °C
- `humidity` — %
- `voltage` — V
- `energy` — kWh (total_increasing)
- `input_N` — аналогові входи

### Binary Sensors

- `voltage_alert` — аварія напруги
- `outage_active` — блекаут зараз
- `input_N` — цифрові входи (0/1)

## Команди MQTT

| Топік | Payload | Опис |
|-------|---------|------|
| `prefix/set` | `ON/OFF/AUTO` | Основне реле |
| `prefix/relay/N/set` | `ON/OFF/AUTO/TOGGLE` | Реле #N |
| `prefix/thermostat/set_temp` | `22.5` | Цільова температура |
