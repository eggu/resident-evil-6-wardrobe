"""Stocking patterns drawn for RE6 (Wardrobe\\_stockings_lib): their tiles and patterns.ini sections, and height and gloss
maps with depth for some of RE5 Wardrobe's. Shapes are drawn seamless; the heights come from their outlines.

  uv run -q --with numpy,pillow,scipy python tools/re6_pattern_tiles.py data/Wardrobe/_stockings_lib

Runs again to the same result. Also takes out REMOVED. To tune a pattern's depth change its Relief and Shade in DRAWN or
RAISED: patterns.ini is part of the composed textures' cache name, the tiles alone are not.
"""

import shutil
import sys
import zlib
import struct
from math import cos, pi, radians, sin
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy.ndimage import distance_transform_edt as edt, gaussian_filter as gf
from scipy.spatial import cKDTree

sys.path.insert(0, str(Path(__file__).parent))
import re6_stocking_kit as K  # noqa: E402

N = 1024
S = 2048


class Tile:
    def __init__(s):
        s.im = Image.new('L', (S, S), 0)
        s.d = ImageDraw.Draw(s.im)

    def each(s, pts):
        p = np.asarray(pts, float) * S
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                q = p + [i * S, j * S]
                if q.max(0).min() > -200 and q.min(0).max() < S + 200:
                    yield [tuple(v) for v in q]

    def poly(s, pts, v=255):
        for q in s.each(pts):
            s.d.polygon(q, fill=v)

    def line(s, pts, w, v=255):
        for q in s.each(pts):
            s.d.line(q, fill=v, width=max(1, round(w * S)), joint='curve')
            r = w * S / 2
            for x, y in (q[0], q[-1]):
                s.d.ellipse((x - r, y - r, x + r, y + r), fill=v)

    def disc(s, c, r, v=255):
        s.poly([(c[0] + r * cos(t), c[1] + r * sin(t)) for t in np.linspace(0, 2 * pi, 48)], v)

    def ring(s, c, r, w, v=255):
        s.line([(c[0] + r * cos(t), c[1] + r * sin(t)) for t in np.linspace(0, 2 * pi, 90)], w, v)


def curve(p, closed=True, n=14):
    p = np.asarray(p, float)
    m = len(p)
    out = []
    for i in range(m if closed else m - 1):
        g = lambda k: p[k % m] if closed else p[min(max(k, 0), m - 1)]
        a, b, c, d = g(i - 1), g(i), g(i + 1), g(i + 2)
        for t in np.linspace(0, 1, n, endpoint=False):
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t**3))
    if not closed:
        out.append(p[-1])
    return np.array(out)


def place(p, c, size, deg, sx=1):
    a = radians(deg)
    p = np.asarray(p, float) * [sx, 1] * size
    return p @ np.array([[cos(a), sin(a)], [-sin(a), cos(a)]]) + c


def butterfly():
    t = Tile()
    U = curve([(0.03, -0.03), (0.16, -0.27), (0.36, -0.44), (0.52, -0.45), (0.50, -0.30), (0.42, -0.12), (0.30, 0.01), (0.12, 0.05)])
    L = curve([(0.03, 0.04), (0.20, 0.04), (0.35, 0.10), (0.37, 0.24), (0.27, 0.33), (0.23, 0.48), (0.17, 0.34), (0.08, 0.22)])
    B = curve([(0, -0.16), (0.022, -0.10), (0.026, 0.05), (0.015, 0.24), (0, 0.28), (-0.015, 0.24), (-0.026, 0.05), (-0.022, -0.10)])
    for c, z, a in (
        ((0.27, 0.24), 0.40, -22),
        ((0.76, 0.10), 0.20, 28),
        ((0.70, 0.62), 0.34, 20),
        ((0.22, 0.72), 0.22, -38),
        ((0.45, 0.93), 0.15, 12),
        ((0.97, 0.40), 0.15, -12),
    ):
        P = lambda p, sx=1: place(p, c, z, a, sx)
        for sx in (1, -1):
            t.poly(P(U, sx))
            t.poly(P(L, sx))
            for q in (
                [(0.07, -0.03), (0.24, -0.20), (0.43, -0.37)],
                [(0.08, 0), (0.26, -0.09), (0.42, -0.20)],
                [(0.08, 0.09), (0.20, 0.16), (0.27, 0.28)],
                [(0.10, 0.07), (0.24, 0.10), (0.33, 0.17)],
            ):
                t.line(P(curve(q, False), sx), 0.016 * z, 0)
            for q in ((0.455, -0.385), (0.445, -0.30), (0.41, -0.20)):
                t.disc(P([q], sx)[0], 0.016 * z, 0)
            t.line(P(curve([(0.01, -0.14), (0.05, -0.27), (0.13, -0.36)], False), sx), 0.013 * z)
        t.line(P(np.r_[B, B[:1]]), 0.018 * z, 0)
        t.poly(P(B))
    return t


def plum():
    t = Tile()
    # one bough climbs a tile's height and leans a full tile across: it goes on into the next repeat
    bough = curve(
        [(-0.18, 1.18), (0, 1), (0.14, 0.86), (0.24, 0.72), (0.42, 0.60), (0.52, 0.44), (0.70, 0.32), (0.82, 0.14), (1, 0), (1.14, -0.14)], False
    )
    for i in range(len(bough) - 1):
        t.line(bough[i : i + 2], 0.017 + 0.005 * sin(i * 0.9))
    for tw in (
        [(0.24, 0.72), (0.20, 0.56), (0.27, 0.42), (0.24, 0.28)],
        [(0.52, 0.44), (0.50, 0.30), (0.57, 0.17)],
        [(0.42, 0.60), (0.56, 0.64), (0.66, 0.75), (0.80, 0.78)],
        [(0.82, 0.14), (0.92, 0.22), (0.95, 0.36)],
    ):
        c = curve(tw, False)
        for i in range(len(c) - 1):
            t.line(c[i : i + 2], 0.012 * (1 - 0.65 * i / len(c)))

    def flower(c, r, a):
        for k in range(5):
            q = a + k * 72
            m = (c[0] + r * 0.56 * cos(radians(q)), c[1] + r * 0.56 * sin(radians(q)))
            t.disc(m, r * 0.50, 0)
        for k in range(5):
            q = a + k * 72
            m = (c[0] + r * 0.56 * cos(radians(q)), c[1] + r * 0.56 * sin(radians(q)))
            t.disc(m, r * 0.44)
        t.disc(c, r * 0.24, 0)
        t.disc(c, r * 0.10)
        for k in range(10):
            q = radians(a + k * 36)
            t.line([(c[0] + r * 0.2 * cos(q), c[1] + r * 0.2 * sin(q)), (c[0] + r * 0.52 * cos(q), c[1] + r * 0.52 * sin(q))], r * 0.045, 0)
            t.disc((c[0] + r * 0.55 * cos(q), c[1] + r * 0.55 * sin(q)), r * 0.06, 0)

    for f in (
        ((0.17, 0.83), 0.085, 10),
        ((0.40, 0.60), 0.105, 40),
        ((0.66, 0.35), 0.09, 0),
        ((0.90, 0.09), 0.10, 25),
        ((0.24, 0.40), 0.075, 60),
        ((0.71, 0.77), 0.08, 15),
        ((0.57, 0.16), 0.06, 33),
    ):
        flower(*f)
    for c, r in (
        ((0.24, 0.27), 0.024),
        ((0.80, 0.785), 0.024),
        ((0.95, 0.37), 0.026),
        ((0.50, 0.30), 0.02),
        ((0.20, 0.56), 0.02),
        ((0.86, 0.80), 0.015),
        ((0.21, 0.21), 0.016),
        ((0.56, 0.645), 0.02),
    ):
        t.disc(c, r)
    for c, z, a in (((0.60, 0.93), 0.05, 30), ((0.08, 0.15), 0.045, 70), ((0.90, 0.60), 0.045, -30)):
        t.poly(place(curve([(-0.5, 0), (-0.1, -0.3), (0.4, -0.2), (0.5, 0.0), (0.4, 0.2), (-0.1, 0.3)]), c, z, a))
    return t


