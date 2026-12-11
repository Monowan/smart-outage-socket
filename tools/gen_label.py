#!/usr/bin/env python3
"""Генерує етикетку на корпус «Розумна розетка» у форматі HTML (друк) і SVG (вектор)."""
import textwrap
import os

OUT_DIR = 'docs'


# ============================================================
# 1. HTML версія — CSS Grid 2x2, автоперенос слів, @media print
# ============================================================
HTML_TEMPLATE = """<!DOCTYPE html>
<html lang="uk">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1.0">
<title>Етикетка корпуса — Розумна розетка</title>
<style>
  @page { size: A4 landscape; margin: 10mm; }
  * { box-sizing: border-box; }
  body {
    font-family: 'DejaVu Sans', 'Liberation Sans', Arial, sans-serif;
    font-size: 10pt;
    line-height: 1.35;
    color: #1a1a1a;
    margin: 0;
    padding: 0;
    background: #fafafa;
  }
  .sheet {
    width: 210mm;
    height: 148mm;
    margin: 0 auto;
    background: white;
    border: 1px solid #ccc;
    box-shadow: 0 2px 8px rgba(0,0,0,0.1);
    padding: 6mm;
    display: grid;
    grid-template-columns: 1fr 1fr;
    grid-template-rows: 1fr 1fr;
    gap: 4mm;
    page-break-inside: avoid;
  }
  .card {
    border: 1.5px solid #444;
    padding: 3mm;
    page-break-inside: avoid;
  }
  .card h2 {
    margin: 0 0 1.5mm 0;
    font-size: 11pt;
    border-bottom: 1px solid #888;
    padding-bottom: 0.5mm;
    color: #2c3e50;
  }
  .card p { margin: 0 0 1mm 0; }
  .card .warn {
    color: #b30000;
    font-weight: bold;
  }
  .card .note {
    color: #555;
    font-size: 8.5pt;
  }
  @media print {
    body { background: white; margin: 0; }
    .sheet { box-shadow: none; border: none; margin: 0; padding: 4mm; }
    .card { border: 1px solid #444; }
  }
</style>
</head>
<body>
<div class="sheet">

  <!-- Картка 1: Проєкт і модель -->
  <div class="card">
    <h2>Проєкт: Розумна розетка</h2>
    <p><strong>Модель:</strong> Smart Socket v1.0 (ESP8266 / Wemos D1 Mini)</p>
    <p><strong>Прошивка:</strong> PlatformIO, середовище d1_mini</p>
    <p><strong>Живлення:</strong> 5 V DC, 1 A (зовнішній блок живлення)</p>
    <p><strong>Вихід реле:</strong> 1 канал, макс. 250 V~, 10 A (реально до 1.2 кВт)</p>
    <p class="note">Виготовлено: 2026-12 | Версія етикетки: 1.1</p>
  </div>

  <!-- Картка 2: Електричні параметри -->
  <div class="card">
    <h2>Електричні параметри</h2>
    <p><strong>Вхід 230 V~:</strong> через гальванічно розлучений трансформатор 230→9 V 1 VA або модуль ZMPT101B</p>
    <p><strong>Запобіжник F1:</strong> 10 A, ставиться рядно з фазою перед реле</p>
    <p><strong>Моніторинг напруги:</strong> АЦП A0 через дільник R1=180 kΩ, R2=27 kΩ, R3=10 kΩ</p>
    <p><strong>Захист сигналу:</strong> стабілітрон VD1 3.3 V (катод до сигналу), конденсатори C1, C2, C3 = 100 nF</p>
    <p><strong>Датчик клімату:</strong> DHT11 (температура + відносне вологіння)</p>
    <p><strong>Дисплей:</strong> OLED 0.96", I2C, адреса 0x3C, SCL=D1, SDA=D2</p>
    <p class="note">Не відкривати під час роботи з 230 V~!</p>
  </div>

  <!-- Картка 3: Розподіл пінів Wemos D1 Mini -->
  <div class="card">
    <h2>Розподіл пінів</h2>
    <p><strong>D5 (GPIO14):</strong> керування реле (IN, через R6=10 kΩ)</p>
    <p><strong>D6 (GPIO12):</strong> DHT11 DATA (підтяжка R5=4.7 kΩ до 3.3 V)</p>
    <p><strong>D1 (GPIO5):</strong> I2C SCL → OLED</p>
    <p><strong>D2 (GPIO4):</strong> I2C SDA → OLED</p>
    <p><strong>D3 (GPIO0):</strong> тактова кнопка SW1 (конденсатор C3=100 nF на дребезг)</p>
    <p><strong>D4 (GPIO2):</strong> світлодіод LED1 (статус, через R4=330 Ω)</p>
    <p><strong>A0 (ADC0):</strong> моніторинг напруги мережі через дільник</p>
    <p><strong>5V / 3V3 / GND:</strong> живлення від блока живлення та ОЗУ</p>
  </div>

  <!-- Картка 4: Попередження безпеки -->
  <div class="card">
    <h2>⚠ Попередження безпеки</h2>
    <p class="warn">Небезпечна напруга 230 V AC!</p>
    <p>Перед обслуговуванням або відкриттям корпусу відключте пристрій від мережі.</p>
    <p>Максимальна рекомендована потужність навантаження: 1.2 кВт постійного струму.</p>
    <p>Для бойлерів, конвекторів та обігрівачів 2–3.5 кВт використовуйте зовнішній контактор або SSR.</p>
    <p>Не застосовуйте безтрансформаторний дільник 230 V без гальванічної роздільності.</p>
    <p class="note">Виробництво: DIY проєкт «Розумна розетка» | EAN: н/д</p>
  </div>

  <!-- Картка 5: Додаткова інформація (розширена) -->
  <div class="card">
    <h2>Додаткова інформація</h2>
    <p><strong>Збірка:</strong> корпус з двох половин, дрібні шурупи, скоба притиску кабелю</p>
    <p><strong>Ввід кабелю:</strong> отвір з притискною пластиною (кабель 2×0.5 мм²)</p>
    <p><strong>Кількість роз'ємів:</strong> параметрична, за замовчуванням 4 шт.</p>
    <p><strong>OpenSCAD-модель:</strong> kolodka_pj.scad (параметрична)</p>
    <p><strong>Джерело проєкту:</strong> https://github.com/Monowan/table-lens</p>
    <p><strong>Ліцензія:</strong>MIT</p>
    <p class="note">Документація: docs/WIRING.md, docs/SAFETY.md, docs/OUTAGES.md, docs/API.md, docs/TELEGRAM.md</p>
  </div>

</div>
</body>
</html>
"""

