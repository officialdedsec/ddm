#!/usr/bin/env python3
"""Draw the flag shown beside a download's server country, into res/cflags/<cc>.png.

Drawn rather than fetched, like the language flags in make_flags.py, so the repository carries no third-party
artwork. 48x32 with a hairline border; Windows scales them down to whatever the screen's DPI asks for.

Which countries get one, and which don't: a flag is drawn only when its design is geometry - bands, crosses,
cantons, triangles, discs, stars, crescents. Flags whose point is a coat of arms, an emblem, an animal, a map
or writing are left out on purpose, because rectangles cannot approximate those without getting them wrong,
and a wrong flag is worse than none. Those countries show a plain globe next to the country's name instead,
which DDM draws from res/cflags/zz.png.

The twenty-one language flags already in res/flags are reused where they are the same drawing, so nothing is
drawn twice.

    python3 tools/make_country_flags.py
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from PIL import Image, ImageDraw           # noqa: E402

import make_flags as mf                    # noqa: E402
from make_flags import H, SS, W, bands, canvas, star   # noqa: E402

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'res', 'cflags')


# ----------------------------------------------------------------- shapes the flags are made of
def fill_all(d, c):
    d.rectangle([0, 0, W * SS, H * SS], fill=c)


def vcross(d, colour, cx, thick, edge=None, ethick=0.0):
    """A Nordic cross: upright at cx (a fraction of the width), arm across the middle."""
    x, t = W * SS * cx, H * SS * thick / 2
    y = H * SS / 2
    if edge:
        e = H * SS * ethick / 2
        d.rectangle([x - t - e, 0, x + t + e, H * SS], fill=edge)
        d.rectangle([0, y - t - e, W * SS, y + t + e], fill=edge)
    d.rectangle([x - t, 0, x + t, H * SS], fill=colour)
    d.rectangle([0, y - t, W * SS, y + t], fill=colour)


def canton(d, colour, w=0.5, h=0.5):
    d.rectangle([0, 0, W * SS * w, H * SS * h], fill=colour)


def crescent(d, cx, cy, r, colour, behind, turn=0.0):
    """A disc with a smaller disc of the background colour cut out of it, opening to the right."""
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=colour)
    o = r * 0.30
    d.ellipse([cx - r + o + r * 0.10 * math.cos(turn), cy - r + o * 0.2, cx + r + o + r * 0.10 * math.cos(turn), cy + r + o * 0.2], fill=behind)


def hoist_triangle(d, colour, reach=0.5):
    d.polygon([(0, 0), (W * SS * reach, H * SS / 2), (0, H * SS)], fill=colour)


def disc(d, cx, cy, r, colour):
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=colour)


# ----------------------------------------------------------------- the flags
def united_states():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    for i in range(0, 13, 2):                       # seven red stripes of thirteen
        d.rectangle([0, H * SS * i // 13, W * SS, H * SS * (i + 1) // 13], fill='#B31942')
    cw, ch = W * SS * 0.40, H * SS * 7 / 13
    d.rectangle([0, 0, cw, ch], fill='#0A3161')
    r = ch * 0.052
    for row in range(9):                            # nine rows: six stars, then five, offset
        n = 6 if row % 2 == 0 else 5
        for col in range(n):
            x = cw * (col + (1 if n == 6 else 1.5)) / 6.5
            y = ch * (row + 1) / 10
            star(d, x, y, r, '#FFFFFF')
    return im


def canada():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    d.rectangle([0, 0, W * SS // 4, H * SS], fill='#D80621')
    d.rectangle([W * SS * 3 // 4, 0, W * SS, H * SS], fill='#D80621')
    cx, cy, s = W * SS / 2, H * SS * 0.50, H * SS * 0.40
    half = [(0.000, -1.000), (0.092, -0.680), (0.350, -0.730), (0.270, -0.450), (0.600, -0.175),
            (0.515, -0.090), (0.560, 0.120), (0.270, 0.068), (0.235, 0.200), (0.088, 0.040),
            (0.128, 0.620), (0.045, 0.620), (0.045, 0.760)]
    poly = [(cx + x * s, cy + y * s) for x, y in half]
    poly += [(cx - x * s, cy + y * s) for x, y in reversed(half)]
    d.polygon(poly, fill='#D80621')
    return im


def _union_canton(d, w, h):
    """The Union Flag, drawn into the top-left w x h box: the canton of AU and NZ."""
    d.rectangle([0, 0, w, h], fill='#012169')
    for a, b in (((0, 0), (w, h)), ((w, 0), (0, h))):
        d.line([a, b], fill='#FFFFFF', width=int(h * 0.20))
    d.line([(0, 0), (w, h)], fill='#C8102E', width=int(h * 0.09))
    d.line([(w, 0), (0, h)], fill='#C8102E', width=int(h * 0.09))
    d.rectangle([0, h * 5 // 13, w, h * 8 // 13], fill='#FFFFFF')
    d.rectangle([w * 5 // 13, 0, w * 8 // 13, h], fill='#FFFFFF')
    d.rectangle([0, h * 6 // 13, w, h * 7 // 13], fill='#C8102E')
    d.rectangle([w * 6 // 13, 0, w * 7 // 13, h], fill='#C8102E')


def australia():
    im, d = canvas()
    fill_all(d, '#00008B')
    _union_canton(d, int(W * SS * 0.5), int(H * SS * 0.5))
    star(d, W * SS * 0.25, H * SS * 0.76, H * SS * 0.13, '#FFFFFF', points=7, inner=0.50)
    for x, y, r in ((0.78, 0.18, 0.075), (0.90, 0.46, 0.075), (0.78, 0.76, 0.075), (0.62, 0.56, 0.075), (0.84, 0.60, 0.045)):
        star(d, W * SS * x, H * SS * y, H * SS * r, '#FFFFFF', points=7, inner=0.50)
    return im


def new_zealand():
    im, d = canvas()
    fill_all(d, '#00247D')
    _union_canton(d, int(W * SS * 0.5), int(H * SS * 0.5))
    for x, y in ((0.78, 0.22), (0.88, 0.50), (0.76, 0.78), (0.66, 0.50)):
        star(d, W * SS * x, H * SS * y, H * SS * 0.105, '#FFFFFF')
        star(d, W * SS * x, H * SS * y, H * SS * 0.062, '#CC142B')
    return im


def south_africa():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    d.polygon([(0, 0), (W * SS, 0), (W * SS, H * SS * 0.38), (0, H * SS * 0.38)], fill='#E03C31')
    d.polygon([(0, H * SS * 0.62), (W * SS, H * SS * 0.62), (W * SS, H * SS), (0, H * SS)], fill='#002395')
    d.polygon([(0, H * SS * 0.26), (W * SS * 0.30, H * SS / 2), (0, H * SS * 0.74)], fill='#FFFFFF')
    d.polygon([(0, H * SS * 0.30), (W * SS * 0.255, H * SS / 2), (0, H * SS * 0.70)], fill='#007749')
    d.polygon([(W * SS * 0.14, H * SS * 0.38), (W * SS, H * SS * 0.30), (W * SS, H * SS * 0.70), (W * SS * 0.14, H * SS * 0.62)], fill='#FFFFFF')
    d.polygon([(W * SS * 0.225, H * SS * 0.44), (W * SS, H * SS * 0.375), (W * SS, H * SS * 0.625), (W * SS * 0.225, H * SS * 0.56)], fill='#007749')
    d.polygon([(0, 0), (W * SS * 0.30, H * SS / 2), (0, H * SS)], fill='#000000')
    d.polygon([(0, H * SS * 0.10), (W * SS * 0.215, H * SS / 2), (0, H * SS * 0.90)], fill='#FFB81C')
    d.polygon([(0, H * SS * 0.20), (W * SS * 0.135, H * SS / 2), (0, H * SS * 0.80)], fill='#000000')
    return im


def singapore():
    im, d = canvas()
    bands(d, ['#EF3340', '#FFFFFF'])
    cx, cy, r = W * SS * 0.26, H * SS * 0.26, H * SS * 0.17
    crescent(d, cx, cy, r, '#FFFFFF', '#EF3340')
    for x, y in ((0.345, 0.155), (0.415, 0.255), (0.385, 0.375), (0.305, 0.375), (0.275, 0.255)):
        star(d, W * SS * x, H * SS * y, H * SS * 0.055, '#FFFFFF')
    return im


def sweden():
    im, d = canvas()
    fill_all(d, '#006AA7')
    vcross(d, '#FECC00', 0.36, 0.22)
    return im


def norway():
    im, d = canvas()
    fill_all(d, '#BA0C2F')
    vcross(d, '#00205B', 0.36, 0.17, edge='#FFFFFF', ethick=0.095)
    return im


def finland():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    vcross(d, '#002F6C', 0.36, 0.22)
    return im


def denmark():
    im, d = canvas()
    fill_all(d, '#C8102E')
    vcross(d, '#FFFFFF', 0.36, 0.22)
    return im


def iceland():
    im, d = canvas()
    fill_all(d, '#02529C')
    vcross(d, '#DC1E35', 0.36, 0.17, edge='#FFFFFF', ethick=0.095)
    return im


def switzerland():
    im, d = canvas()
    fill_all(d, '#DA291C')
    span, t = H * SS * 0.64, H * SS * 0.20
    cx, cy = W * SS / 2, H * SS / 2
    d.rectangle([cx - t / 2, cy - span / 2, cx + t / 2, cy + span / 2], fill='#FFFFFF')
    d.rectangle([cx - span / 2, cy - t / 2, cx + span / 2, cy + t / 2], fill='#FFFFFF')
    return im


def austria():
    im, d = canvas()
    bands(d, ['#ED2939', '#FFFFFF', '#ED2939'])
    return im


def belgium():
    im, d = canvas()
    bands(d, ['#000000', '#FDDA24', '#EF3340'], vertical=True)
    return im


def ireland():
    im, d = canvas()
    bands(d, ['#169B62', '#FFFFFF', '#FF883E'], vertical=True)
    return im


def greece():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    for i in range(0, 9, 2):
        d.rectangle([0, H * SS * i // 9, W * SS, H * SS * (i + 1) // 9], fill='#004C98')
    c = H * SS * 5 / 9
    d.rectangle([0, 0, c, c], fill='#004C98')
    d.rectangle([c * 0.4, 0, c * 0.6, c], fill='#FFFFFF')
    d.rectangle([0, c * 0.4, c, c * 0.6], fill='#FFFFFF')
    return im


def czechia():
    im, d = canvas()
    bands(d, ['#FFFFFF', '#D7141A'])
    d.polygon([(0, 0), (W * SS * 0.5, H * SS / 2), (0, H * SS)], fill='#11457E')
    return im


def hungary():
    im, d = canvas()
    bands(d, ['#CE2939', '#FFFFFF', '#477050'])
    return im


def romania():
    im, d = canvas()
    bands(d, ['#002B7F', '#FCD116', '#CE1126'], vertical=True)
    return im


def bulgaria():
    im, d = canvas()
    bands(d, ['#FFFFFF', '#00966E', '#D62612'])
    return im


def ukraine():
    im, d = canvas()
    bands(d, ['#0057B7', '#FFD700'])
    return im


def lithuania():
    im, d = canvas()
    bands(d, ['#FDB913', '#006A44', '#C1272D'])
    return im


def latvia():
    im, d = canvas()
    fill_all(d, '#9E3039')
    d.rectangle([0, H * SS * 0.40, W * SS, H * SS * 0.60], fill='#FFFFFF')
    return im


def estonia():
    im, d = canvas()
    bands(d, ['#0072CE', '#000000', '#FFFFFF'])
    return im


def luxembourg():
    im, d = canvas()
    bands(d, ['#ED2939', '#FFFFFF', '#00A1DE'])
    return im


def north_macedonia():
    im, d = canvas()
    fill_all(d, '#D20000')
    cx, cy = W * SS * 0.5, H * SS * 0.5
    disc(d, cx, cy, H * SS * 0.20, '#FFE600')
    for i in range(8):
        a = i * math.pi / 4 + math.pi / 8
        far = W * SS * 1.2
        half = H * SS * 0.085
        p = (cx + far * math.cos(a), cy + far * math.sin(a))
        n = (-math.sin(a), math.cos(a))
        d.polygon([(cx + n[0] * half * 0.6, cy + n[1] * half * 0.6), (p[0] + n[0] * half * 2.2, p[1] + n[1] * half * 2.2),
                   (p[0] - n[0] * half * 2.2, p[1] - n[1] * half * 2.2), (cx - n[0] * half * 0.6, cy - n[1] * half * 0.6)], fill='#FFE600')
    disc(d, cx, cy, H * SS * 0.20, '#FFE600')
    return im


def israel():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    d.rectangle([0, H * SS * 0.14, W * SS, H * SS * 0.26], fill='#0038B8')
    d.rectangle([0, H * SS * 0.74, W * SS, H * SS * 0.86], fill='#0038B8')
    cx, cy, r = W * SS / 2, H * SS / 2, H * SS * 0.21
    t = max(1, int(0.55 * SS))
    for turn in (0.0, math.pi):
        pts = [(cx + r * math.cos(turn - math.pi / 2 + i * 2 * math.pi / 3),
                cy + r * math.sin(turn - math.pi / 2 + i * 2 * math.pi / 3)) for i in range(3)]
        d.line(pts + [pts[0]], fill='#0038B8', width=t, joint='curve')
    return im


def morocco():
    im, d = canvas()
    fill_all(d, '#C1272D')
    cx, cy, r = W * SS / 2, H * SS / 2, H * SS * 0.26
    pts = []
    for i in range(10):
        rad = r if i % 2 == 0 else r * 0.382
        a = -math.pi / 2 + i * math.pi / 5
        pts.append((cx + rad * math.cos(a), cy + rad * math.sin(a)))
    d.line(pts + [pts[0]], fill='#006233', width=max(1, int(0.8 * SS)), joint='curve')
    return im


def algeria():
    base = Image.new('RGBA', (W * SS, H * SS), (0, 0, 0, 0))
    db = ImageDraw.Draw(base)
    db.rectangle([0, 0, W * SS // 2, H * SS], fill='#006233')
    db.rectangle([W * SS // 2, 0, W * SS, H * SS], fill='#FFFFFF')
    cx, cy, r = W * SS * 0.46, H * SS * 0.50, H * SS * 0.27
    moon = Image.new('RGBA', (W * SS, H * SS), (0, 0, 0, 0))
    ImageDraw.Draw(moon).ellipse([cx - r, cy - r, cx + r, cy + r], fill='#D21034')
    hole = Image.new('L', (W * SS, H * SS), 0)                      # the bite that makes it a crescent
    hx, hr = cx + r * 0.34, r * 0.80
    ImageDraw.Draw(hole).ellipse([hx - hr, cy - hr, hx + hr, cy + hr], fill=255)
    moon.putalpha(Image.composite(Image.new('L', (W * SS, H * SS), 0), moon.getchannel('A'), hole))
    base.alpha_composite(moon)
    star(ImageDraw.Draw(base), cx + r * 0.72, cy, H * SS * 0.145, '#D21034', turn=math.pi / 2)
    return base


def tunisia():
    im, d = canvas()
    fill_all(d, '#E70013')
    cx, cy, r = W * SS / 2, H * SS / 2, H * SS * 0.33
    disc(d, cx, cy, r, '#FFFFFF')
    crescent(d, cx + r * 0.10, cy, r * 0.62, '#E70013', '#FFFFFF')
    star(d, cx + r * 0.33, cy, r * 0.30, '#E70013', turn=math.pi / 2)
    return im


def nigeria():
    im, d = canvas()
    bands(d, ['#008751', '#FFFFFF', '#008751'], vertical=True)
    return im


def ghana():
    im, d = canvas()
    bands(d, ['#CE1126', '#FCD116', '#006B3F'])
    star(d, W * SS / 2, H * SS / 2, H * SS * 0.145, '#000000')
    return im


def chile():
    im, d = canvas()
    bands(d, ['#FFFFFF', '#D52B1E'])
    c = H * SS / 2
    d.rectangle([0, 0, c, c], fill='#0039A6')
    star(d, c / 2, c / 2, c * 0.30, '#FFFFFF')
    return im


def argentina():
    im, d = canvas()
    bands(d, ['#74ACDF', '#FFFFFF', '#74ACDF'])
    cx, cy, r = W * SS / 2, H * SS / 2, H * SS * 0.105
    for i in range(16):
        a = i * math.pi / 8
        d.line([(cx + r * 1.15 * math.cos(a), cy + r * 1.15 * math.sin(a)),
                (cx + r * 1.85 * math.cos(a), cy + r * 1.85 * math.sin(a))], fill='#F6B40E', width=max(1, int(0.5 * SS)))
    disc(d, cx, cy, r, '#F6B40E')
    return im


def colombia():
    im, d = canvas()
    fill_all(d, '#FCD116')
    d.rectangle([0, H * SS / 2, W * SS, H * SS * 3 // 4], fill='#003893')
    d.rectangle([0, H * SS * 3 // 4, W * SS, H * SS], fill='#CE1126')
    return im


def peru():
    im, d = canvas()
    bands(d, ['#D91023', '#FFFFFF', '#D91023'], vertical=True)
    return im


def venezuela():
    im, d = canvas()
    bands(d, ['#FFCC00', '#00247D', '#CF142B'])
    cx, cy, rad = W * SS / 2, H * SS * 0.185, H * SS * 0.345
    for i in range(8):                      # an arc of eight, bowing gently downward
        a = (i - 3.5) * 0.225
        star(d, cx + rad * math.sin(a), cy + rad * math.cos(a), H * SS * 0.038, '#FFFFFF')
    return im


def uruguay():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    for i in (1, 3, 5, 7):
        d.rectangle([0, H * SS * i // 9, W * SS, H * SS * (i + 1) // 9], fill='#0038A8')
    c = H * SS * 5 / 9
    d.rectangle([0, 0, c, c], fill='#FFFFFF')
    cx, cy, r = c / 2, c / 2, c * 0.17
    for i in range(16):
        a = i * math.pi / 8
        d.line([(cx + r * 1.2 * math.cos(a), cy + r * 1.2 * math.sin(a)),
                (cx + r * 2.0 * math.cos(a), cy + r * 2.0 * math.sin(a))], fill='#FCD116', width=max(1, int(0.45 * SS)))
    disc(d, cx, cy, r, '#FCD116')
    return im


def costa_rica():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    d.rectangle([0, 0, W * SS, H * SS // 6], fill='#002B7F')
    d.rectangle([0, H * SS * 5 // 6, W * SS, H * SS], fill='#002B7F')
    d.rectangle([0, H * SS * 2 // 6, W * SS, H * SS * 4 // 6], fill='#CE1126')
    return im


def jamaica():
    im, d = canvas()
    fill_all(d, '#009B3A')
    d.polygon([(0, 0), (W * SS, 0), (W * SS / 2, H * SS / 2)], fill='#000000')
    d.polygon([(0, H * SS), (W * SS, H * SS), (W * SS / 2, H * SS / 2)], fill='#000000')
    t = int(2.6 * SS)
    d.line([(0, 0), (W * SS, H * SS)], fill='#FED100', width=t)
    d.line([(W * SS, 0), (0, H * SS)], fill='#FED100', width=t)
    return im


def cuba():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    for i in (0, 2, 4):
        d.rectangle([0, H * SS * i // 5, W * SS, H * SS * (i + 1) // 5], fill='#002A8F')
    d.polygon([(0, 0), (W * SS * 0.42, H * SS / 2), (0, H * SS)], fill='#CF142B')
    star(d, W * SS * 0.12, H * SS / 2, H * SS * 0.15, '#FFFFFF')
    return im


def malaysia():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    for i in range(0, 14, 2):
        d.rectangle([0, H * SS * i // 14, W * SS, H * SS * (i + 1) // 14], fill='#CC0001')
    cw, ch = W * SS * 0.50, H * SS * 8 / 14
    d.rectangle([0, 0, cw, ch], fill='#010066')
    cx, cy, r = cw * 0.42, ch * 0.52, ch * 0.30
    crescent(d, cx, cy, r, '#FFCC00', '#010066')
    star(d, cw * 0.70, cy, ch * 0.21, '#FFCC00', points=14, inner=0.62)
    return im


def philippines():
    im, d = canvas()
    bands(d, ['#0038A8', '#CE1126'])
    d.polygon([(0, 0), (W * SS * 0.46, H * SS / 2), (0, H * SS)], fill='#FFFFFF')
    cx, cy = W * SS * 0.145, H * SS / 2
    r = H * SS * 0.085
    for i in range(8):
        a = i * math.pi / 4
        d.line([(cx + r * 1.2 * math.cos(a), cy + r * 1.2 * math.sin(a)),
                (cx + r * 2.1 * math.cos(a), cy + r * 2.1 * math.sin(a))], fill='#FCD116', width=max(1, int(0.5 * SS)))
    disc(d, cx, cy, r, '#FCD116')
    for x, y in ((0.045, 0.12), (0.045, 0.88), (0.385, 0.50)):
        star(d, W * SS * x, H * SS * y, H * SS * 0.075, '#FCD116')
    return im


def laos():
    im, d = canvas()
    fill_all(d, '#CE1126')
    d.rectangle([0, H * SS // 4, W * SS, H * SS * 3 // 4], fill='#002868')
    disc(d, W * SS / 2, H * SS / 2, H * SS * 0.18, '#FFFFFF')
    return im


def jordan():
    im, d = canvas()
    bands(d, ['#000000', '#FFFFFF', '#007A3D'])
    d.polygon([(0, 0), (W * SS * 0.44, H * SS / 2), (0, H * SS)], fill='#CE1126')
    star(d, W * SS * 0.13, H * SS / 2, H * SS * 0.105, '#FFFFFF', points=7, inner=0.50)
    return im


def syria():
    im, d = canvas()
    bands(d, ['#CE1126', '#FFFFFF', '#000000'])
    for x in (0.38, 0.62):
        star(d, W * SS * x, H * SS / 2, H * SS * 0.115, '#007A3D')
    return im


def kuwait():
    im, d = canvas()
    bands(d, ['#007A3D', '#FFFFFF', '#CE1126'])
    d.polygon([(0, 0), (W * SS * 0.30, H * SS / 3), (W * SS * 0.30, H * SS * 2 / 3), (0, H * SS)], fill='#000000')
    return im


def qatar():
    im, d = canvas()
    fill_all(d, '#8D1B3D')
    d.rectangle([0, 0, W * SS * 0.30, H * SS], fill='#FFFFFF')
    pts = [(W * SS * 0.30, 0)]
    for i in range(9):
        y = H * SS * i / 8
        pts.append((W * SS * (0.38 if i % 2 else 0.30), y))
    pts.append((W * SS * 0.30, H * SS))
    d.polygon(pts, fill='#FFFFFF')
    return im


def bahrain():
    im, d = canvas()
    fill_all(d, '#CE1126')
    pts = [(0, 0)]
    for i in range(11):
        y = H * SS * i / 10
        pts.append((W * SS * (0.30 if i % 2 else 0.22), y))
    pts.append((0, H * SS))
    d.polygon(pts, fill='#FFFFFF')
    return im


def yemen():
    im, d = canvas()
    bands(d, ['#CE1126', '#FFFFFF', '#000000'])
    return im


def azerbaijan():
    im, d = canvas()
    bands(d, ['#00B5E2', '#EF3340', '#00AF66'])
    cx, cy, r = W * SS / 2, H * SS / 2, H * SS * 0.145
    crescent(d, cx - r * 0.18, cy, r, '#FFFFFF', '#EF3340')
    star(d, cx + r * 0.52, cy, r * 0.52, '#FFFFFF', points=8, inner=0.60)
    return im


def armenia():
    im, d = canvas()
    bands(d, ['#D90012', '#0033A0', '#F2A800'])
    return im


def georgia():
    im, d = canvas()
    fill_all(d, '#FFFFFF')
    t = H * SS * 0.11
    cx, cy = W * SS / 2, H * SS / 2
    d.rectangle([cx - t, 0, cx + t, H * SS], fill='#FF0000')
    d.rectangle([0, cy - t, W * SS, cy + t], fill='#FF0000')
    for qx, qy in ((0.22, 0.25), (0.78, 0.25), (0.22, 0.75), (0.78, 0.75)):
        sx, sy, s = W * SS * qx, H * SS * qy, H * SS * 0.055
        d.rectangle([sx - s * 0.35, sy - s * 1.1, sx + s * 0.35, sy + s * 1.1], fill='#FF0000')
        d.rectangle([sx - s * 1.1, sy - s * 0.35, sx + s * 1.1, sy + s * 0.35], fill='#FF0000')
    return im


def north_korea():
    im, d = canvas()
    fill_all(d, '#024FA2')
    d.rectangle([0, H * SS * 0.17, W * SS, H * SS * 0.83], fill='#FFFFFF')
    d.rectangle([0, H * SS * 0.22, W * SS, H * SS * 0.78], fill='#ED1C27')
    cx, cy, r = W * SS * 0.33, H * SS / 2, H * SS * 0.20
    disc(d, cx, cy, r, '#FFFFFF')
    star(d, cx, cy, r * 0.82, '#ED1C27')
    return im


def honduras():
    im, d = canvas()
    bands(d, ['#0073CF', '#FFFFFF', '#0073CF'])
    for x, y in ((0.5, 0.5), (0.40, 0.42), (0.60, 0.42), (0.40, 0.58), (0.60, 0.58)):
        star(d, W * SS * x, H * SS * y, H * SS * 0.055, '#0073CF')
    return im


def trinidad_and_tobago():
    im, d = canvas()
    fill_all(d, '#DA1A35')
    t = int(7.0 * SS)
    d.line([(0, 0), (W * SS, H * SS)], fill='#FFFFFF', width=t)
    d.line([(0, 0), (W * SS, H * SS)], fill='#000000', width=int(4.4 * SS))
    return im


def bahamas():
    im, d = canvas()
    bands(d, ['#00778B', '#FFC72C', '#00778B'])
    d.polygon([(0, 0), (W * SS * 0.38, H * SS / 2), (0, H * SS)], fill='#000000')
    return im


def guyana():
    im, d = canvas()
    fill_all(d, '#009E49')
    d.polygon([(0, 0), (W * SS, H * SS / 2), (0, H * SS)], fill='#FFFFFF')
    d.polygon([(0, H * SS * 0.06), (W * SS * 0.94, H * SS / 2), (0, H * SS * 0.94)], fill='#FCD116')
    d.polygon([(0, 0), (W * SS * 0.46, H * SS / 2), (0, H * SS)], fill='#000000')
    d.polygon([(0, H * SS * 0.07), (W * SS * 0.40, H * SS / 2), (0, H * SS * 0.93)], fill='#CE1126')
    return im


def suriname():
    im, d = canvas()
    fill_all(d, '#377E3F')
    d.rectangle([0, H * SS * 0.20, W * SS, H * SS * 0.80], fill='#FFFFFF')
    d.rectangle([0, H * SS * 0.26, W * SS, H * SS * 0.74], fill='#B40A2D')
    star(d, W * SS / 2, H * SS / 2, H * SS * 0.185, '#ECC81D')
    return im


def papua_new_guinea():
    im, d = canvas()
    d.polygon([(0, 0), (W * SS, 0), (0, H * SS)], fill='#000000')
    d.polygon([(W * SS, 0), (W * SS, H * SS), (0, H * SS)], fill='#CE1126')
    for x, y, r in ((0.22, 0.52, 0.065), (0.30, 0.76, 0.065), (0.17, 0.80, 0.050), (0.26, 0.90, 0.040), (0.33, 0.62, 0.030)):
        star(d, W * SS * x, H * SS * y, H * SS * r, '#FFFFFF')
    return im


def globe():
    """Shown for a country whose flag isn't drawn here, and for one DDM's table doesn't recognise."""
    im, d = canvas()
    cx, cy, r = W * SS / 2, H * SS / 2, H * SS * 0.42
    t = max(1, int(0.8 * SS))
    disc(d, cx, cy, r, '#5B7A99')
    d.line([(cx - r, cy), (cx + r, cy)], fill='#DCE6F0', width=t)                       # the equator
    for f in (0.50, 0.85):                                                              # two lines of latitude
        dy = r * f
        rx = r * math.sqrt(max(0.0, 1 - f * f))
        d.line([(cx - rx, cy - dy), (cx + rx, cy - dy)], fill='#DCE6F0', width=t)
        d.line([(cx - rx, cy + dy), (cx + rx, cy + dy)], fill='#DCE6F0', width=t)
    d.line([(cx, cy - r), (cx, cy + r)], fill='#DCE6F0', width=t)                       # and three of longitude
    for fx in (0.45, 0.80):
        d.ellipse([cx - r * fx, cy - r, cx + r * fx, cy + r], outline='#DCE6F0', width=t)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline='#E8EEF4', width=t)
    return im