def lattice():
    t = Tile()
    w = 0.022
    n = 2
    u = 1 / n
    for i in range(n):
        for j in range(n):
            x, y = i * u, j * u
            L = lambda *p: t.line([(x + a * u, y + b * u) for a, b in p], w)
            # a square window with a turned inner one, its corners held by key-shaped bars
            L((0, 0), (1, 0))
            L((0, 0), (0, 1))
            L((0.28, 0.28), (0.72, 0.28), (0.72, 0.72), (0.28, 0.72), (0.28, 0.28))
            for a in range(4):
                R = lambda p: [
                    (
                        (lambda q: (q[0] + 0.5, q[1] + 0.5))(
                            ((px - 0.5) * cos(a * pi / 2) - (py - 0.5) * sin(a * pi / 2), (px - 0.5) * sin(a * pi / 2) + (py - 0.5) * cos(a * pi / 2))
                        )
                    )
                    for px, py in p
                ]
                L(*R([(0.5, 0), (0.5, 0.28)]))
                L(*R([(0.14, 0.5), (0.14, 0.14), (0.36, 0.14)]))
            L((0.5, 0.40), (0.60, 0.5), (0.5, 0.60), (0.40, 0.5), (0.5, 0.40))
    return t


def chrysalid():
    rng = np.random.default_rng(6)
    pts = []
    while len(pts) < 34:
        p = rng.random(2)
        if all(np.hypot(*(((p - q + 0.5) % 1) - 0.5) * [1, 0.7]) > 0.105 for q in pts):
            pts.append(p)
    P = np.array(pts)
    A = np.concatenate([P + [i, j] for i in (-1, 0, 1) for j in (-1, 0, 1)])
    g = (np.arange(S) + 0.5) / S
    X, Y = np.meshgrid(g, g)
    per = lambda k, m, f: np.sin(2 * pi * (k * X + m * Y) + f)
    x = X + 0.010 * per(3, 2, 0.4) + 0.007 * per(-5, 4, 2) + 0.004 * per(9, -7, 1)
    y = Y + 0.010 * per(2, -3, 1.7) + 0.007 * per(4, 5, 0.3) + 0.004 * per(-8, 9, 2.2)
    st = np.array([1, 0.7])
    D, I = cKDTree(A * st).query(np.c_[x.ravel(), y.ravel()] * st, k=2)
    a, b = A[I[:, 0]] * st, A[I[:, 1]] * st
    q = np.c_[x.ravel(), y.ravel()] * st
    e = np.abs(((q - (a + b) / 2) * (b - a)).sum(1) / np.linalg.norm(b - a, axis=1)).reshape(S, S)
    w = 0.0065 + 0.0055 * (per(1, 1, 0.5) * per(2, -1, 1))
    crack = np.clip((w - e) * S / 2 + 0.5, 0, 1)
    # each plate darkens toward its edge, like a shell's rim
    rim = np.clip(1 - e / 0.030, 0, 1) ** 2 * 0.38
    t = Tile()
    t.im = Image.fromarray((np.maximum(crack, rim) * 255).astype(np.uint8))
    return t


def anchor():
    t = Tile()

    def one(c, z, a):
        P = lambda p: place(p, c, z, a)
        w = 0.085 * z
        t.ring(P([(0, -0.42)])[0], 0.085 * z, w * 0.62)
        t.line(P([(0, -0.32), (0, 0.42)]), w)
        t.line(P([(-0.20, -0.20), (0.20, -0.20)]), w)
        t.line(P([(0.40 * sin(q), 0.02 + 0.42 * cos(q)) for q in np.linspace(-1.35, 1.35, 30)]), w)
        for s in (1, -1):
            t.poly(P([(s * 0.52, 0.12), (s * 0.40, -0.10), (s * 0.26, 0.13)]))

    one((0.25, 0.25), 0.36, -12)
    one((0.75, 0.75), 0.36, 12)
    return t


def heart():
    q = np.linspace(0, 2 * pi, 80)
    return np.stack([16 * np.sin(q) ** 3, -(13 * np.cos(q) - 5 * np.cos(2 * q) - 2 * np.cos(3 * q) - np.cos(4 * q))], 1) / 33


def hearts():
    """Straight rows, a heart and a half apart."""
    t = Tile()
    for x in (0.25, 0.75):
        for y in (0.25, 0.75):
            t.poly(place(heart(), (x, y), 0.21, 0))
    return t


def strewn(*kinds):
    """Hearts strewn as the library's stars are, each clear of the others: (size, count, gap) per kind."""
    t, rng, put = Tile(), np.random.default_rng(11), []
    for size, count, gap in kinds:
        for _ in range(count):
            for _ in range(2000):
                c = rng.random(2)
                if all(np.hypot(*((c - o + 0.5) % 1 - 0.5)) > (size + z) / 2 + gap for o, z in put):
                    put.append((c, size))
                    t.poly(place(heart(), c, size, rng.uniform(-24, 24)))
                    break
    return t