html_path = os.path.join(OUT_DIR, 'enclosure_label.html')
with open(html_path, 'w', encoding='utf-8') as f:
    f.write(HTML_TEMPLATE)
print(f'HTML label saved: {html_path} ({len(HTML_TEMPLATE)} bytes)')


# ============================================================
# 2. SVG версія — viewBox="0 0 960 580", картка 430 px, textwrap
# ============================================================
def wrap_line(text: str, width: int = 40) -> list[str]:
    """Розбиває рядок на частини шириною ≤ width символів."""
    parts = textwrap.wrap(text, width=width)
    for p in parts:
        assert len(p) <= width, f'Рядок занадто довгий: "{p}" ({len(p)} > {width})'
    return parts


def svg_text(x: float, y: float, text: str, dy: float = 14, width: int = 40,
             font_size: int = 13, bold: bool = False, fill: str = '#1a1a1a') -> str:
    """Генерує <text> з кількома <tspan> для переносів рядків."""
    lines = wrap_line(text, width=width)
    spans = ''
    yy = y
    for i, ln in enumerate(lines):
        tspan_attrs = f'x="{x}" dy="{dy if i > 0 else 0}" font-size="{font_size}" fill="{fill}"'
        if bold:
            tspan_attrs += ' font-weight="bold"'
        spans += f'<tspan {tspan_attrs}>{ln}</tspan>'
    return f'<text x="{x}" y="{y}" font-family="DejaVu Sans, Arial, sans-serif">{spans}</text>'


def card(x: float, y: float, w: float, h: float, title: str, body_lines: list[tuple[str, bool, str]]) -> str:
    """Одна картка етикетки у SVG."""
    inner = f'''  <rect x="{x}" y="{y}" width="{w}" height="{h}" fill="white" stroke="#444" stroke-width="2" rx="4"/>
  <rect x="{x}" y="{y}" width="{w}" height="30" fill="#2c3e50" rx="4 4 0 0"/>
  <text x="{x + 10}" y="{y + 21}" font-family="DejaVu Sans, Arial, sans-serif" font-size="16" font-weight="bold" fill="white">{title}</text>
'''
    yy = y + 48
    for text, bold, fill in body_lines:
        inner += svg_text(x + 10, yy, text, dy=15, width=38, font_size=12,
                          bold=bold, fill=fill)
        yy += 15 * (len(wrap_line(text, width=38)) or 1) + 4
    return inner


