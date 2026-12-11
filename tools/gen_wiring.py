#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Схема підключення SmartSocket (спрощена, кольорова, реальні фото).

Wemos D1 mini зображено реальним фото в центрі полотна. Навколо — модулі:
OLED SSD1306, DHT11, реле KY-019, розетка, світлодіод, кнопка.
Показано ТІЛЬКИ сигнальні з'єднання (без живлення і землі).

Layout (без перетинів дротів):
  Ліворуч (зверху-вниз):  Кнопка(D3), LED(D4), OLED(D1+D2)
  Праворуч (зверху-вниз): Реле(D5), DHT11(D6), Розетка

Піни беруться з include/ConfigPins.h:
  PIN_RELAY = 14 (D5), PIN_DHT = 12 (D6), PIN_OLED_SDA = 4 (D2),
  PIN_OLED_SCL = 5 (D1), PIN_LED = 2 (D4), PIN_BUTTON = 0 (D3).

Фото: assets/modules/*.jpg, *.png (Wikimedia Commons, Waveshare).
Результат: docs/wiring.png (растр).
"""
import math
import os
from PIL import Image, ImageDraw, ImageFont

BASE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(BASE, 'docs')
ASSETS = os.path.join(BASE, 'assets', 'modules')
os.makedirs(OUT, exist_ok=True)

# ---------------------------------------------------------------- шрифти
F_REG = '/System/Library/Fonts/Supplemental/Arial.ttf'
F_BOLD = '/System/Library/Fonts/Supplemental/Arial Bold.ttf'


def font(size, bold=False):
    return ImageFont.truetype(F_BOLD if bold else F_REG, size)


# ---------------------------------------------------------------- палітра
BG = (245, 247, 250)
INK = (33, 37, 41)
MUTED = (108, 117, 125)
WHITE = (255, 255, 255)
RED = (198, 40, 40)
GREEN = (46, 125, 50)
ORANGE = (230, 126, 34)
PURPLE = (123, 31, 162)
TEAL = (0, 137, 123)
BROWN = (141, 85, 36)

W, H = 1800, 1200


def rr(d, box, r, fill, outline=None, width=1):
    d.rounded_rectangle(box, radius=r, fill=fill, outline=outline, width=width)


def text_c(d, xy, s, f, fill=INK, anchor='mm'):
    d.text(xy, s, font=f, fill=fill, anchor=anchor)


def text_size(d, s, f):
    box = d.textbbox((0, 0), s, font=f)
    return box[2] - box[0], box[3] - box[1]


def load_photo(name, max_w, max_h):
    """Завантажити фото, обрізати до max_w×max_h зі збереженням пропорцій."""
    path = os.path.join(ASSETS, name)
    if not os.path.exists(path):
        raise FileNotFoundError(f'Фото не знайдено: {path}')
    im = Image.open(path).convert('RGBA')
    # Масштабування до вписування
    ratio = min(max_w / im.width, max_h / im.height)
    new_w = int(im.width * ratio)
    new_h = int(im.height * ratio)
    return im.resize((new_w, new_h), Image.LANCZOS)


# ============================================================ WEMOS D1 MINI
def draw_wemos(img, d, cx, cy):
    """Реальне фото Wemos D1 mini + піни. Повертає dict координат пінів."""
    # Фото плати
    bw, bh = 300, 460
    photo = load_photo('wemos_d1_mini.jpg', bw, bh)
    x0 = cx - photo.width // 2
    y0 = cy - photo.height // 2
    img.paste(photo, (x0, y0), photo)

    # Підпис плати
    text_c(d, (cx, y0 + photo.height + 20), 'Wemos D1 mini (ESP8266)', font(24, True), INK)

    # Координати пінів (прив'язка до фото)
    # Ліві піни (від верху до низу): D3, D4, A0, 3V3, GND, D0, D2, D1
    # Праві піни (від верху до низу): D5, D6, D7, D8, RX, TX, 5V, GND
    pins = {}
    left_names = ['D3', 'D4', 'A0', '3V3', 'GND', 'D0', 'D2', 'D1']
    right_names = ['D5', 'D6', 'D7', 'D8', 'RX', 'TX', '5V', 'GND']
    n = 8
    top = y0 + 60
    bot = y0 + photo.height - 30
    step = (bot - top) / (n - 1)

    for i, name in enumerate(left_names):
        py = int(top + i * step)
        px = x0 + 8
        # Малюємо маркер піна поверх фото
        d.ellipse((px - 10, py - 10, px + 10, py + 10), fill=TEAL, outline=WHITE, width=3)
        text_c(d, (px - 14, py), name, font(14, True), INK, anchor='rm')
        pins[name] = (px - 6, py)

    for i, name in enumerate(right_names):
        py = int(top + i * step)
        px = x0 + photo.width - 8
        d.ellipse((px - 10, py - 10, px + 10, py + 10), fill=RED, outline=WHITE, width=3)
        text_c(d, (px + 14, py), name, font(14, True), INK, anchor='lm')
        pins[name] = (px + 6, py)

    return pins


# ============================================================ МОДУЛІ
def card(d, box, title, subtitle, color):
    """Картка модуля з кольоровою смугою."""
    x0, y0, x1, y1 = box
    rr(d, (x0 + 4, y0 + 5, x1 + 4, y1 + 5), 16, (0, 0, 0, 22))
    rr(d, box, 16, WHITE, (222, 226, 230), 2)
    rr(d, (x0, y0, x1, y0 + 46), 16, color)
    d.rectangle((x0, y0 + 24, x1, y0 + 46), fill=color)
    text_c(d, ((x0 + x1) // 2, y0 + 23), title, font(21, True), WHITE)
    if subtitle:
        text_c(d, ((x0 + x1) // 2, y0 + 62), subtitle, font(15), MUTED)


def draw_oled(img, d, box):
    """OLED SSD1306 — реальне фото."""
    card(d, box, 'OLED 0.96"', 'I2C · SSD1306', TEAL)
    x0, y0, x1, y1 = box
    cx = (x0 + x1) // 2
    photo = load_photo('oled_ssd1306.jpg', 160, 120)
    px = cx - photo.width // 2
    py = y0 + 84
    img.paste(photo, (px, py), photo)
    return {'SCL': (x1, y0 + 100), 'SDA': (x1, y0 + 140)}


def draw_dht(img, d, box):
    """DHT11 — реальне фото."""
    card(d, box, 'DHT11', 'Температура / вологість', ORANGE)
    x0, y0, x1, y1 = box
    cx = (x0 + x1) // 2
    photo = load_photo('dht11.jpg', 120, 120)
    px = cx - photo.width // 2
    py = y0 + 84
    img.paste(photo, (px, py), photo)
    return {'DATA': (x0, y0 + 130)}


def draw_relay(img, d, box):
    """Реле KY-019 — реальне фото."""
    card(d, box, 'Реле KY-019', '1 канал · 10A / 250V', RED)
    x0, y0, x1, y1 = box
    cx = (x0 + x1) // 2
    photo = load_photo('relay_module.jpg', 180, 120)
    px = cx - photo.width // 2
    py = y0 + 84
    img.paste(photo, (px, py), photo)
    return {'IN': (x0, y0 + 130)}


def draw_outlet(img, d, box):
    """Розетка Schuko — реальне фото."""
    card(d, box, 'Розетка', 'Комутована ~230V', PURPLE)
    x0, y0, x1, y1 = box
    cx, cy = (x0 + x1) // 2, y0 + 130
    photo = load_photo('schuko_socket.jpg', 140, 110)
    px = cx - photo.width // 2
    py = cy - photo.height // 2
    img.paste(photo, (px, py), photo)
    return {'NO': (x0, cy)}


def draw_led(img, d, box):
    """Світлодіод — реальне фото."""
    card(d, box, 'Світлодіод', 'Статус · через R 330Ω', GREEN)
    x0, y0, x1, y1 = box
    cx, cy = (x0 + x1) // 2, y0 + 120
    photo = load_photo('red_led.jpg', 100, 100)
    px = cx - photo.width // 2
    py = cy - photo.height // 2
    img.paste(photo, (px, py), photo)
    return {'A': (x1, cy)}


def draw_button(img, d, box):
    """Кнопка тактова — реальне фото."""
    card(d, box, 'Кнопка', 'Ручне керування', BROWN)
    x0, y0, x1, y1 = box
    cx, cy = (x0 + x1) // 2, y0 + 124
    photo = load_photo('tactile_button.png', 100, 100)
    px = cx - photo.width // 2
    py = cy - photo.height // 2
    img.paste(photo, (px, py), photo)
    return {'SW': (x1, cy)}


# ============================================================ ДРОТИ
def signal_wire(d, p_from, p_to, color, label, side, bend):
    """Ортогональний дріт із заокругленням і підписом піна."""
    x0, y0 = p_from
    x1, y1 = p_to
    pts = [(x0, y0), (bend, y0), (bend, y1), (x1, y1)]
    d.line(pts, fill=color, width=5, joint='curve')
    for px, py in (p_from, p_to):
        d.ellipse((px - 7, py - 7, px + 7, py + 7), fill=color)
        d.ellipse((px - 3, py - 3, px + 3, py + 3), fill=WHITE)
    if side == 'left':
        lx, anch = x0 - 16, 'rs'
    else:
        lx, anch = x0 + 16, 'ls'
    d.text((lx, y0 - 18), label, font=font(18, True), fill=color, anchor=anch)


# ============================================================ MAIN
def main():
    img = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(img, 'RGBA')

    text_c(d, (W // 2, 46), 'SmartSocket — схема підключення', font(40, True), INK)
    text_c(d, (W // 2, 88), 'Показано лише сигнальні з’єднання (живлення і GND опущено)',
           font(20), MUTED)

    cx, cy = W // 2, 620
    pins = draw_wemos(img, d, cx, cy)
    print('PINS:', {k: v for k, v in pins.items()})

    # ---- Layout: без перетинів дротів ----
    # Ліворуч (зверху-вниз за пінами): D3(450)→Кнопка, D4(502)→LED, D2+D1(767+820)→OLED
    BTN_BOX = (80, 170, 460, 370)      # D3 — найвищий лівий пін
    LED_BOX = (80, 470, 460, 660)      # D4 — другий лівий пін
    OLED_BOX = (80, 770, 460, 970)     # D2+D1 — нижчі ліві піни

    # Праворуч (зверху-вниз): D5(450)→Реле, D6(502)→DHT11, Розетка
    RELAY_BOX = (1340, 170, 1720, 370)
    DHT_BOX = (1340, 470, 1720, 660)
    OUTLET_BOX = (1340, 770, 1720, 970)

    btn = draw_button(img, d, BTN_BOX)
    led = draw_led(img, d, LED_BOX)
    oled = draw_oled(img, d, OLED_BOX)
    relay = draw_relay(img, d, RELAY_BOX)
    dht = draw_dht(img, d, DHT_BOX)
    outlet = draw_outlet(img, d, OUTLET_BOX)
    print('BTN:', btn, 'LED:', led, 'OLED:', oled)
    print('RELAY:', relay, 'DHT:', dht, 'OUTLET:', outlet)

    # ---- Сигнальні дроти (тільки сигнал) ----
    # Лівий бік: D3(450)→Кнопка(зверху), D4(502)→LED(посередині), D2(767)+D1(820)→OLED(знизу)
    signal_wire(d, pins['D3'], btn['SW'], BROWN, 'D3 (GPIO0) · Кнопка', 'left', cx - 420)
    signal_wire(d, pins['D4'], led['A'], GREEN, 'D4 (GPIO2) · LED', 'left', cx - 380)
    signal_wire(d, pins['D2'], oled['SDA'], TEAL, 'D2 (GPIO4) · SDA', 'left', cx - 340)
    signal_wire(d, pins['D1'], oled['SCL'], TEAL, 'D1 (GPIO5) · SCL', 'left', cx - 300)

    # Правий бік: D5(450)→Реле, D6(502)→DHT11
    signal_wire(d, pins['D5'], relay['IN'], RED, 'D5 (GPIO14) · IN', 'right', cx + 300)
    signal_wire(d, pins['D6'], dht['DATA'], ORANGE, 'D6 (GPIO12) · DATA', 'right', cx + 340)

    # Розетка: механічний зв'язок з реле (штрихова лінія)
    rx = (RELAY_BOX[0] + RELAY_BOX[2]) // 2
    ry = RELAY_BOX[3]
    oy = OUTLET_BOX[1]
    d.line((rx, ry + 6, rx, oy - 6), fill=MUTED, width=3)
    for yy in range(ry + 6, oy - 6, 18):
        d.line((rx, yy, rx, min(yy + 9, oy - 6)), fill=PURPLE, width=4)
    text_c(d, (rx + 16, (ry + oy) // 2), 'COM / NO · ~230V', font(16), MUTED, anchor='lm')

    # Легенда кольорів
    ly = H - 60
    items = [(TEAL, 'I2C (OLED)'), (GREEN, 'LED'), (BROWN, 'Кнопка'),
             (RED, 'Реле'), (ORANGE, 'DHT11'), (PURPLE, 'Силовий контакт')]
    total = sum(text_size(d, t, font(18))[0] + 56 for _, t in items)
    lx = (W - total) // 2
    for color, t in items:
        d.line((lx, ly, lx + 30, ly), fill=color, width=6)
        d.text((lx + 40, ly), t, font=font(18), fill=INK, anchor='lm')
        lx += text_size(d, t, font(18))[0] + 56

    img.save(os.path.join(OUT, 'wiring.png'))
    print('saved wiring.png', img.size)


if __name__ == '__main__':
    main()