def helix():
    t = Tile()
    A = 0.19
    f = lambda y, p: A * np.sin(2 * pi * y + p)
    # centred on the tile's side edge: turn 0.25, the outer side of the leg, with four repeats round it
    for k in range(12):
        y = (k + 0.5) / 12
        a, b = f(y, 0), f(y, pi)
        if abs(a - b) > 0.06:
            t.line([(a, y), (b, y)], 0.016)
            t.line([((a + b) / 2 - 0.008, y), ((a + b) / 2 + 0.008, y)], 0.022, 0)
    for half in (0, 1):
        for p in (0, pi) if half == 0 else (pi, 0):
            y = np.linspace(half * 0.5 - 0.0, half * 0.5 + 0.5, 120)
            # the strand in front crosses over the other one with a gap round it
            front = (half == 0) == (p == 0)
            if front:
                continue
            t.line(np.c_[f(y, p), y], 0.036)
        for p in (0, pi):
            y = np.linspace(half * 0.5, half * 0.5 + 0.5, 120)
            if (half == 0) == (p == 0):
                t.line(np.c_[f(y[14:-14], p), y[14:-14]], 0.062, 0)
                t.line(np.c_[f(y, p), y], 0.036)
    return t


def vine():
    t = Tile()
    s = np.linspace(-0.1, 1.1, 400)

    def stem(o, amp, ph, w):
        x = s + o + amp * np.sin(2 * pi * 2 * s + ph)
        y = 1 - s + amp * 0.8 * np.cos(2 * pi * 2 * s + ph)
        c = np.c_[x, y]
        t.line(c, w)
        d = np.gradient(c, axis=0)
        d /= np.linalg.norm(d, axis=1)[:, None]
        return c, d

    c, d = stem(0, 0.045, 0, 0.017)
    n = np.c_[-d[:, 1], d[:, 0]]
    for i, k in enumerate(range(14, 390, 17)):
        g = 1 if i % 2 else -1
        b = c[k]
        t.poly([b - d[k] * 0.015, b + d[k] * 0.013, b + n[k] * g * 0.043 + d[k] * 0.012])

    def leaf(b, z, a):
        p = curve([(0, 0), (0.25, -0.24), (0.62, -0.22), (1, 0), (0.62, 0.22), (0.25, 0.24)])
        q = place(p, b, z, a)
        t.poly(q)
        t.line(place([(0.05, 0), (0.85, 0)], b, z, a), 0.05 * z, 0)
        for u in (0.3, 0.5, 0.68):
            for g in (1, -1):
                t.line(place([(u, 0), (u + 0.13, g * 0.13)], b, z, a), 0.03 * z, 0)

    L = lambda v: int((v + 0.1) / 1.2 * 399)
    for v, g, z in ((0.06, 1, 0.12), (0.21, -1, 0.13), (0.38, 1, 0.11), (0.55, -1, 0.12), (0.70, 1, 0.13), (0.88, -1, 0.11)):
        k = L(v)
        a = np.degrees(np.arctan2(d[k][1], d[k][0])) + g * 62
        st = c[k] + 0.045 * np.array([cos(radians(a)), sin(radians(a))])
        t.line([c[k], st], 0.007)
        leaf(st, z, a + g * -14)
    for v, g, r in ((0.30, 1, 0.055), (0.80, -1, 0.050)):  # a tendril with a curl
        k = L(v)
        q = np.linspace(0, 1, 60)
        a0 = np.arctan2(d[k][1], d[k][0]) + g * 1.0
        th = a0 + g * q * 7.5
        rr = 0.012 * (1 - q * 0.75)
        t.line(np.vstack([c[k], c[k] + np.cumsum(np.c_[np.cos(th) * rr, np.sin(th) * rr], 0)]), 0.007)
    return t


def bio():
    t = Tile()
    g = (np.arange(S) + 0.5) / S
    X, Y = np.meshgrid(g, g)
    out = np.zeros((S, S), bool)
    for cx, cy, R, a0 in ((0.25, 0.25, 0.165, 0), (0.75, 0.75, 0.165, 0)):
        k = 26 / R
        x, y = (X - cx) * k, (Y - cy) * k
        r = np.hypot(x, y)
        big = np.zeros_like(out)
        cut = big.copy()
        inner = big.copy()
        slit = big.copy()
        for i in range(3):
            q = radians(a0 - 90 + i * 120)
            ux, uy = cos(q), sin(q)
            al, ac = x * ux + y * uy, np.abs(-x * uy + y * ux)
            m = lambda e, rad: np.hypot(x - e * ux, y - e * uy) < rad
            big |= m(11, 15)
            cut |= m(15, 10.5)
            inner |= m(15, 9.3)
            slit |= (al > 20) & (ac < 2.4) | (al > 0) & (ac < 0.6) & (r < 7)
        out |= (big & ~cut & ~slit & (r > 3)) | ((r > 10) & (r < 13.5) & inner)
    t.im = Image.fromarray((out * 255).astype(np.uint8))
    return t


def snow():
    t = Tile()
    n = 32
    M = np.zeros((n, n), bool)

    def put(cx, cy, test, R):
        for x in range(-R, R + 1):
            for y in range(-R, R + 1):
                a, b = max(abs(x), abs(y)), min(abs(x), abs(y))
                if test(a, b):
                    M[(cy + y) % n, (cx + x) % n] = True

    put(8, 8, lambda a, b: (1 <= b <= 3 and 1 <= a - b <= 3) or (a == 0) or (b == 0 and a in (5, 7)), 7)
    put(24, 24, lambda a, b: (1 <= b <= 3 and 1 <= a - b <= 3) or (a == 0) or (b == 0 and a in (5, 7)), 7)
    for c in ((24, 8), (8, 24)):
        put(*c, lambda a, b: (b == 0 and a <= 4) or (a == b and a <= 2) or (a == 4 and b == 0) or (a == 3 and b == 1), 4)
    for c in ((16, 0), (0, 16), (16, 16), (0, 0)):
        put(*c, lambda a, b: a + b <= 1, 1)
    u = 1 / n
    for j in range(n):
        for i in range(n):
            if M[j, i]:
                # one knit stitch: two slanted halves
                for g in (1, -1):
                    t.poly([((i + 0.5 + g * a) * u, (j + b) * u) for a, b in ((0.04, 0.42), (0.48, -0.02), (0.48, 0.54), (0.04, 1.0))])
    return t


def blob(rng, c, r, rough, n=14):
    a = np.linspace(0, 2 * pi, n, endpoint=False)
    q = r * (1 + rough * rng.uniform(-1, 1, n))
    return curve(np.c_[c[0] + q * np.cos(a), c[1] + q * np.sin(a)], n=8)


