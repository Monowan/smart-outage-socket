#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Рендери 6 станів OLED SSD1306 128×64 для SmartSocket.
Точний екран: верхні 16px жовті, нижні 48px блакитні на чорному.
"""
import os
from PIL import Image, ImageDraw, ImageFont

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(BASE, 'docs', 'assets')
os.makedirs(OUT, exist_ok=True)

# Кольори OLED
YELLOW = (255, 213, 79)   # #FFD54F — верхні 16px
BLUE = (41, 182, 246)     # #29B6F6 — нижні 48px
BLACK = (5, 7, 10)        # #05070A — фон
PCB_BLUE = (20, 40, 80)   # рамка PCB

SCALE = 4  # 4x nearest-neighbor

W, H = 128, 64

# Шрифти (моноширинні для OLED)
try:
    FONT_SMALL = ImageFont.truetype('/System/Library/Fonts/Menlo.ttc', 8)
    FONT_BIG = ImageFont.truetype('/System/Library/Fonts/Menlo.ttc', 16)
except:
    FONT_SMALL = ImageFont.load_default()
    FONT_BIG = ImageFont.load_default()


def create_oled_frame():
    """Створити рамку OLED 0.96" з контактами."""
    frame_w, frame_h = W * SCALE + 40, H * SCALE + 60
    img = Image.new('RGB', (frame_w, frame_h), PCB_BLUE)
    d = ImageDraw.Draw(img)

    # PCB рамка
    d.rectangle([0, 0, frame_w - 1, frame_h - 1], outline=(40, 60, 100), width=2)

    # Контакти зверху
    labels = ['GND', 'VCC', 'SCL', 'SDA']
    for i, label in enumerate(labels):
        x = 20 + i * 30
        d.rectangle([x, 4, x + 16, 12], fill=(200, 180, 50))
        d.text((x + 2, 14), label, fill=(200, 200, 200), font=FONT_SMALL)

    # Екран область
    sx, sy = 20, 30
    d.rectangle([sx - 2, sy - 2, sx + W * SCALE + 1, sy + H * SCALE + 1],
                fill=(0, 0, 0), outline=(60, 60, 60), width=1)

    return img, sx, sy


def draw_oled_screen(draw_func):
    """Створити OLED екран 128×64 і масштабувати."""
    img = Image.new('RGB', (W, H), BLACK)
    d = ImageDraw.Draw(img)

    # Верхні 16px — жовта зона
    d.rectangle([0, 0, W - 1, 15], fill=(20, 20, 10))
    # Нижні 48px — блакитна зона
    d.rectangle([0, 16, W - 1, H - 1], fill=(5, 10, 20))

    draw_func(d)

    # Масштабування nearest-neighbor
    scaled = img.resize((W * SCALE, H * SCALE), Image.NEAREST)

    # Вставляємо в рамку
    frame, sx, sy = create_oled_frame()
    frame.paste(scaled, (sx, sy))

    return frame


def screen_01_normal_heat(d):
    """Штатний обігрів."""
    # Верх: час, WiFi, напруга, реле
    d.text((2, 2), '14:35', fill=YELLOW, font=FONT_SMALL)
    d.text((50, 2), 'WiFi', fill=YELLOW, font=FONT_SMALL)
    d.text((90, 2), '229V', fill=YELLOW, font=FONT_SMALL)
    d.text((110, 2), '[ON]', fill=YELLOW, font=FONT_SMALL)

    # Центр: крупно температура
    d.text((20, 20), '21.4C 48%', fill=BLUE, font=FONT_BIG)

    # Низ: set temp + режим
    d.text((2, 50), 'Set:22.0C THM_HEAT', fill=BLUE, font=FONT_SMALL)
    d.text((2, 58), 'R:[0+ 1- 2+]', fill=BLUE, font=FONT_SMALL)


def screen_02_outage_boost(d):
    """Підготовка до відключення."""
    # Смужка 48 блоків
    for i in range(48):
        x = 2 + i * 2
        if i < 20 or i > 30:
            d.rectangle([x, 4, x + 1, 12], fill=YELLOW)  # світло
        else:
            d.rectangle([x, 4, x + 1, 12], outline=YELLOW)  # відключення

    # Маркер поточного часу
    d.polygon([(20, 14), (18, 18), (22, 18)], fill=YELLOW)

    d.text((2, 24), 'Next OFF 15:00', fill=BLUE, font=FONT_SMALL)
    d.text((2, 36), 'BOOST +2.0C -> 24.0C', fill=BLUE, font=FONT_SMALL)
    d.text((2, 50), 'TMR 42m', fill=BLUE, font=FONT_SMALL)