# Розміри: viewBox 960x580, дві колонки × три рядки
CARD_W = 430
CARD_H = 155
GAP = 15
MARGIN = 30

cards = [
    card(MARGIN, MARGIN, CARD_W, CARD_H,
         'Проєкт: Розумна розетка',
         [('Модель: Smart Socket v1.0', True, '#2c3e50'),
          ('Платформа: ESP8266 / Wemos D1 Mini', False, '#1a1a1a'),
          ('Прошивка: PlatformIO, d1_mini', False, '#1a1a1a'),
          ('Живлення: 5 V DC, 1 A', False, '#1a1a1a'),
          ('Виготовлено: 2026-12', False, '#666')]),
    card(MARGIN + CARD_W + GAP, MARGIN, CARD_W, CARD_H,
         'Електричні параметри',
         [('Вхід 230 V~: трансформатор 230→9 V 1 VA або ZMPT101B', False, '#1a1a1a'),
          ('Реле 5 В, 1 канал: макс. 1.2 кВт', False, '#1a1a1a'),
          ('Запобіжник F1: 10 А', False, '#1a1a1a'),
          ('Датчики: DHT11, АЦП A0 (напруга)', False, '#1a1a1a'),
          ('⚠ Не відкривати під час роботи з 230 V~!', True, '#b30000')]),
    card(MARGIN, MARGIN + CARD_H + GAP, CARD_W, CARD_H,
         'Розподіл пінів Wemos D1 Mini',
         [('D5 (GPIO14): реле (IN)', False, '#1a1a1a'),
          ('D6 (GPIO12): DHT11 DATA', False, '#1a1a1a'),
          ('D1 (GPIO5): I2C SCL → OLED', False, '#1a1a1a'),
          ('D2 (GPIO4): I2C SDA → OLED', False, '#1a1a1a'),
          ('D3 (GPIO0): кнопка SW1', False, '#1a1a1a'),
          ('D4 (GPIO2): світлодіод LED1', False, '#1a1a1a'),
          ('A0 (ADC0): моніторинг напруги', False, '#1a1a1a')]),
    card(MARGIN + CARD_W + GAP, MARGIN + CARD_H + GAP, CARD_W, CARD_H,
         '⚠ Попередження безпеки',
         [('Небезпечна напруга 230 V AC!', True, '#b30000'),
          ('Перед обслуговуванням відключте пристрій.', False, '#1a1a1a'),
          ('Макс. потужність: 1.2 кВт.', False, '#1a1a1a'),
          ('Для 2–3.5 кВт: контактор / SSR.', False, '#1a1a1a'),
          ('Без гальванічної роздільності не застосовувати дільник 230 V.', False, '#1a1a1a')]),
    card(MARGIN, MARGIN + 2 * (CARD_H + GAP), CARD_W * 2 + GAP, CARD_H,
         'Додаткова інформація',
         [('Збірка: два половини корпусу, дрібні шурупи, скоба притиску кабелю', False, '#1a1a1a'),
          ('Ввід кабелю: отвір + притискна пластинка (кабель 2×0.5 мм²)', False, '#1a1a1a'),
          ('OpenSCAD-модель: kolodka_pj.scad (параметрична)', False, '#1a1a1a'),
          ('Джерело: github.com/Monowan/table-lens | Ліцензія: MIT', False, '#1a1a1a'),
          ('Документація: docs/WIRING.md, SAFETY.md, OUTAGES.md, API.md, TELEGRAM.md', False, '#1a1a1a')]),
]

svg_content = f'''<?xml version="1.0" encoding="UTF-8"?>
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 960 580" width="960" height="580">
<defs>
  <style>
    text {{ font-family: "DejaVu Sans", "Arial", sans-serif; }}
  </style>
</defs>
{chr(10).join(cards)}
</svg>
'''

svg_path = os.path.join(OUT_DIR, 'ENCLOSURE_LABEL.svg')
with open(svg_path, 'w', encoding='utf-8') as f:
    f.write(svg_content)