def blood():
    t = Tile()
    rng = np.random.default_rng(13)
    for c, r, drips in (
        ((0.27, 0.20), 0.085, ((-0.045, 0.20), (0.012, 0.34), (0.05, 0.13))),
        ((0.74, 0.52), 0.070, ((-0.03, 0.27), (0.025, 0.15))),
        ((0.40, 0.74), 0.045, ((0.005, 0.17),)),
        ((0.92, 0.10), 0.035, ((0, 0.13),)),
    ):
        t.poly(blob(rng, c, r, 0.20))
        for k in range(13):  # spray: long drops that point away from the splash
            a = rng.uniform(0, 2 * pi)
            d = r * rng.uniform(1.25, 2.5)
            z = r * rng.uniform(0.10, 0.26) * (1.5 - d / r / 3)
            q = c[0] + d * cos(a), c[1] + d * sin(a)
            t.poly(place(curve([(-1.6, 0), (-0.3, -0.5), (0.8, -0.45), (1.15, 0), (0.8, 0.45), (-0.3, 0.5)]), q, z, np.degrees(a)))
            if k % 3 == 0:
                t.line([(c[0] + r * 0.8 * cos(a), c[1] + r * 0.8 * sin(a)), q], z * 0.35)
        for x, l in drips:  # runs down the leg, with a drop at the end
            w = r * 0.16
            y0 = c[1] + r * 0.6
            e = (c[0] + x, y0 + l)
            t.poly(
                curve(
                    [
                        (e[0] - w * 1.8, y0),
                        (e[0] - w * 0.65, y0 + l * 0.25),
                        (e[0] - w * 0.5, e[1] - w * 2),
                        (e[0] - w * 1.05, e[1]),
                        (e[0], e[1] + w * 1.1),
                        (e[0] + w * 1.05, e[1]),
                        (e[0] + w * 0.5, e[1] - w * 2),
                        (e[0] + w * 0.65, y0 + l * 0.25),
                        (e[0] + w * 1.8, y0),
                    ]
                )
            )
    for _ in range(46):
        t.disc(rng.random(2), rng.uniform(0.002, 0.0075))
    return t


def herb():
    t = Tile()

    def sprig(c, z, a):
        P = lambda p: place(p, c, z, a)
        t.line(P(curve([(0, 0.62), (0.03, 0.35), (0, 0), (0, -0.25)], False)), 0.035 * z)
        O = curve([(0, 0), (0.13, -0.09), (0.21, -0.27), (0.17, -0.47), (0, -0.68), (-0.17, -0.47), (-0.21, -0.27), (-0.13, -0.09)])
        for b, r, s in (((0.01, 0.30), 64, 0.70), ((0.01, 0.30), -64, 0.70), ((0, 0.06), 52, 0.92), ((0, 0.06), -52, 0.92), ((0, -0.12), 0, 1.0)):
            L = lambda p: P(place(p, b, s, r))
            t.poly(L(O))
            t.line(L([(0, -0.05), (0, -0.58)]), 0.022 * z * s, 0)
            for v in (0.18, 0.30, 0.42):
                for g in (1, -1):
                    t.line(L([(0, -v), (g * (0.13 if v < 0.4 else 0.09), -v - 0.09)]), 0.014 * z * s, 0)

    sprig((0.25, 0.24), 0.27, -14)
    sprig((0.75, 0.74), 0.27, 16)
    sprig((0.76, 0.22), 0.15, 38)
    sprig((0.24, 0.76), 0.15, -40)
    for c, r in (((0.50, 0.03), 25), ((0.52, 0.49), -50), ((0.02, 0.50), 80)):
        t.poly(place(curve([(0, 0.5), (0.24, 0.1), (0.18, -0.25), (0, -0.5), (-0.18, -0.25), (-0.24, 0.1)]), c, 0.055, r))
    return t


def cloud():
    t = Tile()

    def spiral(c, r, g, a0, w, turns=1.25):
        q = np.linspace(0, 1, 90)
        th = a0 + g * q * 2 * pi * turns
        rr = r * (1 - 0.80 * q)
        t.line(np.c_[c[0] + rr * np.cos(th), c[1] + rr * np.sin(th)], w)

    def one(c, z, g):
        w = 0.082 * z
        X = lambda x, y: (c[0] + g * x * z, c[1] + y * z)
        for x, y, r, s in ((-0.30, 0.02, 0.20, 1), (0.04, -0.16, 0.27, 1), (0.37, 0.04, 0.18, -1)):
            spiral(X(x, y), r * z, s * g, (pi / 2 if s * g > 0 else pi / 2), w)
        # the base and its trailing wisps
        t.line(
            [X(a, b) for a, b in curve([(-0.78, 0.30), (-0.55, 0.23), (-0.30, 0.22), (0.04, 0.22), (0.37, 0.22), (0.60, 0.24), (0.88, 0.16)], False)],
            w,
        )
        t.line([X(a, b) for a, b in curve([(-0.34, 0.40), (-0.05, 0.37), (0.28, 0.39), (0.62, 0.44)], False)], w * 0.8)
        t.line([X(a, b) for a, b in curve([(0.04, 0.11), (0.04, 0.22)], False)], w)

    one((0.27, 0.25), 0.30, 1)
    one((0.77, 0.75), 0.30, -1)
    one((0.79, 0.25), 0.22, -1)
    one((0.27, 0.75), 0.22, 1)
    return t


def web():
    t = Tile()

    def one(c, R, n, rings, a0, rng, w=0.0062):
        A = [a0 + k * 2 * pi / n + rng.uniform(-0.10, 0.10) for k in range(n)]
        L = [R * rng.uniform(0.86, 1.08) for _ in A]
        P = lambda k, f: np.array([c[0] + L[k % n] * f * cos(A[k % n]), c[1] + L[k % n] * f * sin(A[k % n])])
        for k in range(n):
            t.line([c, P(k, 1.10)], w)
        for f in np.linspace(0.16, 1, rings) ** 1.1:
            for k in range(n):
                a, b = P(k, f), P(k + 1, f)
                m = (a + b) / 2
                m = m + (np.array(c) - m) * 0.17  # the threads sag to the middle
                s = np.linspace(0, 1, 12)[:, None]
                t.line((1 - s) ** 2 * a + 2 * s * (1 - s) * m + s * s * b, w * 0.8)

    rng = np.random.default_rng(4)
    one((0.27, 0.27), 0.27, 9, 6, 0.2, rng)
    one((0.76, 0.74), 0.25, 9, 6, 0.5, rng)
    one((0.78, 0.22), 0.16, 8, 4, 0.1, rng)
    one((0.25, 0.77), 0.17, 8, 4, 0.4, rng)
    c = (0.545, 0.47)
    t.line([(c[0], 0.30), c], 0.004)
    t.poly(place(curve([(0, -0.5), (0.34, -0.1), (0.3, 0.35), (0, 0.55), (-0.3, 0.35), (-0.34, -0.1)]), (c[0], c[1] + 0.018), 0.040, 0))
    t.disc((c[0], c[1] - 0.008), 0.010)
    for g in (1, -1):
        for a, b, e in ((-0.2, -0.030, -0.052), (0, -0.006, -0.020), (0.2, 0.014, 0.030), (0.4, 0.030, 0.060)):
            t.line([(c[0] + g * 0.006, c[1] + 0.004), (c[0] + g * 0.030, c[1] + b), (c[0] + g * 0.044, c[1] + e + 0.012)], 0.0045)
    return t


