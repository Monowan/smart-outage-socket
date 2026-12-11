#!/usr/bin/env python3
"""Генерує принципову електронну схему «Розумна розетка» через Schemdraw (IEC стиль).

Ключові правила геометрії:
  * будь-який елемент, поставлений через .at(), повинен мати .theta(0) — інакше
    Schemdraw успадковує кут попереднього елемента (різний поворот пінів/блоків);
  * двотермінальні елементи (резистори, світлодіоди, кнопки, запобіжники,
    транзистори, діоди) будуються через .at(start).to(end) — тоді обидва кінці
    гарантовано збігаються із заданими точками, а елемент орієнтується правильно;
  * IcPin з name='...' та pin=None — щоб у корпусі не дублювався текст підпису;
  * рамка (elm.Rect) будується після d.get_bbox() і охоплює всю схему.
"""
import os
import sys

import schemdraw
from schemdraw import elements as elm
from schemdraw.elements import IcPin

elm.style(elm.STYLE_IEC)

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(PROJECT_DIR, 'docs')

RED = '#C62828'
BLUE = '#1565C0'


def wire(d, start, end, color='black'):
    """Прямий провід між двома точками (без діагоналей)."""
    x1, y1 = start
    x2, y2 = end
    if abs(x2 - x1) > 0.01 and abs(y2 - y1) > 0.01:
        raise ValueError(f'Діагональний провід заборонено: {start} -> {end}')
    if abs(x2 - x1) > 0.01:
        d.add(elm.Line().at((x1, y1)).to((x2, y1)).color(color))
    elif abs(y2 - y1) > 0.01:
        d.add(elm.Line().at((x1, y1)).to((x1, y2)).color(color))


def orth(d, start, end, color='black'):
    """Ортогональна ломана: горизонталь від start, потім вертикаль до end."""
    x1, y1 = start
    x2, y2 = end
    if abs(x2 - x1) > 0.01:
        wire(d, (x1, y1), (x2, y1), color)
    if abs(y2 - y1) > 0.01:
        wire(d, (x2, y1), (x2, y2), color)


def to_gnd(d, point, length=1.4, color='black'):
    """Відвід точки вниз на землю."""
    d.add(elm.Line().at(point).to((point[0], point[1] - length)).color(color))
    d.add(elm.Ground().at((point[0], point[1] - length)).theta(0))


def to_vdd(d, point, length=1.2, color='black'):
    """Відвід точки вгору на шину живлення."""
    d.add(elm.Line().at(point).to((point[0], point[1] + length)).color(color))
    d.add(elm.Vdd().at((point[0], point[1] + length)).theta(0))