# Countries whose flag the language set already draws, under the language's file name.
FROM_LANGUAGES = {
    'gb': mf.united_kingdom, 'ae': mf.united_arab_emirates, 'bd': mf.bangladesh, 'es': mf.spain,
    'fr': mf.france, 'in': mf.india, 'id': mf.indonesia, 'br': mf.brazil, 'pk': mf.pakistan,
    'cn': mf.china, 'tw': mf.taiwan, 'de': mf.germany, 'ru': mf.russia, 'jp': mf.japan,
    'kr': mf.south_korea, 'it': mf.italy, 'tr': mf.turkey, 'vn': mf.vietnam, 'th': mf.thailand,
    'pl': mf.poland, 'nl': mf.netherlands,
}

FLAGS = {
    'us': united_states, 'ca': canada, 'au': australia, 'nz': new_zealand, 'za': south_africa,
    'sg': singapore, 'se': sweden, 'no': norway, 'fi': finland, 'dk': denmark, 'is': iceland,
    'ch': switzerland, 'at': austria, 'be': belgium, 'ie': ireland, 'gr': greece, 'cz': czechia,
    'hu': hungary, 'ro': romania, 'bg': bulgaria, 'ua': ukraine, 'lt': lithuania, 'lv': latvia,
    'ee': estonia, 'lu': luxembourg, 'mk': north_macedonia, 'il': israel, 'ma': morocco,
    'dz': algeria, 'tn': tunisia, 'ng': nigeria, 'gh': ghana, 'cl': chile, 'ar': argentina,
    'co': colombia, 'pe': peru, 've': venezuela, 'uy': uruguay, 'cr': costa_rica, 'jm': jamaica,
    'cu': cuba, 'my': malaysia, 'ph': philippines, 'la': laos, 'jo': jordan, 'sy': syria,
    'kw': kuwait, 'qa': qatar, 'bh': bahrain, 'ye': yemen, 'az': azerbaijan, 'am': armenia,
    'ge': georgia, 'kp': north_korea, 'hn': honduras, 'tt': trinidad_and_tobago, 'bs': bahamas,
    'gy': guyana, 'sr': suriname, 'pg': papua_new_guinea,
    'zz': globe,
}
FLAGS.update(FROM_LANGUAGES)


def main():
    os.makedirs(OUT, exist_ok=True)
    mf.OUT = OUT                     # make_flags.save writes where it is told
    for code, fn in sorted(FLAGS.items()):
        mf.save(code, fn())
    print(f'{len(FLAGS)} flags in res/cflags (including the globe shown for the rest)')


if __name__ == '__main__':
    main()