def skull():
    t = Tile()

    def one(c, z, a):
        P = lambda p, sx=1: place(p, c, z, a, sx)
        for g in (1, -1):  # crossed bones behind
            b = np.array([(-0.62, 0.62 * g), (0.62, -0.62 * g)]) * 0.92
            t.line(P(b), 0.085 * z)
            for e in b:
                u = np.array([e[1], -e[0]]) / np.hypot(*e)
                t.disc(P([e + u * 0.07])[0], 0.075 * z)
                t.disc(P([e - u * 0.07])[0], 0.075 * z)
        H = curve(
            [
                (0, -0.50),
                (0.27, -0.43),
                (0.41, -0.20),
                (0.39, 0.03),
                (0.27, 0.16),
                (0.23, 0.30),
                (0.22, 0.43),
                (0, 0.47),
                (-0.22, 0.43),
                (-0.23, 0.30),
                (-0.27, 0.16),
                (-0.39, 0.03),
                (-0.41, -0.20),
                (-0.27, -0.43),
            ]
        )
        t.poly(P(H * 1.13), 0)
        t.poly(P(H))
        for s in (1, -1):
            t.poly(P(curve([(0.07, -0.02), (0.14, -0.13), (0.27, -0.11), (0.30, 0.01), (0.20, 0.10), (0.09, 0.07)]), s), 0)
        t.poly(P([(0, 0.08), (0.055, 0.20), (0, 0.175), (-0.055, 0.20)]), 0)
        for x in (-0.12, -0.04, 0.04, 0.12):
            t.line(P([(x, 0.29), (x, 0.43)]), 0.022 * z, 0)
        t.line(P([(-0.17, 0.355), (0.17, 0.355)]), 0.018 * z, 0)

    one((0.25, 0.25), 0.30, -8)
    one((0.75, 0.75), 0.30, 8)
    for c in ((0.75, 0.25), (0.25, 0.75)):
        t.poly(place([(0, -0.5), (0.12, -0.12), (0.5, 0), (0.12, 0.12), (0, 0.5), (-0.12, 0.12), (-0.5, 0), (-0.12, -0.12)], c, 0.075, 0))
    return t


def circuit():
    t = Tile()
    rng = np.random.default_rng(21)
    n = 20
    used = np.zeros((n, n), bool)
    D = [(1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1), (0, -1), (1, -1)]

    def chip(x, y, w, h):
        for i in range(-1, w + 1):
            for j in range(-1, h + 1):
                used[(y + j) % n, (x + i) % n] = True
        q = lambda a, b: ((x + a) / n, (y + b) / n)
        t.line([q(0, 0), q(w - 1, 0), q(w - 1, h - 1), q(0, h - 1), q(0, 0)], 0.012)
        t.disc(q(0.55, 0.55), 0.009)
        for i in range(w):
            for yy, g in ((0, -1), (h - 1, 1)):
                t.line([q(i, yy), q(i, yy + g * 0.55)], 0.010)

    chip(3, 3, 4, 4)
    chip(12, 12, 5, 3)
    starts = [(x, y) for x in range(n) for y in range(n)]
    rng.shuffle(starts)
    for x, y in starts:  # traces: long straight runs with a 45 degree bend, a via at each end, never on a used node
        if used[y, x]:
            continue
        d = int(rng.choice([2, 6, 2, 6, 0, 4]))
        pts = [(x, y)]
        u = [(x, y)]
        turn = 0
        for k in range(int(rng.integers(5, 13))):
            e = D[(d + turn) % 8]
            q = (pts[-1][0] + e[0], pts[-1][1] + e[1])
            m = (q[0] % n, q[1] % n)
            if used[m[1], m[0]] or m in u:
                break
            if e[0] and e[1] and used[pts[-1][1] % n, m[0]] and used[m[1], pts[-1][0] % n]:
                break
            pts.append(q)
            u.append(m)
            if rng.random() < 0.28:
                turn = int(rng.choice([-1, 1])) if turn == 0 else 0
        if len(pts) < 4:
            continue
        for a, b in u:
            used[b, a] = True
        p = np.array(pts) / n
        t.line(p, 0.0095)
        for e in (p[0], p[-1]):
            t.disc(e, 0.0165)
            t.disc(e, 0.0075, 0)
    return t


def camo():
    t = Tile()
    g = np.arange(S) / S
    X, Y = np.meshgrid(g, g)

    def noise(seed, kx, ky):
        rng = np.random.default_rng(seed)
        z = np.zeros((S, S))
        for a in range(-kx, kx + 1):
            for b in range(0, ky + 1):
                k = np.hypot(a / kx, b / ky)
                if 0.25 < k <= 1:
                    z += rng.normal() * np.sin(2 * pi * (a * X + b * Y) + rng.uniform(0, 2 * pi)) * (1 - 0.55 * k)
        return z / z.std()

    a, b = noise(3, 4, 6), noise(8, 5, 7)
    sm = lambda z, c: np.clip((z - c) * S / 40 + 0.5, 0, 1)
    # two tones of the one pattern colour: solid patches and paler ones
    t.im = Image.fromarray((np.maximum(sm(a, 0.55), 0.46 * sm(b, 0.35)) * 255).astype(np.uint8))
    return t