print(f'SVG label saved: {svg_path} ({len(svg_content)} bytes)')


# ============================================================
# 3. PNG версія через matplotlib (без обрізок!)
# ============================================================
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
import matplotlib.patches as mpatches

fig, ax = plt.subplots(figsize=(9.6, 5.8), dpi=100)
ax.set_xlim(0, 960)
ax.set_ylim(0, 580)
ax.set_aspect('equal')
ax.axis('off')
ax.invert_yaxis()  # SVG-стиль: y зростає вниз

def mpl_card(x, y, w, h, title, body_lines):
    # Картка тло
    rect = mpatches.FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.02,rounding_size=8",
                                    linewidth=2, edgecolor='#444', facecolor='white')
    ax.add_patch(rect)
    # Заголовок
    head = mpatches.FancyBboxPatch((x, y), w, 30, boxstyle="round,pad=0.02,rounding_size=8",
                                    linewidth=0, edgecolor='none', facecolor='#2c3e50')
    ax.add_patch(head)
    ax.text(x + 10, y + 21, title, fontsize=16, fontweight='bold', color='white',
            va='center', family='DejaVu Sans')
    # Тіло
    yy = y + 48
    for text, bold, fill in body_lines:
        for ln in wrap_line(text, width=38):
            ax.text(x + 10, yy, ln, fontsize=12, fontweight='bold' if bold else 'normal',
                    color=fill, family='DejaVu Sans', va='top')
            yy += 15
        yy += 4

mpl_card(MARGIN, MARGIN, CARD_W, CARD_H,
         'Проєкт: Розумна розетка',
         [('Модель: Smart Socket v1.0', True, '#2c3e50'),
          ('Платформа: ESP8266 / Wemos D1 Mini', False, '#1a1a1a'),
          ('Прошивка: PlatformIO, d1_mini', False, '#1a1a1a'),
          ('Живлення: 5 V DC, 1 A', False, '#1a1a1a'),
          ('Виготовлено: 2026-12', False, '#666')])
mpl_card(MARGIN + CARD_W + GAP, MARGIN, CARD_W, CARD_H,
         'Електричні параметри',
         [('Вхід 230 V~: трансформатор 230→9 V 1 VA або ZMPT101B', False, '#1a1a1a'),
          ('Реле 5 В, 1 канал: макс. 1.2 кВт', False, '#1a1a1a'),
          ('Запобіжник F1: 10 А', False, '#1a1a1a'),
          ('Датчики: DHT11, АЦП A0 (напруга)', False, '#1a1a1a'),
          ('⚠ Не відкривати під час роботи з 230 V~!', True, '#b30000')])
mpl_card(MARGIN, MARGIN + CARD_H + GAP, CARD_W, CARD_H,
         'Розподіл пінів Wemos D1 Mini',
         [('D5 (GPIO14): керування реле (IN)', False, '#1a1a1a'),
          ('D6 (GPIO12): DHT11 DATA', False, '#1a1a1a'),
          ('D1 (GPIO5): I2C SCL → OLED', False, '#1a1a1a'),
          ('D2 (GPIO4): I2C SDA → OLED', False, '#1a1a1a'),
          ('D3 (GPIO0): кнопка SW1', False, '#1a1a1a'),
          ('D4 (GPIO2): світлодіод LED1', False, '#1a1a1a'),
          ('A0 (ADC0): моніторинг напруги', False, '#1a1a1a')])
mpl_card(MARGIN + CARD_W + GAP, MARGIN + CARD_H + GAP, CARD_W, CARD_H,
         '⚠ Попередження безпеки',
         [('Небезпечна напруга 230 V AC!', True, '#b30000'),
          ('Перед обслуговуванням відключте пристрій.', False, '#1a1a1a'),
          ('Макс. потужність навантаження: 1.2 кВт.', False, '#1a1a1a'),
          ('Для 2–3.5 кВт використовуйте контактор / SSR.', False, '#1a1a1a'),
          ('Без гальванічної роздільності не застосовувати дільник 230 V.', False, '#1a1a1a')])

png_path = os.path.join(OUT_DIR, 'ENCLOSURE_LABEL.png')
plt.tight_layout(pad=0.5)
plt.savefig(png_path, dpi=150, bbox_inches='tight', facecolor='white')
plt.close(fig)
print(f'PNG label saved: {png_path}')
print('All label files generated successfully.')