def screen_03_sparkline(d):
    """Міні-графік температури."""
    # Піксельний sparkline
    points = [20, 22, 21, 23, 25, 24, 26, 28, 27, 29, 31, 30, 32, 31, 33, 35]
    for i in range(len(points) - 1):
        x0 = 4 + i * 6
        y0 = 50 - points[i]
        x1 = 4 + (i + 1) * 6
        y1 = 50 - points[i + 1]
        d.line([(x0, y0), (x1, y1)], fill=BLUE, width=1)

    # Мін/макс
    d.text((100, 10), '23.6', fill=BLUE, font=FONT_SMALL)
    d.text((100, 50), '19.2', fill=BLUE, font=FONT_SMALL)
    d.text((2, 2), 'Temp Sparkline', fill=YELLOW, font=FONT_SMALL)


def screen_04_ap_mode(d):
    """Режим AP."""
    d.text((20, 4), 'AP MODE ACTIVE', fill=YELLOW, font=FONT_SMALL)
    d.text((2, 20), 'SSID: smart-socket-Setup', fill=BLUE, font=FONT_SMALL)
    d.text((2, 32), 'Pass: 12345678', fill=BLUE, font=FONT_SMALL)
    d.text((2, 48), 'http://192.168.4.1', fill=BLUE, font=FONT_SMALL)


def screen_05_alert(d):
    """Аварія."""
    # Миготлива рамка
    d.rectangle([0, 0, W - 1, H - 1], outline=YELLOW, width=2)
    d.rectangle([2, 2, W - 3, H - 3], outline=YELLOW, width=1)

    d.text((10, 10), '! ALERT: VOLT 258V !', fill=YELLOW, font=FONT_SMALL)
    d.text((20, 30), '[FORCE OFF]', fill=BLUE, font=FONT_BIG)
    d.text((30, 52), 'Relay locked', fill=BLUE, font=FONT_SMALL)


def screen_06_system_multi(d):
    """Система і входи."""
    d.text((2, 2), '192.168.1.45 -58dBm', fill=YELLOW, font=FONT_SMALL)
    d.text((2, 14), 'kWh: 2.84', fill=BLUE, font=FONT_SMALL)
    d.text((2, 26), 'MQTT:OK TG:OK', fill=BLUE, font=FONT_SMALL)
    d.text((2, 38), 'Heap: 29KB', fill=BLUE, font=FONT_SMALL)
    d.text((2, 52), 'IN0:1 IN1:412', fill=BLUE, font=FONT_SMALL)


def main():
    screens = [
        ('oled_01_normal_heat.png', screen_01_normal_heat, 'Штатний обігрів'),
        ('oled_02_outage_boost.png', screen_02_outage_boost, 'Підготовка до відключення'),
        ('oled_03_sparkline.png', screen_03_sparkline, 'Міні-графік температури'),
        ('oled_04_ap_mode.png', screen_04_ap_mode, 'Режим AP'),
        ('oled_05_alert.png', screen_05_alert, 'Аварія (Захист)'),
        ('oled_06_system_multi.png', screen_06_system_multi, 'Система і Входи'),
    ]

    images = []
    for filename, draw_func, title in screens:
        img = draw_oled_screen(draw_func)
        path = os.path.join(OUT, filename)
        img.save(path)
        print(f'Saved {filename}: {img.size}')
        images.append((img, title))

    # Колаж 2×3
    cell_w, cell_h = images[0][0].size
    cols, rows = 2, 3
    padding = 20
    label_h = 30
    collage_w = cols * (cell_w + padding) + padding
    collage_h = rows * (cell_h + label_h + padding) + padding

    collage = Image.new('RGB', (collage_w, collage_h), (30, 30, 40))
    d = ImageDraw.Draw(collage)

    for idx, (img, title) in enumerate(images):
        col = idx % cols
        row = idx // cols
        x = padding + col * (cell_w + padding)
        y = padding + row * (cell_h + label_h + padding)
        collage.paste(img, (x, y))
        d.text((x + 10, y + cell_h + 5), title, fill=(220, 220, 220), font=FONT_SMALL)

    collage_path = os.path.join(OUT, 'oled_states_showcase.png')
    collage.save(collage_path)
    print(f'Saved oled_states_showcase.png: {collage.size}')


if __name__ == '__main__':
    main()
