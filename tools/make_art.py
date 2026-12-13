#!/usr/bin/env python3
"""Draws the port's own artwork: icons, banners and RecompLauncher store art.

Everything here is original pixel art made from code, in the C64 palette: a sunny lakeside under a raster-bar sky,
palm trees, giant mushrooms and lily pads, slime bubbles, and the port's emblem (a cassette with a slime drip and two
eyes), with the title set in the port's own 5x7 font. No graphics from the game (or its box) are used.
Output: art/, art/store/, and src/frontend/icon_data.h (the window icon).
"""
import math, os, random, re
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, 'art'); STORE = os.path.join(OUT, 'store')
PAL = [0x000000, 0xFFFFFF, 0x883932, 0x67B6BD, 0x8B3F96, 0x55A049, 0x40318D, 0xBFCE72,
       0x8B5429, 0x574200, 0xB86962, 0x505050, 0x787878, 0x94E089, 0x7869C4, 0x9F9F9F]
BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW, ORANGE, BROWN, PINK, DGREY, GREY, LGREEN, LBLUE, LGREY = range(16)
def C(i, a=255): v = PAL[i]; return (v >> 16, (v >> 8) & 255, v & 255, a)
BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]

# ---- the port's 5x7 font (src/hud/font.c) ----
FONT = {}
for m in re.finditer(r"\{'(\\'|.)',\s*\{([^}]*)\}\}", open(os.path.join(ROOT, 'src', 'hud', 'font.c')).read()):
    FONT[m.group(1).replace("\\'", "'")] = re.findall(r'"([.#]{5})"', m.group(2))

class Canvas:
    """a small low-resolution picture; every drawing call works in its pixels, scaled up at the end"""
    def __init__(s, w, h, bg=None):
        s.w, s.h = w, h; s.im = Image.new('RGBA', (w, h), C(bg) if bg is not None else (0, 0, 0, 0)); s.px = s.im.load()
    def put(s, x, y, c):
        if 0 <= x < s.w and 0 <= y < s.h: s.px[int(x), int(y)] = C(c) if isinstance(c, int) else c
    def rect(s, x0, y0, x1, y1, c):
        for y in range(int(y0), int(y1)):
            for x in range(int(x0), int(x1)): s.put(x, y, c)
    def disc(s, cx, cy, r, c, dither=None):
        for y in range(int(cy - r - 1), int(cy + r + 2)):
            for x in range(int(cx - r - 1), int(cx + r + 2)):
                if (x + .5 - cx) ** 2 + (y + .5 - cy) ** 2 <= r * r:
                    if dither is None or BAYER[y & 3][x & 3] < dither: s.put(x, y, c)
    def ellipse(s, cx, cy, rx, ry, c):
        for y in range(int(cy - ry - 1), int(cy + ry + 2)):
            for x in range(int(cx - rx - 1), int(cx + rx + 2)):
                if ((x + .5 - cx) / rx) ** 2 + ((y + .5 - cy) / ry) ** 2 <= 1: s.put(x, y, c)
    def up(s, k): return s.im.resize((s.w * k, s.h * k), Image.NEAREST)

def mix(cv, x, y, a, b, t):
    """dithered blend of palette colours a..b, t in 0..1"""
    cv.put(x, y, b if BAYER[y & 3][x & 3] < t * 16 else a)