def corset():
    """The lacing down the back: cords over and under each other, eyelets, stitched bands (opacity, heights, gloss)."""
    N = 4
    X0 = 0.118  # crossings per tile; eyelets at +-X0 of the tile's side edge
    g = (np.arange(S) + 0.5) / S
    X, Y = np.meshgrid((g + 0.5) % 1 - 0.5, g)
    st = lambda e, v, s=1.6 / S: np.clip((v - e) / s * 0.5 + 0.5, 0, 1)  # soft step, a texel wide
    A = np.zeros((S, S))
    H = np.zeros((S, S))
    G = np.zeros((S, S))
    # bands: padded strips with rolled edges, a groove beside each edge and stitches in it
    ax = np.abs(X)
    d = 0.046 - np.abs(ax - X0)
    on = st(0, d)
    pad = 0.30 * np.sqrt(np.clip(d / 0.010, 0, 1) * (2 - np.clip(d / 0.010, 0, 1)))
    seam = np.exp(-(((d - 0.0135) / 0.0040) ** 2))
    dash = (Y * 32) % 1 - 0.5
    stitch = np.clip(1 - (dash / 0.33) ** 2, 0, 1) ** 0.5 * np.clip(1 - ((d - 0.0135) / 0.0046) ** 2, 0, 1) ** 0.5
    pad = pad - 0.20 * seam + 0.38 * stitch * (np.abs(d - 0.0135) < 0.0046)
    A = np.maximum(A, on)
    H = np.where(on > 0.5, pad, 0)
    G = np.where(on > 0.5, 38, 0)
    # cords: two directions, over and under by turns; two-ply twist; they dive into the eyelets
    CW = 0.0185

    def cords(sign):
        h = np.zeros((S, S))
        a = np.zeros((S, S))
        near = np.full((S, S), 9.0)
        over = np.zeros((S, S))
        L = np.hypot(2 * X0, 1 / N)
        c, s = 2 * X0 / L, 1 / N / L
        for k in range(-1, N + 1):
            dx, dy = X * sign + X0, Y - k / N
            al, ac = dx * c + dy * s, -dx * s + dy * c
            m = (al > -0.004) & (al < L + 0.004)
            r = np.abs(ac) / CW
            prof = np.sqrt(np.clip(1 - r * r, 0, 1))
            tw = np.abs(np.sin(pi * (al / 0.040 + ac / 0.040))) ** 0.7
            lift = np.clip(np.minimum(al, L - al) / 0.040, 0, 1) ** 0.6  # down at the holes
            up = np.exp(-(((al - L / 2) / 0.034) ** 2))
            goes = 1 if (k % 2 == 0) == (sign > 0) else -1
            body = (0.34 + 0.26 * prof + 0.27 * tw * prof) * (0.35 + 0.65 * lift) + goes * (0.17 if goes > 0 else 0.20) * up * prof
            w = m & (r < 1.0)
            h = np.where(w, np.maximum(h, body), h)
            a = np.maximum(a, st(0, (1 - r) * CW) * m)
            near = np.minimum(near, np.where(m, np.abs(ac), 9))
            over = np.where(w, goes * up, over)
        return h, a, near, over

    h1, a1, n1, o1 = cords(1)
    h2, a2, n2, o2 = cords(-1)

    def lay(h, a, near, w=1.0):
        """a cord on what is there, with the dark crease of its contact beside it"""
        nonlocal A, H, G
        crease = np.clip(1 - (near - CW) / 0.007, 0, 1) * (near >= CW)
        H = H * (1 - 0.55 * crease * w)
        H = H * (1 - a) + h * a
        G = G * (1 - a) + 34 * a
        A = np.maximum(A, a)

    lay(h1, a1, n1)
    lay(np.where(True, h2, 0), a2, n2, 1.0)
    # where the first direction goes over: put it back on top round that crossing
    top = np.zeros((S, S))
    for k in range(-1, N + 1):
        if k % 2 == 0:
            yc = (k + 0.5) / N
            top = np.maximum(top, np.clip(1.35 - np.hypot(X, (Y - yc)) / 0.040, 0, 1) > 0)
    a = a1 * top
    crease = np.clip(1 - (n1 - CW) / 0.007, 0, 1) * (n1 >= CW) * top * (a2 > 0.5)
    H = H * (1 - 0.55 * crease)
    H = H * (1 - a) + h1 * a
    G = G * (1 - a) + 34 * a
    # eyelets: a rolled metal ring round a hole; the cords go into it
    for k in range(N + 1):
        r = np.hypot(ax - X0, Y - k / N)
        R, W = 0.0255, 0.0095
        dish = np.clip(1 - (r - R - W) / 0.006, 0, 1) * (r >= R + W)
        H *= 1 - 0.45 * dish
        q = np.clip(1 - ((r - R) / W) ** 2, 0, 1)
        a = st(0, W - np.abs(r - R))
        H = H * (1 - a) + (0.42 + 0.50 * np.sqrt(q)) * a
        G = G * (1 - a) + 255 * a
        hole = st(0, (R - W) - r)
        H = H * (1 - hole * 0.55)
        A = np.maximum(A, np.maximum(a, hole))
        G = np.where((r < R - W), G * 0.5, G)
    return A, np.clip(H, 0, 1), np.clip(G, 0, 255) / 255


wrap = lambda f, a: f(np.tile(a, (3, 3)))[N : 2 * N, N : 2 * N]
dist = lambda m: wrap(edt, m)
blur = lambda a, s: gf(a, s, mode='wrap')


def pillow(o, r):  # a rounded edge r texels wide, flat inside
    q = np.clip(dist(o > 0.5) / r, 0, 1)
    return np.sqrt(q * (2 - q))


def thread(ang, p, amt):  # satin stitch: fine ribs across the shape, whole repeats in the tile
    y, x = np.mgrid[0:N, 0:N] / N
    a, b = round(p * np.cos(np.radians(ang))), round(p * np.sin(np.radians(ang)))
    return amt * (0.5 + 0.5 * np.sin(2 * np.pi * (a * x + b * y)))


def chrys(o, h, u):
    d = dist(o < 0.62)
    q = np.clip(d * u / 1.0, 0, 1)
    return 0.12 + 0.88 * np.sqrt(q * (2 - q)), lambda H: np.where(o > 0.5, 0.55, 0.45)


def petals(o, h, u):
    d = dist(o > 0.5)
    H = 0.45 * np.sqrt(np.clip(d * u / 0.16, 0, 1))
    y, x = (np.mgrid[0:N, 0:N] + 0.5) / N
    for (cx, cy), r, a in (
        ((0.17, 0.83), 0.085, 10),
        ((0.40, 0.60), 0.105, 40),
        ((0.66, 0.35), 0.09, 0),
        ((0.90, 0.09), 0.10, 25),
        ((0.24, 0.40), 0.075, 60),
        ((0.71, 0.77), 0.08, 15),
        ((0.57, 0.16), 0.06, 33),
    ):
        for k in range(5):  # each petal a dome: creases where they meet
            t = np.radians(a + k * 72)
            px, py = cx + r * 0.56 * np.cos(t), cy + r * 0.56 * np.sin(t)
            q = np.hypot((x - px + 0.5) % 1 - 0.5, (y - py + 0.5) % 1 - 0.5) / (r * 0.46)
            H = np.maximum(H, np.where(q < 1, 0.45 + 0.5 * np.sqrt(np.clip(1 - q * q, 0, 1)), 0) * (o > 0.5))
        q = np.hypot((x - cx + 0.5) % 1 - 0.5, (y - cy + 0.5) % 1 - 0.5)
        H = np.where((q < r * 0.12) & (o > 0.5), 1, H)
    return H * (o > 0.02), lambda H: 0.42


