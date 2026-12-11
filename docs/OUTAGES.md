# Моніторинг відключень світла (Outage Monitoring)

Інструкція з налаштування графіків відключень для України.

## Провайдери даних

### 1. Yasno API (рекомендовано)

Офіційний API Yasno (ДТЕК) для отримання графіків відключень.

**Налаштування:**
- Провайдер: `Yasno API`
- Регіон: код області (наприклад, `25` для Києва)
- DSO: код оператора (наприклад, `902`)
- Черга: номер черги (наприклад, `3.1`)

### 2. GitHub outage-data-ua

Відкритий датасет графіків відключень на GitHub.

**Налаштування:**
- Провайдер: `GitHub UA`
- URL: `https://raw.githubusercontent.com/.../outages.json`

### 3. Custom JSON

Власне джерело даних у форматі JSON.

**Формат:**
```json
{
  "today": [0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0],
  "tomorrow": [0,0,0,...]
}
```
- `0` = світло є (PWR_ON)
- `1` = відключення (PWR_OFF)
- `2` = можливе відключення (PWR_POSSIBLE)

## Cloudflare Worker (шаблон)

Проксі для отримання даних без CORS-проблем:

```javascript
export default {
  async fetch(request) {
    const url = new URL(request.url);
    const region = url.searchParams.get('region') || '25';
    const dso = url.searchParams.get('dso') || '902';
    const queue = url.searchParams.get('queue') || '3.1';
    
    const apiUrl = `https://api.yasno.com.ua/api/schedule/region/${region}/dso/${dso}/queue/${queue}`;
    const resp = await fetch(apiUrl);
    const data = await resp.json();
    
    return new Response(JSON.stringify(data), {
      headers: {
        'Content-Type': 'application/json',
        'Access-Control-Allow-Origin': '*'
      }
    });
  }
}
```

## Сценарії компенсації (OutageScenario)

| Сценарій | Опис |
|----------|------|
| `SCENARIO_EARLIER_AND_BOOST` | Раніше увімкнути + перегрів перед відключенням |
| `SCENARIO_BOOST_ONLY` | Лише перегрів (без зміни часу) |
| `SCENARIO_EARLIER_ONLY` | Лише раніше увімкнути |
| `SCENARIO_MANUAL` | Ручне керування |
| `SCENARIO_START_EARLIER` | Почати раніше за розкладом |
| `SCENARIO_OVERHEAT_BOOST` | Перегрів перед відключенням |
| `SCENARIO_SKIP_USELESS` | Пропускати марні включення |
| `SCENARIO_NOTIFY_ONLY` | Лише повідомляти |

## Оптимальний старт (Optimal Start)

Система автоматично розраховує час ввімкнення опалення, щоб до відключення температура досягла цільової:

1. Вимірюється швидкість нагріву (`heatingRateCPerMin`) і охолодження (`coolingRateCPerMin`)
2. Розраховується час досягнення цільової температури
3. Ввімкнення відбувається заздалегідь з урахуванням `safetyMarginPct`