def text(cv, x, y, s, fill_rows, sc=1, outline=BLACK, shadow=BLUE, spacing=1):
    """title text: per-row colours (a gradient down each letter), black outline and a drop shadow"""
    cells = set(); cx = x
    for ch in s:
        rows = FONT.get(ch.upper(), ['.....'] * 7)
        for gy, row in enumerate(rows):
            for gx, b in enumerate(row):
                if b == '#':
                    for dy in range(sc):
                        for dx in range(sc): cells.add((cx + gx * sc + dx, y + gy * sc + dy, gy))
        cx += (5 + spacing) * sc
    pts = {(a, b) for a, b, _ in cells}
    if shadow is not None:
        for a, b in pts:
            for d in range(1, max(2, sc // 2) + 1): cv.put(a + d, b + d, shadow)
    if outline is not None:
        for a, b in pts:
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1): cv.put(a + dx, b + dy, outline)
    for a, b, gy in cells: cv.put(a, b, fill_rows[min(gy, len(fill_rows) - 1)])
def text_w(s, sc=1, spacing=1): return len(s) * (5 + spacing) * sc - spacing * sc
TITLE_ROWS = [WHITE, LGREEN, LGREEN, LGREEN, GREEN, GREEN, BROWN]   # slime green
SUB_ROWS = [WHITE, YELLOW, YELLOW, YELLOW, YELLOW, ORANGE, ORANGE]

# ---- pieces ----
def sky(cv, horizon, rnd, clouds=True):
    """C64 raster-bar daytime sky: solid bands with short dithered steps between them"""
    bands = [BLUE, LBLUE, LBLUE, CYAN, LGREY]
    stops = [0.0, 0.25, 0.5, 0.78, 0.95]
    step = max(2, horizon // 24)
    for y in range(horizon):
        f = y / max(1, horizon - 1); i = max(k for k in range(len(stops)) if stops[k] <= f)
        a = bands[i]; nxt = stops[i + 1] * (horizon - 1) if i + 1 < len(stops) else None
        for x in range(cv.w):
            if nxt is not None and y > nxt - step: mix(cv, x, y, a, bands[i + 1], (y - (nxt - step)) / step)
            else: cv.put(x, y, a)
    if clouds:
        for _ in range(max(2, cv.w // 110)):
            cloud(cv, rnd.uniform(.05, .95) * cv.w, rnd.uniform(.12, .42) * horizon, max(3, horizon * rnd.uniform(.05, .08)), rnd)

def cloud(cv, cx, cy, r, rnd):
    puffs = [(cx + dx * r, cy + dy * r, r * s) for dx, dy, s in ((-1.4, .3, .7), (-.5, 0, 1), (.6, -.2, 1.1), (1.6, .3, .75))]
    for x, y, rr in puffs: cv.disc(x, y + rr * .25, rr, LGREY)
    for x, y, rr in puffs: cv.disc(x - rr * .1, y, rr * .9, WHITE)

def sun(cv, cx, cy, r):
    for k in range(12):                                     # short dithered rays
        a = k / 12 * 6.283
        for d in range(int(r * 1.35), int(r * 1.8)):
            x, y = int(cx + math.cos(a) * d), int(cy + math.sin(a) * d)
            if BAYER[y & 3][x & 3] < 9: cv.put(x, y, YELLOW)
    cv.disc(cx, cy, r, ORANGE); cv.disc(cx - r * .1, cy - r * .1, r * .85, YELLOW); cv.disc(cx - r * .3, cy - r * .3, r * .3, WHITE)

def ridge(cv, base, amp, seed, c, top=None, k=1.0, until=None):
    rnd = random.Random(seed); ph = [rnd.random() * 6.28 for _ in range(3)]
    ys = []
    for x in range(cv.w):
        u = x / cv.w * k
        y = base - amp * (0.55 * math.sin(u * 6.3 + ph[0]) + 0.3 * math.sin(u * 15 + ph[1]) + 0.15 * math.sin(u * 37 + ph[2]))
        ys.append(int(y))
        for yy in range(int(y), until if until is not None else cv.h): cv.put(x, yy, c)
        if top is not None: cv.put(x, int(y), top)
    return ys

def lake(cv, top, bottom, rnd):
    """water in raster bands with ripple highlights"""
    for y in range(top, bottom):
        f = (y - top) / max(1, bottom - top)
        a, b = (CYAN, LBLUE) if f < .5 else (LBLUE, BLUE)
        for x in range(cv.w): mix(cv, x, y, a, b, (f * 2) % 1)
    for _ in range(cv.w * (bottom - top) // 220):
        x, y = rnd.randrange(cv.w), rnd.randrange(top, bottom)
        for d in range(rnd.randint(2, 5)): cv.put(x + d, y, WHITE if d % 3 else LGREY)

def lily(cv, cx, cy, r, flower=False):
    cv.ellipse(cx, cy, r + 1, r * .45 + 1, BLACK)
    cv.ellipse(cx, cy, r, r * .45, GREEN)
    cv.ellipse(cx - r * .25, cy - r * .1, r * .5, r * .2, LGREEN)
    for x in range(int(cx), int(cx + r + 1)): cv.put(x, int(cy), BLACK)     # the notch
    if flower:
        cv.disc(cx - r * .3, cy - r * .35, max(1, r * .3), PINK); cv.put(cx - r * .3, cy - r * .35, WHITE)

def palm(cv, x, ground, h, rnd, lean=1):
    """an original palm: curved trunk with rings, fronds of dithered green"""
    pts = []
    for i in range(int(h)):
        t = i / h; pts.append((x + lean * h * 0.18 * t * t, ground - i))
    w = max(1, int(h / 14))
    for i, (px, py) in enumerate(pts):
        cv.rect(px - w - 1, py, px + w + 1, py + 1, BLACK)
    for i, (px, py) in enumerate(pts):
        cv.rect(px - w, py, px + w, py + 1, ORANGE if (i // max(2, w * 2)) % 2 else BROWN)
    tx, ty = pts[-1]
    for k in range(7):                                       # fronds
        a = -math.pi + k / 6 * math.pi + rnd.uniform(-.15, .15)
        L = h * rnd.uniform(.38, .55)
        for j in range(int(L)):
            t = j / L
            fx = tx + math.cos(a) * j; fy = ty + math.sin(a) * j * .55 + (t * t) * L * .45
            th = max(1, int((1 - t) * h / 16) + 1)
            for d in range(-th, th + 1): cv.put(fx, fy + d, BLACK)
        for j in range(int(L)):
            t = j / L
            fx = tx + math.cos(a) * j; fy = ty + math.sin(a) * j * .55 + (t * t) * L * .45
            th = max(0, int((1 - t) * h / 16))
            for d in range(-th, th + 1): cv.put(fx, fy + d, LGREEN if d < 0 else GREEN)
    cv.disc(tx - 1, ty + 2, max(1, h / 22), BROWN)            # coconuts
    cv.disc(tx + 2, ty + 3, max(1, h / 22), BROWN)

def mushroom(cv, x, ground, h, cap=RED, spots=WHITE):
    sw = max(2, h * .22)
    cv.rect(x - sw / 2 - 1, ground - h * .6, x + sw / 2 + 1, ground, BLACK)
    cv.rect(x - sw / 2, ground - h * .6, x + sw / 2, ground, WHITE)
    cv.rect(x + sw / 2 - max(1, sw / 3), ground - h * .6, x + sw / 2, ground, LGREY)
    r = h * .5; cy = ground - h * .55
    for y in range(int(cy - r - 1), int(cy + 2)):           # cap: a half ellipse
        for xx in range(int(x - r - 2), int(x + r + 3)):
            q = ((xx + .5 - x) / (r + 1)) ** 2 + ((y + .5 - cy) / (r * .75 + 1)) ** 2
            if q <= 1 and y <= cy: cv.put(xx, y, BLACK)
    for y in range(int(cy - r), int(cy + 1)):
        for xx in range(int(x - r - 1), int(x + r + 2)):
            q = ((xx + .5 - x) / r) ** 2 + ((y + .5 - cy) / (r * .75)) ** 2
            if q <= 1 and y <= cy: cv.put(xx, y, cap)
    for ox, oy, rr in ((-.45, -.3, .16), (.2, -.55, .14), (.55, -.2, .12), (-.05, -.15, .1)):
        cv.disc(x + ox * r, cy + oy * r, max(1, rr * r), spots)

def bubble(cv, cx, cy, r):
    for y in range(int(cy - r - 1), int(cy + r + 2)):
        for x in range(int(cx - r - 1), int(cx + r + 2)):
            d = math.hypot(x + .5 - cx, y + .5 - cy)
            if r - 1.2 < d <= r: cv.put(x, y, LGREEN)
            elif d <= r - 1.2 and BAYER[y & 3][x & 3] < 3: cv.put(x, y, GREEN)
    cv.put(cx - r * .45, cy - r * .45, WHITE)
    if r >= 4: cv.put(cx - r * .45 + 1, cy - r * .45, WHITE)

def _emblem(cv, cx, cy, s, word='CR'):
    """the port's emblem on a 32-unit grid of size s: a cassette, slime over its top edge dripping down, two eyes"""
    x0, y0 = cx - 16 * s, cy - 16 * s
    def R(a, b, c, d, col): cv.rect(x0 + a * s, y0 + b * s, x0 + c * s, y0 + d * s, col)
    R(1, 7, 31, 28, DGREY); R(1, 27, 31, 28, BLACK)                        # shell
    R(3.5, 9, 28.5, 21, LBLUE); R(3.5, 12, 28.5, 14, PURPLE)               # label with a stripe
    R(8.5, 15, 23.5, 20, BLACK)                                            # window
    for rx in (11.5, 20.5):                                                # reels
        cv.disc(x0 + rx * s, y0 + 17.5 * s, 2.1 * s, LGREY); cv.disc(x0 + rx * s, y0 + 17.5 * s, .9 * s, BLACK)
    R(8, 23, 24, 28, GREY); R(8, 23, 24, 23.6, LGREY)                       # the lower ramp
    for hx in (11, 21): cv.disc(x0 + hx * s, y0 + 25.5 * s, .8 * s, BLACK)
    if word and s >= 1.5:
        sc = max(1, int(s * .5)); tw = text_w(word, sc)
        text(cv, int(cx - tw / 2), int(y0 + 9.4 * s), word, [BLUE] * 7, sc, outline=None, shadow=None)
    R(2, 4.5, 30, 8.5, GREEN); R(2, 4.5, 30, 5.3, LGREEN)                    # the slime on top
    for dx, ln in ((5, 6), (12, 10), (18.5, 4), (26, 8)):                    # drips
        R(dx - 1.3, 6, dx + 1.3, 6 + ln, GREEN); R(dx - 1.3, 6, dx - .5, 6 + ln, LGREEN)
        cv.disc(x0 + dx * s, y0 + (6 + ln) * s, 1.3 * s, GREEN)
    for ex in (12.5, 19.5):                                                  # eyes on the slime
        cv.disc(x0 + ex * s, y0 + 3.8 * s, 2.6 * s, BLACK)
        cv.disc(x0 + ex * s, y0 + 3.8 * s, 2.1 * s, WHITE)
        cv.disc(x0 + (ex + .5) * s, y0 + 4.3 * s, 1.0 * s, BLACK)
        cv.put(x0 + (ex - .7) * s, y0 + 3 * s, WHITE)

def outlined(cv, draw, *args, **kw):
    layer = Canvas(cv.w, cv.h); draw(layer, *args, **kw)
    a = layer.im.split()[3]; from PIL import ImageFilter
    ring = a.filter(ImageFilter.MaxFilter(3))
    dark = Image.new('RGBA', layer.im.size, C(BLACK)); dark.putalpha(ring)
    cv.im.alpha_composite(dark); cv.im.alpha_composite(layer.im); cv.px = cv.im.load()
def emblem(cv, cx, cy, s, word='CR'): outlined(cv, _emblem, cx, cy, s, word)

def island(cv, cx, top, w, h):
    """a rocky island with a grass top, sitting in the lake"""
    for x in range(int(cx - w / 2), int(cx + w / 2)):
        d = (x - cx) / (w / 2)
        t = int(top + h * .25 * d * d)
        for y in range(t, int(top + h)):
            f = (y - t) / h
            if y == t: cv.put(x, y, LGREEN)
            elif y < t + 2 + h * .06: cv.put(x, y, GREEN)
            else: mix(cv, x, y, ORANGE, BROWN, min(1, f * 1.4 + ((x * 5 + y * 3) % 7) / 20))

# ---- whole pictures ----
def landscape(w, h, seed=11, title=None, sub=None, focus=0.68, items=True):
    rnd = random.Random(seed); cv = Canvas(w, h)
    horizon = int(h * 0.62)
    sky(cv, horizon + 2, rnd, clouds=not title)
    sun(cv, w * (0.94 if title else 0.12), h * (0.13 if title else 0.16), max(3, h * (0.055 if title else 0.07)))
    far = ridge(cv, h * 0.58, h * 0.05, seed + 1, PURPLE, top=LBLUE, k=0.8, until=horizon + 2)
    lake(cv, horizon + 2, h, rnd)
    cxs = int(w * focus); iw = w * .34; itop = int(h * .56)
    island(cv, cxs, itop, iw, h * .3)
    for i, (dx, hh, cap) in enumerate(((-.3, .17, RED), (.05, .24, RED), (.28, .13, ORANGE))):    # mushrooms on the island
        x = cxs + dx * iw
        mushroom(cv, x, itop + int(h * .3 * .25 * (2 * dx) ** 2) + 1, h * hh, cap)
    palm(cv, cxs - iw * .42, itop + int(h * .06), h * .34, rnd, lean=-1)
    palm(cv, cxs + iw * .44, itop + int(h * .07), h * .28, rnd, lean=1)
    for i in range(max(3, w // 60)):                                   # lily pads on the water
        x = rnd.uniform(.03, .97) * w
        if abs(x - cxs) < iw * .55: continue
        y = rnd.uniform(horizon + 6, h - 6)
        lily(cv, x, y, max(2, h * rnd.uniform(.025, .045)), flower=rnd.random() < .35)
    ground = int(h * .93)                                              # the near bank
    for x in range(w):
        g = ground + int(2 * math.sin(x / 11) + rnd.choice([0, 0, 1]))
        for y in range(g, h): cv.put(x, y, GREEN if y > g else LGREEN)
    if items:
        s = max(1, h // 64)
        ex, ey = int(w * (focus + 0.005)), int(h * (0.2 if h >= 300 else 0.26))
        emblem(cv, ex, ey, s * 0.55, word='CR' if h >= 120 else '')
        for i in range(min(9, max(4, w // 40))):                       # slime bubbles rising round the emblem
            ang = i / 8 * 6.28 + .4
            bubble(cv, ex + math.cos(ang) * w * rnd.uniform(.08, .14), ey + math.sin(ang) * h * rnd.uniform(.08, .18), max(2, h * rnd.uniform(.015, .03)))
    if title:
        sc = max(1, min(int(w * 0.62 / text_w(title, 1)), h // 16))
        tx = int(w * 0.05); ty = int(h * 0.12)
        text(cv, tx, ty, title, TITLE_ROWS, sc)
        if sub:
            s2 = max(1, sc // 2)
            for i, line in enumerate(sub):
                text(cv, tx + sc // 2, ty + 9 * sc + i * 10 * s2, line, SUB_ROWS, s2, shadow=None)
    return cv

def cover(w=150, h=225):
    """the store's portrait cover (600x900 at 4x): the middle of a wide lakeside scene, the title across the top"""
    wide = landscape(w * 2, h, seed=17, focus=0.5)
    cv = Canvas(w, h)
    for y in range(h):
        for x in range(w): cv.put(x, y, wide.px[x + w // 2, y])
    t = 'CREATURES'; sc = max(1, int(w * 0.86 / text_w(t, 1)))
    text(cv, (w - text_w(t, sc)) // 2, int(h * 0.04), t, TITLE_ROWS, sc)
    for i, line in enumerate(('C64 1990', 'NATIVE PC PORT')):
        text(cv, (w - text_w(line, 1)) // 2, h - 22 + i * 9, line, SUB_ROWS, 1, shadow=None)
    return cv

def _rounded(full, n, radius):
    cv = Canvas(n, n)
    mask = Image.new('L', (n, n), 0); ImageDraw.Draw(mask).rounded_rectangle([0, 0, n - 1, n - 1], radius=radius, fill=255)
    cv.im.paste(full.im, (0, 0), mask)
    return cv

def icon64():
    rnd = random.Random(5); full = Canvas(64, 64)
    sky(full, 46, rnd, clouds=False)
    sun(full, 54, 9, 4)
    lake(full, 46, 64, rnd)
    lily(full, 9, 56, 5, flower=True); lily(full, 53, 58, 4)
    emblem(full, 32, 33, 1.55, word='CR')
    bubble(full, 9, 14, 3); bubble(full, 15, 24, 2)
    cv = _rounded(full, 64, 11)
    ImageDraw.Draw(cv.im).rounded_rectangle([0, 0, 63, 63], radius=11, outline=C(BLACK), width=1)
    return cv.im

def icon_small(n):
    """16-32 px: the emblem alone reads best"""
    rnd = random.Random(5); full = Canvas(32, 32)
    sky(full, 32, rnd, clouds=False)
    emblem(full, 16, 17, 0.88, word='')
    return _rounded(full, 32, 6).im.resize((n, n), Image.NEAREST if 32 % n == 0 else Image.BOX)

def logo(k=5):
    t, sc = 'CREATURES', 4
    w = text_w(t, sc) + 4 * sc; h = 7 * sc + 4 * sc
    cv = Canvas(w, h)
    text(cv, 2 * sc, sc, t, TITLE_ROWS, sc)
    return cv.up(k)

def main():
    os.makedirs(STORE, exist_ok=True)
    big = icon64()
    sizes = {n: (icon_small(n) if n <= 32 else big.resize((n, n), Image.NEAREST if n % 64 == 0 else Image.BOX)) for n in (16, 24, 32, 48)}
    for n in (64, 128, 256, 512): sizes[n] = big.resize((n, n), Image.NEAREST)
    for n, im in sizes.items():
        if n <= 256: im.save(os.path.join(OUT, f'icon_{n}.png'))
    sizes[256].save(os.path.join(OUT, 'creatures.ico'), sizes=[(n, n) for n in (16, 24, 32, 48, 64, 128, 256)],
                    append_images=[sizes[n] for n in (16, 24, 32, 48, 64, 128)])
    sizes[512].save(os.path.join(STORE, 'icon_512.png'))
    landscape(320, 160, title='CREATURES', sub=['UNOFFICIAL NATIVE PC PORT', 'OF THE 1990 C64 CLASSIC']).up(4).convert('RGB').save(os.path.join(OUT, 'social_preview.png'))
    landscape(320, 80, title='CREATURES', sub=['NATIVE PC PORT - CYCLE-EXACT C64'], focus=0.76).up(4).convert('RGB').save(os.path.join(OUT, 'readme_banner.png'))
    landscape(960, 540, focus=0.62).up(4).convert('RGB').save(os.path.join(STORE, 'backdrop_3840x2160.png'))
    g = landscape(230, 108, title='CREATURES', focus=0.74).up(4).crop((0, 0, 920, 430)); g.convert('RGB').save(os.path.join(STORE, 'grid_920x430.png'))
    logo().save(os.path.join(STORE, 'logo.png'))
    cover().up(4).convert('RGB').save(os.path.join(STORE, 'cover_600x900.png'))
    im = sizes[64]; px = im.load()                     # window icon for SDL (the .exe icon is creatures.ico)
    with open(os.path.join(ROOT, 'src', 'frontend', 'icon_data.h'), 'w') as f:
        f.write('/* GENERATED by tools/make_art.py: the window icon, 64x64 RGBA (the port\'s own drawing). */\n')
        f.write('static const unsigned char creatures_icon_rgba[64 * 64 * 4] = {\n')
        for y in range(64): f.write('    ' + ','.join('%d,%d,%d,%d' % px[x, y] for x in range(64)) + ',\n')
        f.write('};\n')
    print('written to', OUT)

if __name__ == '__main__': main()