def florals(o, h, u):
    b = blur((o > 0.5).astype(float), 14)
    flower = np.clip((b - 0.52) / 0.25, 0, 1)
    d = dist(o > 0.5)
    return (0.30 * np.sqrt(np.clip(d * u / 0.05, 0, 1)) + 0.70 * flower * np.sqrt(np.clip(d * u / 0.14, 0, 1))) * (
        o > 0.1
    ), lambda H: 0.18 + 0.25 * flower


def drops(o, h, u):
    d = dist(o > 0.5)
    return (0.35 + 0.65 * np.sqrt(np.clip(d * u / 0.45, 0, 1))) * np.sqrt(np.clip(d * u / 0.06, 0, 1)) * (o > 0.1), lambda H: 0.92


def knot(o, h, u):
    d = dist(o > 0.5)
    y, x = np.mgrid[0:N, 0:N] / N
    tw = np.abs(np.sin(np.pi * (24 * x + 24 * y)))
    return np.sqrt(np.clip(d * u / 0.22, 0, 1)) * (0.68 + 0.32 * tw) * (o > 0.1), lambda H: 0.12


P = lambda r, g, rib=None: lambda o, h, u: ((pillow(o, r / u) * (1 - (thread(*rib) if rib else 0))) * (o > 0.02), lambda H: g)


def solder(o, h, u):
    d = dist(o > 0.5)
    fat = blur((o > 0.5).astype(float), 7) > 0.42
    return np.sqrt(np.clip(d * u / 0.09, 0, 1)) * (0.6 + 0.4 * blur(fat.astype(float), 2)) * (o > 0.1), lambda H: np.where(
        blur(fat.astype(float), 2) > 0.4, 1, 0.75
    )


def flat(o, h, u):
    """The plain heights: the shape, a little soft."""
    big = Image.fromarray(np.tile((o * 255).astype(np.uint8), (3, 3))).filter(ImageFilter.GaussianBlur(3))
    return np.asarray(big, np.float32)[N : 2 * N, N : 2 * N] / 255 * 0.75, lambda H: 0.26


def silk_flow():
    # One wandering bundle of threads. The phase varies across the bundle
    # so the gaps open and close, without a break at the tile boundary.
    t = Tile()
    y = np.linspace(0, 1, 513)
    for i, width in enumerate((.011, .021, .039, .012, .016, .009)):
        phase = 2 * pi * y
        x = (.5 + (i - 2.5) * (.096 + .056 * np.sin(phase))
             + .19 * np.sin(phase + .7) + .052 * np.sin(2 * phase + i * .48))
        t.line(np.column_stack((x, y)), width, (146, 200, 244, 178, 221, 152)[i])
    return t


def tapered_veil():
    # Staggered, pointed sheer insets with a double embroidered edge.
    t = Tile()
    u = np.linspace(0, 1, 257)
    for x, y in ((.25, .25), (.75, .75)):
        yy = y + .77 * (u - .5)
        width = .211 * np.sin(pi * u) ** 1.25
        for sign in (-1, 1):
            outer = np.column_stack((x + sign * width, yy))
            inner = np.column_stack((x + sign * width * .54, yy))
            t.poly(np.vstack((outer, inner[::-1])), 93)
            t.line(outer, .016, 240)
            t.line(inner, .009, 182)
        for v in (y - .25, y + .25):
            t.poly([(x, v - .036), (x + .021, v), (x, v + .036), (x - .021, v)], 220)
    return t


# name: (outline, Around, Height, heights, Relief, Shade[, Path])
DRAWN = {
    'butterfly': (butterfly, 3, 12, P(0.24, 0.42, (65, 90, 0.14)), 0.16, 0.50),
    'plum blossom': (plum, 3, 14, petals, 0.18, 0.55),
    'chinese lattice': (lattice, 4, 9, flat, 0.03, 0.25),
    'chrysalid': (chrysalid, 3, 13, chrys, 0.30, 0.45),
    'sailor anchor': (anchor, 6, 6.5, flat, 0.03, 0.25),
    'hearts': (hearts, 7, 4.8, flat, 0.03, 0.25),  # RE5's, farther apart
    'hearts scattered': (lambda: strewn((0.125, 11, 0.125)), 4, 9, flat, 0.03, 0.25),
    'hearts mixed': (lambda: strewn((0.17, 4, 0.20), (0.105, 7, 0.085), (0.055, 12, 0.055)), 4, 9, flat, 0.03, 0.25),
    'double helix': (helix, 4, 13, P(0.18, 0.40), 0.17, 0.50, '0.25 0 1 0.12'),
    'thorn vine': (vine, 2, 17, P(0.20, 0.40), 0.20, 0.55),
    'biohazard': (bio, 5, 8, flat, 0.03, 0.25),
    'snowflake': (snow, 4, 10, flat, 0.03, 0.25),
    'blood splatter': (blood, 2, 20, drops, 0.14, 0.40),
    'herb leaf': (herb, 4, 10, flat, 0.03, 0.25),
    'auspicious cloud': (cloud, 3, 11, flat, 0.03, 0.25),
    'corset lace-up': (None, 3, 14, None, 0.24, 0.65, '0 0 1 0.09'),
    'spider web': (web, 3, 13, flat, 0.03, 0.25),
    'skull': (skull, 5, 8, P(0.20, 0.38), 0.15, 0.45),
    'circuit': (circuit, 3, 13, flat, 0.03, 0.25),
    'camo': (camo, 2, 18, flat, 0.03, 0.25),
    'silk flow': (silk_flow, 4, 22, P(0.12, 0.48), 0.08, 0.22),
    'tapered veil': (tapered_veil, 3, 24, P(0.17, 0.36), 0.14, 0.34),
}
# RE5's patterns with new heights: (heights, Relief, Shade)
RAISED = {
    'roses': (P(0.22, 0.40), 0.16, 0.45),
    'floral lace': (florals, 0.13, 0.25),
    'back seam': (P(0.25, 0.35), 0.18, 0.45),
    'crochet net': (knot, 0.18, 0.45),
}
# Depth, where the panel's Pattern depth starts when the pattern is chosen: 1 for a fabric's own structure (nets, lace, seams,
# lacing, crust), PRINT for every other pattern, a picture on the fabric.
FABRIC = ('back seam', 'chrysalid', 'corset lace-up', 'crochet net', 'fencenet', 'fishnet', 'fishnet fine', 'floral lace', 'hex micro net')
PRINT = '0.5'
# Stretch, where the panel's Stretch starts when the fabric is chosen: the looser the knit, the sheerer it pulls.
STRETCH = {'ultra sheer': 1.5, 'sheer': 1.5, 'pearl sheer': 1.3, 'oily nylon': 1.2, 'high gloss': 1.0, 'iridescent': 1.0, 'lurex sparkle': 1.0,
           'semi-opaque': 0.8, 'satin': 0.6, 'rib knit': 0.6, 'cable knit': 0.5, 'opaque': 0.5, 'wool knit': 0.4, 'velvet': 0.4, 'lame': 0.4,
           'latex': 0.3, 'woven': 0.2, 'herringbone': 0.2, 'leather': 0.1}
