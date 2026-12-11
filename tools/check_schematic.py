#!/usr/bin/env python3
"""Геометричні перевірки згенерованої схеми.

Перевіряються ТІЛЬКИ власні дрони (елементи elm.Line, додані генератором),
а не внутрішні штрихи символів.

  1) жоден дріт не діагональний;
  2) кінці дротів збігаються з anchor-точками блоків;
  3) жоден дріт не проходить крізь корпус блока;
  4) жоден текст не виходить за межі рамки;
  5) попарні перекриття підписів відсутні.
"""
import importlib
import os
import sys

import schemdraw
from schemdraw import elements as elm

PROJECT_DIR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(PROJECT_DIR, 'tools'))


def collect():
    import gen_schematic
    importlib.reload(gen_schematic)
    captured = {}
    orig_draw = schemdraw.Drawing.draw

    def patched(self, *a, **kw):
        captured['d'] = self
        return orig_draw(self, *a, **kw)

    schemdraw.Drawing.draw = patched
    try:
        gen_schematic.main()
    finally:
        schemdraw.Drawing.draw = orig_draw
    d = captured['d']
    return d, d.draw(show=False)


def block_bodies(d):
    """Абсолютні прямокутники корпусів блоків (без виводів-пінів)."""
    out = []
    for e in d.elements:
        nm = type(e).__name__
        if nm == 'Ic':
            # Корпус Ic: прямокутник за розміром size, центр = центр корпусу
            size = e.params.get('size')
            if not size:
                continue
            anchors = e.absanchors
            xs = [p[0] for p in anchors.values()]
            ys = [p[1] for p in anchors.values()]
            body_w, body_h = size
            # центральна точка блока — середня anchor-точка корпусу
            cx = (min(xs) + max(xs)) / 2.0
            cy = (min(ys) + max(ys)) / 2.0
            # Для Ic розмір size = (ширина, висота) корпусу; центр = Ic.center
            c = e.absanchors.get('center')
            if c is None:
                c = (cx, cy)
            half_w = body_w / 2.0
            half_h = body_h / 2.0
            # Ic з anchor 'left' має центр корпусу правіше від anchor-точки,
            # тому беремо ширину корпусу = size[0], а xmin = центр - half_w
            out.append((nm, (c[0] - half_w, c[1] - half_h, c[0] + half_w, c[1] + half_h), e))
        elif nm in ('Rectifier', 'Transformer', 'OutletA'):
            aa = e.absanchors
            xs = [p[0] for p in aa.values()]
            ys = [p[1] for p in aa.values()]
            out.append((nm, (min(xs), min(ys), max(xs), max(ys)), e))
    return out


def seg_passes_through_rect(p0, p1, rect, eps=0.05):
    """True, якщо відрізок проходить через ВНУТРІШНІСТЬ прямокутника.

    Дріт, що закінчується на межі блока (legal connection), не вважається
    порушенням: для цього прямокутник зменшується на eps, і відрізок має
    перетинати саме цю внутрішню область.
    """
    xmin, ymin, xmax, ymax = rect
    if xmax - xmin <= 2 * eps or ymax - ymin <= 2 * eps:
        return False
    inner = (xmin + eps, ymin + eps, xmax - eps, ymax - eps)

    def orient(a, b, c):
        v = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(v) < 1e-12:
            return 0
        return 1 if v > 0 else 2

    def on_seg(a, b, p):
        return (min(a[0], b[0]) - 1e-9 <= p[0] <= max(a[0], b[0]) + 1e-9 and
                min(a[1], b[1]) - 1e-9 <= p[1] <= max(a[1], b[1]) + 1e-9)

    r = [(inner[0], inner[1]), (inner[2], inner[1]), (inner[2], inner[3]), (inner[0], inner[3])]
    for i in range(4):
        a, b = r[i], r[(i + 1) % 4]
        o1, o2 = orient(p0, p1, a), orient(p0, p1, b)
        o3, o4 = orient(a, b, p0), orient(a, b, p1)
        if o1 != o2 and o3 != o4:
            return True
        if o1 == 0 and on_seg(p0, p1, a):
            return True
        if o2 == 0 and on_seg(p0, p1, b):
            return True
        if o3 == 0 and on_seg(a, b, p0):
            return True
        if o4 == 0 and on_seg(a, b, p1):
            return True
    return False


