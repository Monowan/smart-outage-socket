#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Схематична діаграма SmartSocket: реальні фото в квадратиках.
ESP знизу по центру (реальне фото), компоненти в один ряд зверху.
Без підписів. Короткі лінії від кожного компонента до ESP.
"""
import os
from PIL import Image, ImageDraw

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(BASE, 'docs')
ASSETS = os.path.join(BASE, 'assets', 'modules')
os.makedirs(OUT, exist_ok=True)

W, H = 1800, 800
BG = (245, 247, 250)

# Кольори компонентів
COLORS = [
    (0, 137, 123),    # OLED - teal
    (46, 125, 50),    # LED - green
    (141, 85, 36),    # Кнопка - brown
    (198, 40, 40),    # Реле - red
    (230, 126, 34),   # DHT11 - orange
    (123, 31, 162),   # Розетка - purple
]

# Розмір квадратика для фото
BOX_SIZE = 140
ESP_SIZE = 200


def load_photo(name, max_size):
    """Завантажити фото, обрізати до квадрата max_size×max_size."""
    path = os.path.join(ASSETS, name)
    im = Image.open(path).convert('RGBA')
    w, h = im.size
    min_side = min(w, h)
    left = (w - min_side) // 2
    top = (h - min_side) // 2
    im = im.crop((left, top, left + min_side, top + min_side))
    return im.resize((max_size, max_size), Image.LANCZOS)


def draw_esp(img, d, cx, cy):
    """Реальне фото ESP8266 в квадратику."""
    x0 = cx - ESP_SIZE // 2
    y0 = cy - ESP_SIZE // 2
    # Рамка
    d.rectangle((x0 - 6, y0 - 6, x0 + ESP_SIZE + 6, y0 + ESP_SIZE + 6),
                fill=(255, 255, 255), outline=(20, 92, 150), width=5)
    # Фото
    photo = load_photo('wemos_d1_mini.jpg', ESP_SIZE)
    img.paste(photo, (x0, y0), photo)
    return (cx, y0 - 6)  # Верхня точка для ліній


def draw_component(img, d, cx, cy, photo_name, color):
    """Квадратик з реальним фото компонента."""
    x0, y0 = cx - BOX_SIZE // 2, cy - BOX_SIZE // 2
    d.rectangle((x0 - 4, y0 - 4, x0 + BOX_SIZE + 4, y0 + BOX_SIZE + 4),
                fill=(255, 255, 255), outline=color, width=4)
    photo = load_photo(photo_name, BOX_SIZE)
    img.paste(photo, (x0, y0), photo)
    return (cx, cy + BOX_SIZE // 2 + 4)


def main():
    img = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(img)

    # ESP знизу по центру (реальне фото)
    esp_cx, esp_cy = W // 2, H - 180
    esp_top = draw_esp(img, d, esp_cx, esp_cy)

    # Компоненти в один ряд зверху
    components = [
        ('oled_user.png', COLORS[0]),
        ('red_led.jpg', COLORS[1]),
        ('tactile_button.png', COLORS[2]),
        ('relay_module.jpg', COLORS[3]),
        ('dht11.jpg', COLORS[4]),
        ('socket_user.png', COLORS[5]),
    ]

    n = len(components)
    spacing = W // (n + 1)
    comp_y = 180

    for i, (photo_name, color) in enumerate(components):
        comp_cx = spacing * (i + 1)
        line_start = draw_component(img, d, comp_cx, comp_y, photo_name, color)
        # Коротка лінія до ESP
        d.line((line_start[0], line_start[1], esp_cx, esp_top[1]), fill=color, width=4)
        d.ellipse((comp_cx - 6, line_start[1] - 6, comp_cx + 6, line_start[1] + 6), fill=color)

    img.save(os.path.join(OUT, 'wiring_schematic.png'))
    print('saved wiring_schematic.png', img.size)


if __name__ == '__main__':
    main()
