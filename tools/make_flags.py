#!/usr/bin/env python3
"""Draw the small flag shown beside each language in Options -> General, into res/flags/<code>.png.

Drawn rather than fetched, so the repository carries no third-party artwork. They are 48x32 with a hairline
border; Windows scales them down to whatever the screen's DPI asks for.

A language spoken in many countries gets the flag most people expect to stand for it. Arabic uses the United
Arab Emirates, whose flag is plain bands: the flags that carry scripture are not something to approximate with
rectangles.
"""
import math
import os

from PIL import Image, ImageDraw

W, H = 48, 32
SS = 8                      # drawn this many times larger, then shrunk: smooth edges
OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'res', 'flags')


def canvas():
    im = Image.new('RGBA', (W * SS, H * SS), (0, 0, 0, 0))
    return im, ImageDraw.Draw(im)


def bands(d, colors, vertical=False):
    n = len(colors)
    for i, c in enumerate(colors):
        if vertical:
            d.rectangle([W * SS * i // n, 0, W * SS * (i + 1) // n, H * SS], fill=c)
        else:
            d.rectangle([0, H * SS * i // n, W * SS, H * SS * (i + 1) // n], fill=c)


def star(d, cx, cy, r, fill, turn=0.0, points=5, inner=0.382):
    pts = []
    for i in range(points * 2):
        rad = r if i % 2 == 0 else r * inner
        a = turn - math.pi / 2 + i * math.pi / points
        pts.append((cx + rad * math.cos(a), cy + rad * math.sin(a)))
    d.polygon(pts, fill=fill)


def save(name, im):
    im = im.resize((W, H), Image.LANCZOS)
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, W - 1, H - 1], outline=(0, 0, 0, 46))     # a hairline, so a white flag still has an edge
    im.save(os.path.join(OUT, name + '.png'))


def united_kingdom():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#012169')
    for a, b in (((0, 0), (W * SS, H * SS)), ((W * SS, 0), (0, H * SS))):
        d.line([a, b], fill='#FFFFFF', width=int(6.5 * SS))
    d.line([(0, 0), (W * SS, H * SS)], fill='#C8102E', width=int(3 * SS))
    d.line([(W * SS, 0), (0, H * SS)], fill='#C8102E', width=int(3 * SS))
    d.rectangle([0, H * SS * 5 // 13, W * SS, H * SS * 8 // 13], fill='#FFFFFF')
    d.rectangle([W * SS * 5 // 13, 0, W * SS * 8 // 13, H * SS], fill='#FFFFFF')
    d.rectangle([0, H * SS * 6 // 13, W * SS, H * SS * 7 // 13], fill='#C8102E')
    d.rectangle([W * SS * 6 // 13, 0, W * SS * 7 // 13, H * SS], fill='#C8102E')
    return im


def united_arab_emirates():
    im, d = canvas()
    bands(d, ['#00843D', '#FFFFFF', '#000000'])
    d.rectangle([0, 0, W * SS // 4, H * SS], fill='#CE1126')
    return im


def bangladesh():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#006A4E')
    r = H * SS * 0.30
    cx, cy = W * SS * 0.45, H * SS / 2
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill='#F42A41')
    return im


def spain():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#AA151B')
    d.rectangle([0, H * SS // 4, W * SS, H * SS * 3 // 4], fill='#F1BF00')
    return im


def france():
    im, d = canvas()
    bands(d, ['#002395', '#FFFFFF', '#ED2939'], vertical=True)
    return im


def india():
    im, d = canvas()
    bands(d, ['#FF9933', '#FFFFFF', '#138808'])
    cx, cy, r = W * SS / 2, H * SS / 2, H * SS * 0.135
    d.ellipse([cx - r, cy - r, cx + r, cy + r], outline='#000080', width=int(0.9 * SS))
    for i in range(24):
        a = i * math.pi / 12
        d.line([(cx, cy), (cx + r * math.cos(a), cy + r * math.sin(a))], fill='#000080', width=max(1, int(0.35 * SS)))
    return im


def indonesia():
    im, d = canvas()
    bands(d, ['#CE1126', '#FFFFFF'])
    return im


def brazil():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#009739')
    cx, cy = W * SS / 2, H * SS / 2
    dx, dy = W * SS * 0.42, H * SS * 0.40
    d.polygon([(cx, cy - dy), (cx + dx, cy), (cx, cy + dy), (cx - dx, cy)], fill='#FEDD00')
    r = H * SS * 0.23
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill='#012169')
    return im


def pakistan():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#01411C')
    d.rectangle([0, 0, W * SS // 4, H * SS], fill='#FFFFFF')
    cx, cy, r = W * SS * 0.60, H * SS * 0.50, H * SS * 0.26
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill='#FFFFFF')
    o = r * 0.30
    d.ellipse([cx - r + o, cy - r + o * 0.2, cx + r + o, cy + r + o * 0.2], fill='#01411C')
    star(d, W * SS * 0.76, H * SS * 0.33, H * SS * 0.13, '#FFFFFF', turn=0.35)
    return im


def china():
    # the official grid is 30 wide by 20 tall: big star at (5, 5) r 3, small ones at
    # (10, 2) (12, 4) (12, 7) (10, 9) r 1, each with a point aimed at the big star
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#EE1C25')
    ux, uy = W * SS / 30.0, H * SS / 20.0
    bx, by = 5 * ux, 5 * uy
    star(d, bx, by, 3 * uy, '#FFDE00')
    for gx, gy in ((10, 2), (12, 4), (12, 7), (10, 9)):
        cx, cy = gx * ux, gy * uy
        star(d, cx, cy, 1.15 * uy, '#FFDE00', turn=math.atan2(by - cy, bx - cx) + math.pi / 2)
    return im


def taiwan():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#FE0000')
    d.rectangle([0, 0, W * SS / 2, H * SS / 2], fill='#000095')
    cx, cy = W * SS * 0.25, H * SS * 0.25
    r = H * SS * 0.20
    star(d, cx, cy, r, '#FFFFFF', points=12, inner=0.60)   # the white sun: twelve rays
    d.ellipse([cx - r * 0.42, cy - r * 0.42, cx + r * 0.42, cy + r * 0.42], fill='#000095')
    d.ellipse([cx - r * 0.34, cy - r * 0.34, cx + r * 0.34, cy + r * 0.34], fill='#FFFFFF')
    return im


def germany():
    im, d = canvas()
    bands(d, ['#000000', '#DD0000', '#FFCE00'])
    return im


def russia():
    im, d = canvas()
    bands(d, ['#FFFFFF', '#0039A6', '#D52B1E'])
    return im


def japan():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#FFFFFF')
    r = H * SS * 0.30                     # the disc is 3/5 of the height
    cx, cy = W * SS / 2, H * SS / 2
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill='#BC002D')
    return im


def south_korea():
    # the taegeuk, then the four trigrams in the corners
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#FFFFFF')
    cx, cy = W * SS / 2, H * SS / 2
    r = H * SS * 0.24
    tilt = -33.69                         # the circle is tilted, as on the real flag
    a = math.radians(tilt)
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill='#0047A0')                 # blue below
    d.pieslice([cx - r, cy - r, cx + r, cy + r], 180 + tilt, 360 + tilt, fill='#CD2E3A')   # red above
    hx, hy = r / 2 * math.cos(a), r / 2 * math.sin(a)   # the two half-circles that make the S
    d.ellipse([cx - hx - r / 2, cy - hy - r / 2, cx - hx + r / 2, cy - hy + r / 2], fill='#CD2E3A')
    d.ellipse([cx + hx - r / 2, cy + hy - r / 2, cx + hx + r / 2, cy + hy + r / 2], fill='#0047A0')
    # the four trigrams. Screen y grows downward, so -135 is the top left corner: heaven there (three whole
    # bars), earth opposite it (three split), water top right, fire bottom left.
    bar_l, bar_w, gap = r * 1.5, r * 0.22, r * 0.34
    for ang, broken in ((-135, (0, 0, 0)), (-45, (1, 0, 1)), (135, (0, 1, 0)), (45, (1, 1, 1))):
        t = math.radians(ang)
        ox, oy = cx + r * 2.15 * math.cos(t), cy + r * 2.15 * math.sin(t)
        px, py = math.cos(t + math.pi / 2), math.sin(t + math.pi / 2)   # along the bar
        qx, qy = math.cos(t), math.sin(t)                               # across the bars
        for i, split in enumerate(broken):
            bx, by = ox + qx * gap * (i - 1), oy + qy * gap * (i - 1)
            pieces = ((-0.5, -0.09), (0.09, 0.5)) if split else ((-0.5, 0.5),)
            for s0, s1 in pieces:
                d.polygon([(bx + px * bar_l * s0 - qx * bar_w / 2, by + py * bar_l * s0 - qy * bar_w / 2),
                           (bx + px * bar_l * s1 - qx * bar_w / 2, by + py * bar_l * s1 - qy * bar_w / 2),
                           (bx + px * bar_l * s1 + qx * bar_w / 2, by + py * bar_l * s1 + qy * bar_w / 2),
                           (bx + px * bar_l * s0 + qx * bar_w / 2, by + py * bar_l * s0 + qy * bar_w / 2)],
                          fill='#000000')
    return im


def italy():
    im, d = canvas()
    bands(d, ['#008C45', '#F4F5F0', '#CD212A'], vertical=True)
    return im


def turkey():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#E30A17')
    cx, cy, r = W * SS * 0.36, H * SS * 0.50, H * SS * 0.25
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill='#FFFFFF')
    o, r2 = r * 0.30, r * 0.80
    d.ellipse([cx + o - r2, cy - r2, cx + o + r2, cy + r2], fill='#E30A17')
    star(d, W * SS * 0.56, H * SS * 0.50, H * SS * 0.13, '#FFFFFF', turn=math.pi / 2)
    return im


def vietnam():
    im, d = canvas()
    d.rectangle([0, 0, W * SS, H * SS], fill='#DA251D')
    star(d, W * SS / 2, H * SS / 2, H * SS * 0.30, '#FFFF00')
    return im


def thailand():
    im, d = canvas()
    for i, (c, a, b) in enumerate([('#A51931', 0, 1), ('#F4F5F8', 1, 2), ('#2D2A4A', 2, 4),
                                   ('#F4F5F8', 4, 5), ('#A51931', 5, 6)]):
        d.rectangle([0, H * SS * a // 6, W * SS, H * SS * b // 6], fill=c)
    return im


def poland():
    im, d = canvas()
    bands(d, ['#FFFFFF', '#DC143C'])
    return im


def netherlands():
    im, d = canvas()
    bands(d, ['#AE1C28', '#FFFFFF', '#21468B'])
    return im


FLAGS = {
    'en': united_kingdom, 'ar': united_arab_emirates, 'bn': bangladesh, 'es': spain,
    'fr': france, 'hi': india, 'id': indonesia, 'pt-BR': brazil, 'ur': pakistan,
    'zh-Hans': china, 'zh-Hant': taiwan,
    'de': germany, 'ru': russia, 'ja': japan, 'ko': south_korea, 'it': italy,
    'tr': turkey, 'vi': vietnam, 'th': thailand, 'pl': poland, 'nl': netherlands,
}

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for code, fn in FLAGS.items():
        save(code, fn())
    print('%d flags in %s' % (len(FLAGS), OUT))
