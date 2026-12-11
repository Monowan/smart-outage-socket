# Як зробити внесок у Smart Outage Socket

## Форк і клонування

1. Форкніть репозиторій на GitHub
2. Клонуйте ваш форк:
   ```bash
   git clone https://github.com/<your-username>/smart-outage-socket.git
   cd smart-outage-socket
   ```

## Збірка

```bash
# Встановлення залежностей
pip install platformio

# Збірка прошивки
pio run -e d1_mini

# Збірка файлової системи
pio run -e d1_mini -t buildfs
```

## Тестування

```bash
# Нативні тести
pio test -e native

# Перевірка layout
python3 tools/check_layout.py
```

## Рендери Web UI / OLED

```bash
# Web UI скріншоти
python3 tools/render_webui.py

# OLED стани
python3 tools/render_oled_states.py
```

## Pull Request

1. Створіть гілку: `git checkout -b feature/my-feature`
2. Зробіть зміни
3. Прогоніть тести
4. Закоммітьте: `git commit -m "feat: my feature"`
5. Запуште: `git push origin feature/my-feature`
6. Створіть PR на GitHub