# Denier, where the panel's Denier starts, for the fabrics RE5's library gives none or one too sheer for the cloth.
DENIER = {'latex': 150, 'herringbone': 100, 'cable knit': 100, 'woven': 90, 'rib knit': 80, 'lurex sparkle': 40}
REMOVED = ('african', 'snakeskin', 'back seam with base', 'harlequin', 'fishnet whale')


def read_map(path):
    d = path.read_bytes()
    _, w, h = struct.unpack('<3I', d[:12])
    return np.frombuffer(zlib.decompress(d[12:]), np.uint8).reshape(h, w) / 255.0


def write_tile(folder, **maps):
    for kind, a in maps.items():
        img = Image.fromarray(np.clip(a * 255, 0, 255).astype(np.uint8)).resize((N, N), Image.LANCZOS)
        for n in (2**i for i in range(3, 11)):
            K.write_map(folder / f'{kind}_{n}.z', np.asarray(img.resize((n, n), Image.LANCZOS)))


def heights(shape, o, h, u):
    H, gloss = shape(o, h, u)
    H = blur(H, 1.0) if shape is not flat else H
    return H, np.broadcast_to(gloss(H), H.shape)


# Width and height in stitches, repeats around the leg, and vertical pitch in model units.
# Staggered designs include both row phases so the edges of the tile meet.
WINTER = {
    'fair isle': (32, 32, 3, 15),
    'alpine peaks': (32, 32, 3, 15),
    'pine forest': (32, 48, 3, 22.5),
    'nordic yoke': (36, 32, 3, 13.5),
    'snow stitch': (24, 24, 4, 11.25),
}


def winter_stitch(name, i, j):
    a = abs(i % 16 - 8)
    if name == 'fair isle':
        b = abs(j - 16)
        return (b in (10, 14) or (b == 12 and i % 2 == 0) or a + b in (7, 8)
                or (a + b <= 4 and (a == b or a * b == 0)) or (a < 2 and b == 5))
    if name == 'alpine peaks':
        return (j in (4, 26, 28) or (j in (1, 2) and i % 4 < 2) or 0 <= j - 8 - a <= 2
                or 0 <= j - 15 - a <= 1 or (j in (8, 11) and a == 6))
    if name == 'pine forest':
        a, t = abs((i + 8 * (j // 24)) % 16 - 8), j % 24
        return (any(0 <= t - z <= m and a <= t - z for z, m in ((4, 3), (7, 4), (10, 5)))
                or (a == 0 and t in (16, 17)) or (t in (1, 7, 13, 20) and a == 7))
    if name == 'nordic yoke':
        a = abs(i % 12 - 6)
        return (j in (1, 3, 29) or 5 + a <= j <= 8 + a or a <= min((j - 9) * .55, (23 - j) * .6)
                or 23 - a <= j <= 25 - a or (j == 27 and a % 3 == 0))
    if name == 'snow stitch':
        a, t = abs((i + 4 * (j // 12)) % 8 - 4), j % 12
        return (t == 4 and a == 1) or (t == 5 and a < 2) or (t == 6 and a == 0)
    raise ValueError(name)


def write_winter(lib, c):
    for name, (cols, rows, around, repeat) in WINTER.items():
        mask = np.array([[winter_stitch(name, i, j) for i in range(cols)] for j in range(rows)], np.float32)
        grid = (np.arange(N, dtype=np.float32) + .5) / N
        x, y = grid[None, :] * cols, grid[:, None] * rows
        stitch = mask[y.astype(int), x.astype(int)]
        # Two yarn ridges meet near the bottom of the cell. Only the contrast yarn
        # adds relief; the ground and its surface remain the selected fabric's.
        v = y % 1
        dist = np.abs(np.abs(x % 1 - .5) - (.41 - .34 * v))
        yarn = np.exp(-((dist / .19) ** 2)) * (.68 + .32 * np.sin(pi * v))
        opacity = blur(stitch * (.55 + .45 * yarn), .85)
        height = blur(stitch * (.16 + .84 * yarn), 1.1)
        tile = name.replace(' ', '-') + '@motif'
        write_tile(lib / 'tiles' / tile, opacity=opacity, height=height, gloss=.12 + .15 * height)
        c[name] = dict(Kind='pattern', Tile=tile, Around=str(around), Height=str(repeat),
                       Shade='0.22', Relief='0.13', Depth='1')


def main():
    lib, c = K.library(sys.argv[1])
    for name in REMOVED:
        if c.has_section(name):
            tile = c[name]['Tile']
            c.remove_section(name)
            if all(c[s].get('Tile') != tile for s in c.sections()):
                shutil.rmtree(lib / 'tiles' / tile)
    for name, (outline, around, height, shape, relief, shade, *path) in DRAWN.items():
        tile = name.replace(' ', '-') + '@motif'
        if outline is None:
            o, H, G = corset()
        else:
            o = np.asarray(outline().im.resize((N, N), Image.LANCZOS)) / 255.0
            H, G = heights(shape, o, None, height / N)
        write_tile(lib / 'tiles' / tile, opacity=o, height=H, gloss=G)
        c[name] = {
            'Kind': 'pattern',
            'Tile': tile,
            'Around': str(around),
            'Height': str(float(height)),
            'Shade': str(shade),
            'Relief': str(relief),
            **({'Path': path[0]} if path else {}),
        }
    for name, (shape, relief, shade) in RAISED.items():
        folder = lib / 'tiles' / c[name]['Tile']
        o, h = read_map(folder / 'opacity_1024.z'), read_map(folder / 'height_1024.z')
        H, G = heights(shape, o, h, float(c[name]['Height']) / N)
        write_tile(folder, height=H, gloss=G)
        c[name].update(Relief=str(relief), Shade=str(shade))
    for name in c.sections():
        if c[name].get('Kind') == 'pattern' and name not in FABRIC:
            c[name]['Depth'] = PRINT
    for name, denier in DENIER.items():
        c[name]['Denier'] = str(denier)
    for name, stretch in STRETCH.items():
        c[name]['Stretch'] = str(stretch)
    write_winter(lib, c)
    K.save_library(lib, c)
    print(len([s for s in c.sections() if c[s].get('Kind') == 'pattern']), 'patterns')


if __name__ == '__main__':
    main()