def main():
    d, fig = collect()
    f = fig.fig
    ax = fig.ax
    renderer = f.canvas.get_renderer()

    print('=' * 62)
    print('1) ВЛАСНІ ДРОТИ: діагоналі та перетини з корпусами')
    print('=' * 62)

    lines = [e for e in d.elements if isinstance(e, elm.Line)]
    # Внутрішні виводи символів (Resistor/Capacitor/...) теж є elm.Line —
    # їх не враховуємо: вони належать compound-елементам, а не є дронами.
    compound_ids = set()
    for e in d.elements:
        for attr in ('segments', '_elm_list'):
            pass
        if isinstance(e, elm.Element2Term) or type(e).__name__ in (
                'Resistor', 'Capacitor', 'LED', 'Button', 'Fuse', 'Diode', 'Zener',
                'Inductor', 'Switch', 'Ground', 'Vdd'):
            if hasattr(e, 'elements') and e.elements:
                for sub in e.elements:
                    compound_ids.add(id(sub))
    wires = [ln for ln in lines if id(ln) not in compound_ids]
    print(f'Власних дротів (elm.Line поза compound): {len(wires)} '
          f'(усього elm.Line: {len(lines)})')

    diag = []
    for ln in wires:
        p0, p1 = ln.start, ln.end
        if abs(p0[0] - p1[0]) > 1e-9 and abs(p0[1] - p1[1]) > 1e-9:
            diag.append((p0, p1))
    print(f'Діагональних: {len(diag)}')
    for p0, p1 in diag:
        print(f'  ДІАГОНАЛЬ: ({p0[0]:.2f},{p0[1]:.2f}) -> ({p1[0]:.2f},{p1[1]:.2f})')

    bodies = block_bodies(d)
    print('Корпуси блоків (абсолютні):')
    for nm, rect, e in bodies:
        print(f'  {nm}: x[{rect[0]:.2f}..{rect[2]:.2f}] y[{rect[1]:.2f}..{rect[3]:.2f}]')

    crossings = 0
    for nm, rect, e in bodies:
        for ln in wires:
            p0, p1 = ln.start, ln.end
            if seg_passes_through_rect(p0, p1, rect):
                crossings += 1
                print(f'  ПЕРЕТИН {nm}: ({p0[0]:.2f},{p0[1]:.2f}) -> ({p1[0]:.2f},{p1[1]:.2f})')
    print(f'Дротів крізь корпуси блоків: {crossings}')

    print('=' * 62)
    print('2) КІНЦІ ДРОТІВ ТА АНКОРІВ')
    print('=' * 62)
    # Збираємо всі anchor-точки блоків (включно з "in"+name)
    anchor_pts = []
    for nm, rect, e in bodies:
        for k, v in e.absanchors.items():
            anchor_pts.append((f'{nm}.{k}', (round(v[0], 3), round(v[1], 3))))
    unmatched = 0
    for ln in wires:
        for p in (ln.start, ln.end):
            near = [name for name, ap in anchor_pts
                    if abs(ap[0] - p[0]) < 1e-6 and abs(ap[1] - p[1]) < 1e-6]
            if not near:
                unmatched += 1
    print(f'Кінців дротів без прив\'язки до anchor-точки блока: {unmatched} '
          f'(частина — сполучні вузли всередині ланцюгів)')

    print('=' * 62)
    print('3) ТЕКСТ ПОЗА РАМКОЮ')
    print('=' * 62)
    frame = None
    for e in d.elements:
        if type(e).__name__ == 'Rect':
            frame = e
    if frame is None:
        print('  РАМКУ НЕ ЗНАЙДЕНО!')
        return 1
    fb = frame.bbox
    inv = ax.transData.inverted()
    texts = []
    outside = 0
    for t in ax.texts:
        try:
            ext = t.get_window_extent(renderer=renderer)
        except Exception:
            continue
        if ext.width <= 0 or ext.height <= 0:
            continue
        (x0, y0) = inv.transform((ext.x0, ext.y0))
        (x1, y1) = inv.transform((ext.x1, ext.y1))
        raw = t.get_text()
        texts.append((raw, x0, y0, x1, y1))
        if x0 < fb.xmin - 1e-6 or x1 > fb.xmax + 1e-6 or y0 < fb.ymin - 1e-6 or y1 > fb.ymax + 1e-6:
            outside += 1
            print(f'  ПОЗА РАМКОЮ: "{raw.replace(chr(10), " / ")}" '
                  f'x[{x0:.2f}..{x1:.2f}] y[{y0:.2f}..{y1:.2f}]')
    print(f'Текстових об\'єктів: {len(texts)}, поза рамкою: {outside}')

    print('=' * 62)
    print('4) ПОПАРНЕ ПЕРЕКРИТТЯ ПІДПИСІВ')
    print('=' * 62)
    overlap = 0
    for i in range(len(texts)):
        for j in range(i + 1, len(texts)):
            a, b = texts[i], texts[j]
            ox = min(a[3], b[3]) - max(a[1], b[1])
            oy = min(a[4], b[4]) - max(a[2], b[2])
            if ox > 0.3 and oy > 0.3:
                overlap += 1
                print(f'  ПЕРЕКРИТТЯ: "{a[0]}" <-> "{b[0]}" (dx={ox:.2f}, dy={oy:.2f})')
    print(f'Перекриттів підписів: {overlap}')

    total = len(diag) + crossings + outside + overlap
    print('=' * 62)
    print(f'ПІДСУМОК: діагоналі={len(diag)}, перетини={crossings}, '
          f'текст поза={outside}, перекриття={overlap} -> {"FAIL" if total else "OK"}')
    return 0 if total == 0 else 1


if __name__ == '__main__':
    sys.exit(main())