def vdd_label(d, point, text, color='black'):
    d.add(elm.Label(text).at((point[0], point[1] + 1.9)).theta(0).color(color))


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    with schemdraw.Drawing(show=False) as d:
        d.config(unit=3.0, fontsize=10, lw=1.6, bgcolor='white')

        # ======================================================
        # Центральний MCU: Wemos D1 Mini (ESP8266)
        # ======================================================
        # IcPin.name малюється ВСЕРЕДИНІ корпусу, IcPin.pin — ЗОВНІ.
        # Щоб підписи пінів не накладалися на назву модуля, зовнішні підписи
        # задаємо через pin=, а внутрішні (name=) залишаємо порожніми.
        mcu_pins = [
            IcPin(name='', pin='D4 (GPIO2)', side='left', anchorname='D4', slot='1/3'),
            IcPin(name='', pin='D3 (GPIO0)', side='left', anchorname='D3', slot='2/3'),
            IcPin(name='', pin='A0 (ADC)', side='left', anchorname='A0', slot='3/3'),
            IcPin(name='', pin='5V', side='top', anchorname='P5V', slot='1/2'),
            IcPin(name='', pin='3V3', side='top', anchorname='P3V3', slot='2/2'),
            IcPin(name='', pin='GND', side='bottom', anchorname='GND', slot='1/1'),
            IcPin(name='', pin='D5 (GPIO14)', side='right', anchorname='D5', slot='1/4'),
            IcPin(name='', pin='D6 (GPIO12)', side='right', anchorname='D6', slot='2/4'),
            IcPin(name='', pin='D2 (GPIO4)', side='right', anchorname='D2', slot='3/4'),
            IcPin(name='', pin='D1 (GPIO5)', side='right', anchorname='D1', slot='4/4'),
        ]
        MCU = d.add(elm.Ic(
            pins=mcu_pins,
            pinspacing=4.2, edgepadH=1.5, edgepadW=3.4, leadlen=1.0,
            label='Wemos D1 Mini\n(ESP8266)', lblloc='center',
            size=(5, 6)
        ).at((0, 0)).theta(0))

        assert MCU.A0.y > MCU.D3.y > MCU.D4.y, \
            f'A0={MCU.A0.y:.2f} D3={MCU.D3.y:.2f} D4={MCU.D4.y:.2f}'
        assert MCU.D1.y > MCU.D2.y > MCU.D6.y > MCU.D5.y, \
            f'D1={MCU.D1.y:.2f} D2={MCU.D2.y:.2f} D6={MCU.D6.y:.2f} D5={MCU.D5.y:.2f}'
        print('MCU anchors:', {k: tuple(round(v, 2) for v in MCU.absanchors[k])
                               for k in ['A0', 'D3', 'D4', 'D1', 'D2', 'D6', 'D5',
                                         'P5V', 'P3V3', 'GND']})

        # ======================================================
        # Живлення MCU (верх/низ)
        # ======================================================
        to_vdd(d, MCU.P5V, 1.2)
        vdd_label(d, MCU.P5V, '+5V (PSU)')
        to_vdd(d, MCU.P3V3, 1.2)
        vdd_label(d, MCU.P3V3, '+3.3V')
        to_gnd(d, MCU.GND, 1.2)

        # ======================================================
        # Ланцюг 1: моніторинг напруги 230 V -> A0 (ліворуч)
        # BR1(+) -> C2 10uF (шунт) -> R1 180k -> вузол A0 {R2 27k, VD1 3.3V, C1 100nF} -> A0
        #
        # Компоновка: вузли на шині A0 розведені з кроком 4.5, шунти
        # (C1, VD1, R2) опускаються ВНИЗ на 3.0, а їхні землі — ще нижче.
        # Трансформатор і міст винесені ліворуч із запасом.
        # ======================================================
        A0_Y = MCU.A0[1]
        SHUNT = 3.0          # вертикальний відвід шунтів униз

        # Вузол A0 (з'єднання A0, C1, VD1, R2, R1)
        NODE_A0 = (MCU.A0[0] - 2.5, A0_Y)          # x = -3.5
        wire(d, MCU.A0, NODE_A0)
        d.add(elm.Dot().at(NODE_A0).theta(0))

        # C1 100nF -> GND (униз на SHUNT)
        C1_TOP = (NODE_A0[0], NODE_A0[1] - SHUNT)
        d.add(elm.Line().at(NODE_A0).to(C1_TOP))
        C1 = d.add(elm.Capacitor().at(C1_TOP).theta(0).down().label('C1\n100nF', loc='bottom'))
        to_gnd(d, C1.end, 0.6)

        # VD1 3.3V (стабілітрон, катод до вузла) -> GND
        NODE_VD = (NODE_A0[0] - 4.5, A0_Y)         # x = -8.0
        wire(d, NODE_A0, NODE_VD)
        d.add(elm.Dot().at(NODE_VD).theta(0))
        VD1_TOP = (NODE_VD[0], NODE_VD[1] - SHUNT)
        d.add(elm.Line().at(NODE_VD).to(VD1_TOP))
        VD1 = d.add(elm.Zener().reverse().at(VD1_TOP).theta(0).down().label('VD1\n3.3V', loc='bottom'))
        to_gnd(d, VD1.end, 0.6)

        # R2 27k -> GND
        NODE_R2 = (NODE_VD[0] - 4.5, A0_Y)         # x = -12.5
        wire(d, NODE_VD, NODE_R2)
        d.add(elm.Dot().at(NODE_R2).theta(0))
        R2_TOP = (NODE_R2[0], NODE_R2[1] - SHUNT)
        d.add(elm.Line().at(NODE_R2).to(R2_TOP))
        R2 = d.add(elm.Resistor().at(R2_TOP).theta(0).down().label('R2\n27k\u03a9', loc='bottom'))
        to_gnd(d, R2.end, 0.6)

        # R1 180k (послідовно, горизонтально) від вузла C2 (ліворуч) до NODE_R2 (праворуч)
        NODE_C2 = (NODE_R2[0] - 4.5, A0_Y)         # x = -17.0
        R1 = d.add(elm.Resistor().at(NODE_C2).to(NODE_R2).label('R1\n180k\u03a9', loc='top'))
        assert abs(R1.start[0] - NODE_C2[0]) < 1e-6 and abs(R1.end[0] - NODE_R2[0]) < 1e-6

        # C2 10uF (шунт на GND) у вузлі після R1
        d.add(elm.Dot().at(NODE_C2).theta(0))
        C2_TOP = (NODE_C2[0], NODE_C2[1] - SHUNT)
        d.add(elm.Line().at(NODE_C2).to(C2_TOP))
        C2 = d.add(elm.Capacitor(polar=True).reverse().at(C2_TOP).theta(0).down()
                   .label('C2\n10\u00b5F 35V', loc='bottom'))
        to_gnd(d, C2.end, 0.6)

        # BR1 діодний міст: E-anchor = DC+ (корпус ~4.24 в ширину вліво від E),
        # тому E стоїть ліворуч від вузла C2, а DC+ йде ВПРАВО.
        BR1 = d.add(elm.Rectifier().at((NODE_C2[0] - 3.0, A0_Y)).theta(0).anchor('E')
                    .label('BR1', loc='top'))
        print('BR1 anchors:', {k: tuple(round(v, 2) for v in BR1.absanchors[k])
                               for k in ['N', 'S', 'E', 'W'] if k in BR1.absanchors})
        # DC+ (E) -> вузол C2 (праворуч від мосту)
        wire(d, BR1.E, NODE_C2, color=RED)

        # BR1.W (DC-) -> GND: дріт униз ліворуч від мосту
        to_gnd(d, BR1.W, 1.2, color=RED)

        # XF1 трансформатор 230V->9V ліворуч від BR1.
        # Вторинка обвивається навколо корпусу мосту: s1 -> зверху -> N, s2 -> знизу -> S
        XF1 = d.add(elm.Transformer(t1=6, t2=3).at((BR1.W[0] - 4.5, A0_Y)).theta(0)
                    .label('XF1\n230/9V', loc='top'))
        print('XF1 anchors:', {k: tuple(round(v, 2) for v in XF1.absanchors[k])
                               for k in ['p1', 'p2', 's1', 's2'] if k in XF1.absanchors})
        orth(d, XF1.s1, (XF1.s1[0], BR1.N[1] + 0.9), color=RED)
        orth(d, (XF1.s1[0], BR1.N[1] + 0.9), BR1.N, color=RED)
        orth(d, XF1.s2, (XF1.s2[0], BR1.S[1] - 0.9), color=RED)
        orth(d, (XF1.s2[0], BR1.S[1] - 0.9), BR1.S, color=RED)

        # первинка p1/p2 -> мережа L/N (червоним, підписи)
        wire(d, XF1.p1, (XF1.p1[0] - 2.2, XF1.p1[1]), color=RED)
        wire(d, XF1.p2, (XF1.p2[0] - 2.2, XF1.p2[1]), color=RED)
        d.add(elm.Label('L 230V~').at((XF1.p1[0] - 2.4, XF1.p1[1] + 0.5)).theta(0).color(RED))
        d.add(elm.Label('N 230V~').at((XF1.p2[0] - 2.4, XF1.p2[1] - 0.5)).theta(0).color(RED))

        # ======================================================
        # Ланцюг 2: кнопка D3 (GPIO0) + C3 анти-дребезг
        # ======================================================
        NODE_BTN = (MCU.D3[0] - 2.5, MCU.D3[1])
        wire(d, MCU.D3, NODE_BTN)
        d.add(elm.Dot().at(NODE_BTN).theta(0))

        C3_TOP = (NODE_BTN[0], NODE_BTN[1] - SHUNT)
        d.add(elm.Line().at(NODE_BTN).to(C3_TOP))
        C3 = d.add(elm.Capacitor().at(C3_TOP).theta(0).down().label('C3\n100nF', loc='bottom'))
        to_gnd(d, C3.end, 0.6)

        # SW1 кнопка -> GND (ліворуч, потім униз)
        SW_END = (NODE_BTN[0] - 4.5, MCU.D3[1])
        SW1 = d.add(elm.Button().at(NODE_BTN).to(SW_END)
                    .label('SW1\n\u041a\u043d\u043e\u043f\u043a\u0430', loc='top'))
        to_gnd(d, SW1.end, 1.2)

        # ======================================================
        # Ланцюг 3: статусний LED D4 (GPIO2) + R4 330R
        # ======================================================
        NODE_LED = (MCU.D4[0] - 2.5, MCU.D4[1])
        wire(d, MCU.D4, NODE_LED)
        LED_END = (NODE_LED[0] - 5.0, MCU.D4[1])
        R4 = d.add(elm.Resistor().at(NODE_LED).to((NODE_LED[0] - 2.5, MCU.D4[1]))
                   .label('R4\n330\u03a9', loc='top'))
        LED1 = d.add(elm.LED().at(R4.end).to(LED_END)
                     .label('LED1\n\u0421\u0442\u0430\u0442\u0443\u0441', loc='bottom'))
        to_gnd(d, LED1.end, 1.2)

        # ======================================================
        # Ланцюг 4: OLED 0.96" I2C (праворуч від D1/D2)
        # ======================================================
        oled_pins = [
            IcPin(name='', pin='SDA', side='left', anchorname='SDA', slot='1/2'),
            IcPin(name='', pin='SCL', side='left', anchorname='SCL', slot='2/2'),
            IcPin(name='', pin='VCC', side='top', anchorname='VCC', slot='1/1'),
            IcPin(name='', pin='GND', side='bottom', anchorname='GND', slot='1/1'),
        ]
        OLED_SCL_TARGET = (MCU.D1[0] + 6.5, MCU.D1[1])
        OLED = d.add(elm.Ic(
            pins=oled_pins,
            pinspacing=4.2, edgepadH=1.5, edgepadW=3.0, leadlen=1.0,
            label='OLED 0.96"\nI2C SSD1306', lblloc='center',
            size=(4, 5)
        ).at(OLED_SCL_TARGET).theta(0).anchor('SCL'))
        print('OLED anchors:', {k: tuple(round(v, 2) for v in OLED.absanchors[k])
                                for k in ['SDA', 'SCL', 'VCC', 'GND'] if k in OLED.absanchors})
        wire(d, MCU.D1, OLED.SCL, color=BLUE)
        wire(d, MCU.D2, OLED.SDA, color=BLUE)
        to_vdd(d, OLED.VCC, 1.2)
        vdd_label(d, OLED.VCC, '+3.3V')
        to_gnd(d, OLED.GND, 1.2)

        # ======================================================
        # Ланцюг 5: DHT11 (праворуч від D6), R5 4.7k підтяжка
        # ======================================================
        NODE_DHT = (MCU.D6[0] + 2.4, MCU.D6[1])
        wire(d, MCU.D6, NODE_DHT)
        d.add(elm.Dot().at(NODE_DHT).theta(0))

        R5_TOP = (NODE_DHT[0], NODE_DHT[1] + 1.5)
        d.add(elm.Line().at(NODE_DHT).to(R5_TOP))
        R5 = d.add(elm.Resistor().at(R5_TOP).theta(0).label('R5\n4.7k\u03a9'))
        to_vdd(d, R5.end, 1.0)

        DHT = d.add(elm.Ic(
            pins=[
                IcPin(name='', pin='DATA', side='left', anchorname='DATA', slot='1/1'),
                IcPin(name='', pin='VCC', side='top', anchorname='VCC', slot='1/1'),
                IcPin(name='', pin='GND', side='bottom', anchorname='GND', slot='1/1'),
            ],
            pinspacing=4.2, edgepadH=1.0, edgepadW=2.0, leadlen=1.0,
            label='DHT11', lblloc='center',
            size=(3, 3)
        ).at((18.0, MCU.D6[1])).theta(0).anchor('DATA'))
        print('DHT anchors:', {k: tuple(round(v, 2) for v in DHT.absanchors[k])
                               for k in ['DATA', 'VCC', 'GND'] if k in DHT.absanchors})
        wire(d, NODE_DHT, DHT.DATA)
        to_vdd(d, DHT.VCC, 1.2)
        vdd_label(d, DHT.VCC, '+3.3V')
        to_gnd(d, DHT.GND, 1.2)

        # ======================================================
        # Ланцюг 6: реле KY-019 (IN) + R3 10k підтяжка + силова частина
        # ======================================================
        NODE_REL = (MCU.D5[0] + 2.2, MCU.D5[1])
        wire(d, MCU.D5, NODE_REL)
        d.add(elm.Dot().at(NODE_REL).theta(0))

        R3_TOP = (NODE_REL[0], NODE_REL[1] - 1.5)
        d.add(elm.Line().at(NODE_REL).to(R3_TOP))
        R3 = d.add(elm.Resistor().at(R3_TOP).theta(0).label('R3\n10k\u03a9'))
        to_gnd(d, R3.end, 0.0)

        relay_pins = [
            IcPin(name='', pin='IN', side='left', anchorname='IN', slot='1/1'),
            IcPin(name='', pin='VCC', side='top', anchorname='VCC', slot='1/1'),
            IcPin(name='', pin='GND', side='bottom', anchorname='GND', slot='1/1'),
            IcPin(name='', pin='NO', side='right', anchorname='NO', slot='1/2'),
            IcPin(name='', pin='COM', side='right', anchorname='COM', slot='2/2'),
        ]
        RELAY = d.add(elm.Ic(
            pins=relay_pins,
            pinspacing=3.0, edgepadH=1.5, edgepadW=2.5, leadlen=1.0,
            label='\u0420\u0435\u043b\u0435 5V\nKY-019 (10A)', lblloc='center',
            size=(4, 4)
        ).at((MCU.D5[0] + 5.0, MCU.D5[1])).theta(0).anchor('IN'))
        print('RELAY anchors:', {k: tuple(round(v, 2) for v in RELAY.absanchors[k])
                                 for k in ['IN', 'VCC', 'GND', 'NO', 'COM'] if k in RELAY.absanchors})
        wire(d, NODE_REL, RELAY.IN)
        to_vdd(d, RELAY.VCC, 1.2)
        vdd_label(d, RELAY.VCC, '+5V (PSU)')
        to_gnd(d, RELAY.GND, 1.2)

        # ---------------- Силова частина 230 V (червоним) ----------------
        # COM -> F1 10A -> L (фаза)
        FUSE_END = (RELAY.COM[0] + 3.0, RELAY.COM[1])
        F1 = d.add(elm.Fuse().at(RELAY.COM).to(FUSE_END).label('F1\n10A').color(RED))
        wire(d, FUSE_END, (FUSE_END[0] + 1.6, FUSE_END[1]), color=RED)
        d.add(elm.Label('L (\u0424\u0430\u0437\u0430 230V)')
              .at((FUSE_END[0] + 1.8, FUSE_END[1] + 0.5)).theta(0).color(RED))

        # NO -> розетка (hot); neutral розетки -> N
        OUTLET = d.add(elm.OutletA().at((RELAY.NO[0] + 4.0, RELAY.NO[1])).theta(0))
        print('OUTLET anchors:', {k: tuple(round(v, 2) for v in OUTLET.absanchors[k])
                                  for k in ['hot', 'neutral'] if k in OUTLET.absanchors})
        wire(d, RELAY.NO, OUTLET.hot, color=RED)
        wire(d, OUTLET.neutral, (OUTLET.neutral[0] + 2.0, OUTLET.neutral[1]), color=RED)
        d.add(elm.Label('N (\u041d\u0443\u043b\u044c 230V)')
              .at((OUTLET.neutral[0] + 2.2, OUTLET.neutral[1] - 0.5)).theta(0).color(RED))

        # ======================================================
        # Рамка + заголовок
        # ======================================================
        bbox = d.get_bbox()
        pad = 1.2
        x0, y0 = bbox.xmin - pad, bbox.ymin - pad
        x1, y1 = bbox.xmax + pad, bbox.ymax + pad
        frame = d.add(elm.Rect(corner1=(x0, y0), corner2=(x1, y1)).at((0, 0)).theta(0))
        frame.color('#555555')
        # elm.Label центрує текст на точці .at(), тому заголовок ставимо
        # по центру ширини рамки — тоді він гарантовано всередині.
        d.add(elm.Label('\u0420\u043e\u0437\u0443\u043c\u043d\u0430 \u0440\u043e\u0437\u0435\u0442\u043a\u0430 \u2014 '
                        '\u043f\u0440\u0438\u043d\u0446\u0438\u043f\u043e\u0432\u0430 \u0441\u0445\u0435\u043c\u0430 (230V~)'
                        ).at(((x0 + x1) / 2.0, y1 - 0.6)).theta(0).color('#333333'))

        svg_path = os.path.join(OUT_DIR, 'schematic.svg')
        png_path = os.path.join(OUT_DIR, 'schematic.png')
        d.save(svg_path, transparent=False)
        d.save(png_path, transparent=False, dpi=220)

        print(f'Saved: {svg_path}')
        print(f'Saved: {png_path}')
        print(f'Frame: ({x0:.2f}, {y0:.2f}) .. ({x1:.2f}, {y1:.2f})')

    return 0


if __name__ == '__main__':
    sys.exit(main())
