#!/usr/bin/env python3
"""
make_faces.py — full-screen amp faces for the PLAY screen.

One face per built-in picture (app/src/lib/builtinIcons.ts, same numbers): the
7 amp styles, the cabinet, the four pedals, the preamp rack, the orange
British head, the black-panel British head and the standard amp, which
recalls none of the others and also stands in for models without a picture. Each face is
the fixed 320x240 background of PLAY: tolex or enclosure, grille cloth, panel,
name plate (with room for the IN/OUT bars), the knob bodies and the recessed value windows with their shadows and highlights.
It is drawn at 2x with numpy, reduced to 320x240, quantized to 256 colours and
stored as one raw-deflate stream of palette indices (about 35 KB a face, about
515 KB for the 16), with an RGB565 palette and the luminance of each palette entry.
The firmware inflates the faces its library uses into SDRAM at boot and draws
on top only what changes: knob pointers, texts, IN/OUT bars, the A|B pill, the LED.
In bypass it draws the same indices in 16 greys (luminance, ordered dither), so
the grey faces cost no flash.

The layout constants below must match model_faces.h.

Needs numpy, scipy and Pillow:

  python3 tools/make_faces.py             # writes model_faces.cpp
  python3 tools/make_faces.py --png DIR   # also saves the 320x240 backgrounds
  python3 tools/make_faces.py --app       # also writes app/public/faces/<num>.png
"""

import argparse
import math
import os
import zlib

import numpy as np
from PIL import Image, ImageDraw
from scipy.ndimage import gaussian_filter, distance_transform_edt

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'model_faces.cpp')
APP_DIR = os.path.join(ROOT, 'app', 'public', 'faces')

W, H_ = 320, 240
S = 2  # drawn at 2x
WW, HH = W * S, H_ * S
yy, xx = np.mgrid[0:HH, 0:WW].astype(np.float32)
LIGHT = np.array([-0.45, -0.65, 1.0], np.float32)
LIGHT /= np.linalg.norm(LIGHT)

# Layout, as in model_faces.h (kFaceKnobX, kFaceKnobY, kFaceKnobR).
KX = [53, 160, 267]
KY = 172
KR = 25
# Manopole a punta: piu' grandi, come sugli ampli veri (kPointedKnobY/R in model_faces.h).
PKY, PKR = 176, 33
VAL_Y = 210  # finestrelle dei valori (ui.cpp RenderFace)

# ------------------------------------------------------------------ helpers (2x float)
def rng(seed):
    return np.random.default_rng(seed)


def noise(seed, sigma):
    n = gaussian_filter(rng(seed).standard_normal((HH, WW)).astype(np.float32), sigma)
    return n / (n.std() + 1e-6)


def mask_rr(box, r):
    m = Image.new('L', (WW, HH), 0)
    ImageDraw.Draw(m).rounded_rectangle([v * S for v in box], r * S, fill=255)
    return np.asarray(m, np.float32) / 255


def shade(h, k):
    gy, gx = np.gradient(h)
    nx, ny, nz = -gx * k, -gy * k, np.ones_like(h)
    n = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.clip((nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2]) / n, 0, 1)


def bevel(m, width):
    d = distance_transform_edt(m > 0.5)
    t = np.clip(d / (width * S), 0, 1)
    return t * t * (3 - 2 * t)


def put(img, m, col):
    m = m[..., None]
    img[:] = img * (1 - m) + col * m


def inner_shadow(m, width, amt):
    d = distance_transform_edt(m > 0.5)
    return 1 - amt * np.exp(-d / (width * S))


def vignette(cx, cy, rad, amt):
    d = np.sqrt((xx - cx * S) ** 2 + (yy - cy * S) ** 2) / (rad * S)
    return 1 - amt * np.clip(d, 0, 1.4) ** 2


def rgb(c):
    return np.array(c, np.float32)


def tolex(seed, base):
    h = noise(seed, 0.9) * 0.5 + noise(seed + 1, 2.2) * 1.2
    sh = shade(h, 1.6)
    if sum(base) > 400:  # tolex chiaro (blonde): grana piu' fine e meno contrasto
        sh = shade(noise(seed, 0.7) * 0.6, 1.0)
        return rgb(base)[None, None] * (0.72 + 0.32 * sh)[..., None]
    return rgb(base)[None, None] * (0.45 + 1.0 * sh)[..., None]



# ------------------------------------------------------------------ textures
def silver_cloth(seed):
    p = 4.0
    hx_ = np.sin(np.pi * (xx % p) / p)
    hy_ = np.sin(np.pi * (yy % p) / p)
    over = ((xx // p + yy // p) % 2) == 0
    h = np.where(over, hx_, hy_)
    sh = shade(h, 1.2)
    col = rgb((188, 192, 198))[None, None] * (0.62 + 0.5 * sh)[..., None]
    # Quadretti: fili scuri nei due versi, come la tela argento del Deluxe Reverb.
    dark = ((xx // p) % 5 == 2) | ((yy // p) % 4 == 2)
    col = np.where(dark[..., None], col * rgb((0.36, 0.39, 0.50))[None, None], col)
    spark = rng(seed).random((HH, WW)) < 0.004
    col = np.where(spark[..., None], np.minimum(col * 1.45, 255), col)
    col *= (1 + 0.035 * noise(seed + 2, 20))[..., None]
    return col


def brushed(seed, top, bot):
    st = gaussian_filter(rng(seed).standard_normal((HH, WW)).astype(np.float32), (0.35, 30))
    st /= st.std() + 1e-6
    g = (yy / HH)[..., None]
    base = rgb(top)[None, None] * (1 - g) + rgb(bot)[None, None] * g
    return base * (1 + 0.06 * st)[..., None]


def screw(img, x, y, r=4.0):
    d = np.sqrt((xx - x * S) ** 2 + (yy - y * S) ** 2)
    m = np.clip(r * S - d + 0.5, 0, 1)
    h = np.sqrt(np.clip(1 - (d / (r * S)) ** 2, 0, 1))
    sh = shade(h * 6, 1.0)
    col = rgb((150, 152, 150))[None, None] * (0.4 + 0.9 * sh)[..., None]
    put(img, m, col)
    slot = (np.abs(yy - y * S) < 0.8 * S) & (d < (r - 1) * S)
    put(img, slot.astype(np.float32), rgb((55, 56, 55)))


def drop_shadow(img, m, dx, dy, sigma, amt):
    sm = gaussian_filter(np.roll(np.roll(m, int(dy * S), 0), int(dx * S), 1), sigma * S)
    img *= (1 - amt * sm)[..., None]


# ------------------------------------------------------------------ altre texture
def weave(seed, col, c=12.0, contrast=1.0):
    t = c / 3
    cx, cy = xx % c, yy % c
    ix = ((xx // c + yy // c) % 2) == 0
    sH = np.sin(np.pi * (cy % t) / t) * (0.55 + 0.45 * np.sin(np.pi * cx / c))
    sV = np.sin(np.pi * (cx % t) / t) * (0.55 + 0.45 * np.sin(np.pi * cy / c))
    h = np.where(ix, sH, sV)
    sh = shade(h * 1.4, 1.8)
    fleck = 1 + 0.05 * noise(seed, 0.6) + 0.04 * noise(seed + 3, 18)
    out = rgb(col)[None, None] * ((0.5 + 0.62 * sh * contrast + 0.3 * (1 - contrast)) * fleck)[..., None]
    return out * (0.86 + 0.14 * h)[..., None]


def tweed_tex(seed):
    p = 7.0
    a = np.sin(2 * np.pi * (xx + yy) / p)
    b = np.sin(2 * np.pi * (xx - yy) / (p * 0.5))
    h = 0.7 * a + 0.25 * b
    sh = shade(h, 1.5)
    stripe = 0.5 + 0.5 * np.sin(2 * np.pi * (xx + yy) / (p * 3))
    light, dark = rgb((214, 182, 118)), rgb((150, 108, 58))
    base = light[None, None] * stripe[..., None] + dark[None, None] * (1 - stripe)[..., None]
    lac = 1 + 0.06 * noise(seed, 8)
    return base * ((0.6 + 0.55 * sh) * lac)[..., None]


def diamond_tex(seed):
    # Tela AC30: marrone-bordo' scuro, doppio filo chiaro a rombi alti con un filo rosso in mezzo.
    base = weave(seed, (92, 50, 42), c=4.0)
    PX, PY = 32.0, 44.0
    k = PX * PY / math.hypot(PX, PY)  # da fase a distanza in pixel
    for sgn in (1, -1):
        ph = (xx / PX + sgn * yy / PY) % 1.0
        d = np.abs(ph - 0.5) * k
        red = np.clip(1.1 - d, 0, 1) * 0.75
        base = base * (1 - red)[..., None] + rgb((176, 44, 44))[None, None] * red[..., None]
        light = np.clip(1.25 - np.abs(d - 1.9), 0, 1)
        base = base * (1 - light)[..., None] + rgb((226, 218, 188))[None, None] * light[..., None]
    return base


def black_diamond_tex(seed):
    # Tela nera a rombi sottili chiari, con il filo verde e quello rosso intrecciati.
    base = weave(seed, (40, 38, 40), c=4.0)
    PX, PY = 34.0, 50.0
    k = PX * PY / math.hypot(PX, PY)
    for sgn, tint in ((1, (150, 196, 172)), (-1, (206, 176, 172))):
        d = np.abs((xx / PX + sgn * yy / PY) % 1.0 - 0.5) * k
        line = np.clip(1.7 - d, 0, 1)
        base = base * (1 - line)[..., None] + rgb(tint)[None, None] * line[..., None]
    return base


def sparkle_tex(seed):
    # Tela grigio scuro con fili argento sparsi: i combo boutique in classe A.
    base = weave(seed, (84, 80, 76), c=5.0)
    spark = gaussian_filter((rng(seed + 5).random((HH, WW)) < 0.03).astype(np.float32), (0.5, 0.9)) * 2.6
    return base + rgb((190, 186, 176))[None, None] * np.clip(spark, 0, 1)[..., None] * 0.55


def light_check_tex(seed):
    # Tela chiara a quadretti minuti, fili grigio-azzurri.
    base = weave(seed, (255, 250, 232), c=5.0) * 1.25
    dark = ((xx // 3) % 4 == 1) | ((yy // 3) % 4 == 1)
    return np.where(dark[..., None], base * rgb((0.62, 0.65, 0.70))[None, None], base)


def wood_tex(seed, col):
    # Legno verniciato lucido: venature lunghe e morbide, poche fiamme.
    n = gaussian_filter(rng(seed).standard_normal((HH, WW)).astype(np.float32), (7, 90))
    n /= n.std() + 1e-6
    fine = gaussian_filter(rng(seed + 1).standard_normal((HH, WW)).astype(np.float32), (0.7, 40))
    fine /= fine.std() + 1e-6
    rings = np.sin(yy / 9.0 + 2.6 * n)
    v = 1 + 0.10 * n + 0.07 * rings + 0.05 * fine
    v += 0.10 * np.exp(-(((yy / S) - 0.25 * (xx / S) - 20) / 26) ** 2)  # riflesso della vernice
    return rgb(col)[None, None] * v[..., None] ** np.array([0.8, 1.15, 1.5], np.float32)


def suede_tex(seed, col):
    h = 0.05 * noise(seed, 0.7) + 0.05 * noise(seed + 1, 3) + 0.06 * noise(seed + 2, 16)
    return rgb(col)[None, None] * (1 + h)[..., None]


def mesh_tex(seed):
    p = 7.0
    ox = (yy // p) % 2 * (p / 2)
    cx = (xx + ox) % p - p / 2
    cy = yy % p - p / 2
    d = np.sqrt(cx * cx + cy * cy)
    hole = np.clip(2.4 - d, 0, 1)
    h = np.clip(d / 3.0, 0, 1)
    sh = shade(h * 2, 1.0)
    metal = rgb((62, 64, 70))[None, None] * (0.6 + 0.7 * sh)[..., None]
    return metal * (1 - hole)[..., None] + rgb((6, 6, 8))[None, None] * hole[..., None]


def slats_tex(seed):
    # Doghe orizzontali: solo la faccia standard ne ha.
    t = ((yy - 9 * S) % (9.0 * S)) / (9.0 * S)
    h = np.clip(np.sin(np.pi * np.clip(t / 0.74, 0, 1)), 0, 1) ** 0.6 * 3.2
    gap = np.clip((t - 0.74) / 0.06, 0, 1)
    col = rgb((126, 150, 156))[None, None] * (0.30 + 0.72 * shade(h, 1.1))[..., None]
    col = col * (1 + 0.02 * noise(seed, 0.7))[..., None]
    return col * (1 - gap)[..., None] + rgb((7, 11, 13))[None, None] * gap[..., None]


def wheat_with_speakers(seed):
    c = weave(seed, (200, 182, 132))
    for sx, sy in ((88, 64), (232, 64)):
        d = np.sqrt((xx - sx * S) ** 2 + (yy - sy * S) ** 2) / S
        ring = np.exp(-((d - 52) / 6) ** 2) * 0.25 + np.clip(1 - d / 52, 0, 1) * 0.12 + np.exp(-(d / 10) ** 2) * 0.18
        c *= (1 - ring)[..., None]
    return c


def brushed_h(seed, col, amt=0.06):
    st = gaussian_filter(rng(seed).standard_normal((HH, WW)).astype(np.float32), (0.35, 30))
    st /= st.std() + 1e-6
    return rgb(col)[None, None] * (1 + amt * st)[..., None]


# ------------------------------------------------------------------ manopole (corpo fisso)
def ticks(img, cx, cy, rad, n, col):
    for i in range(n):
        a = math.radians(-135 + 270 * i / (n - 1))
        rr = rad * S
        tx, ty = cx * S + rr * math.sin(a), cy * S - rr * math.cos(a)
        s = (1.6 if i in (0, n - 1) else 1.1) * S
        d = np.sqrt((xx - tx) ** 2 + (yy - ty) ** 2)
        put(img, np.clip(s - d + 0.5, 0, 1), rgb(col))


def dome(d, r):
    return np.sqrt(np.clip(1 - (d / r) ** 2, 0, 1))


def knob_body(img, cx, cy, r, style):
    X, Y = xx - cx * S, yy - cy * S
    d = np.sqrt(X * X + Y * Y)
    th = np.arctan2(Y, X)
    R = r * S * (0.78 if style.startswith('pointed') else 1.0)
    disk = np.clip(R - d + 0.5, 0, 1)
    drop_shadow(img, disk, 2.5, 4, 3.0, 0.6)
    spec_amt = 55
    if style in ('plexi', 'plexi80'):
        knurl = 0.5 + 0.5 * np.cos(th * 40)
        h = np.clip(1 - d / R, 0, 1) * 3 + knurl * (d > 0.66 * R) * 0.6
        put(img, disk, rgb((26, 26, 26))[None, None] * (0.5 + 1.4 * shade(h * 4, 1.0))[..., None])
        rc = 0.62 * R
        hc = dome(d, rc) * 0.6 + 0.03 * np.sin(d * 2.2)
        capcol = (214, 170, 70) if style == 'plexi' else (196, 160, 82)
        put(img, np.clip(rc - d + 0.5, 0, 1), rgb(capcol)[None, None] * (0.55 + 0.75 * shade(hc * 10, 1.0))[..., None])
        spec_amt = 40
    elif style == 'blackface':
        h = np.clip(1 - d / R, 0, 1) * 2
        put(img, disk, rgb((20, 20, 22))[None, None] * (0.6 + 1.4 * shade(h * 5, 1.0))[..., None])
        put(img, (np.abs(d - 0.92 * R) < 0.8 * S).astype(np.float32) * 0.7, rgb((80, 80, 86)))
        rt = 0.6 * R
        put(img, np.clip(rt - d + 0.5, 0, 1), rgb((34, 34, 38))[None, None] * (0.5 + 1.6 * shade(dome(d, rt) * 8, 1.0))[..., None])
        rcap = 0.36 * R
        brush = 1 + 0.12 * np.cos(th * 2 + 0.8) + 0.05 * np.sin(d * 3)
        put(img, np.clip(rcap - d + 0.5, 0, 1), rgb((196, 200, 208))[None, None] * brush[..., None])
    elif style == 'pedal':
        knurl = 0.5 + 0.5 * np.cos(th * 48)
        h = np.where(d > 0.82 * R, knurl * 0.5 + (R - d) / R * 2, 0.4)
        put(img, disk, rgb((24, 24, 24))[None, None] * (0.5 + 1.3 * shade(h * 4, 1.0))[..., None])
    elif style == 'chrome':
        h = dome(d, R) * 1.0 + 0.02 * np.sin(d * 1.5)
        sh = shade(h * 10, 1.0)
        env = 0.5 + 0.5 * np.cos(th * 2 + 2.2)
        col = 70 + 150 * sh + 30 * env
        put(img, disk, np.stack([col, col, col * 1.03], -1))
        spec_amt = 90
    elif style == 'cream':
        knurl = 0.5 + 0.5 * np.cos(th * 30)
        h = np.where(d > 0.7 * R, knurl * 0.35 + (R - d) / R * 2, 0.55 + 0.2 * dome(d, 0.7 * R))
        put(img, disk, rgb((236, 226, 196))[None, None] * (0.45 + 0.75 * shade(h * 4, 1.0))[..., None])
        spec_amt = 30
    elif style == 'pointed_cream':
        h = np.clip((R - d) / (0.45 * R), 0, 1) * 3
        put(img, disk, rgb((214, 200, 164))[None, None] * (0.5 + 0.62 * shade(h * 3, 1.0))[..., None])
        spec_amt = 12
    elif style == 'pointed':  # solo la base: l'ala a punta gira, la disegna ui.cpp (PointedKnob)
        h = np.clip((R - d) / (0.45 * R), 0, 1) * 3
        put(img, disk, rgb((26, 26, 28))[None, None] * (0.5 + 1.4 * shade(h * 3, 1.0))[..., None])
        spec_amt = 25
    elif style == 'alu':
        rings = 0.5 + 0.5 * np.sin(d * 3.1)
        sh = shade(np.clip(1 - d / R, 0, 1) * 1.5, 3)
        env = 0.5 + 0.5 * np.cos(th * 2 + 2.2)
        col = 120 + 70 * env + 14 * rings
        col = col * (0.75 + 0.35 * sh)
        put(img, disk, np.stack([col, col, col * 1.02], -1))
        put(img, (np.abs(d - 0.97 * R) < 0.9 * S).astype(np.float32), rgb((60, 62, 66)))
        rc = 0.28 * R
        put(img, np.clip(rc - d + 0.5, 0, 1), rgb((40, 42, 46)))
        spec_amt = 20
    elif style == 'soft':  # gonna grafite liscia, cappello chiaro satinato e piatto
        skirt = np.clip((R - d) / (0.16 * R), 0, 1) * 3
        put(img, disk, rgb((40, 48, 52))[None, None] * (0.45 + 1.0 * shade(skirt, 1.2))[..., None])
        rc = 0.78 * R
        cap = np.clip((rc - d) / (0.12 * R), 0, 1) * 2.4
        put(img, np.clip(rc - d + 0.5, 0, 1),
            rgb((214, 222, 222))[None, None] * (0.62 + 0.42 * shade(cap, 1.2) - 0.10 * Y / R)[..., None])
        spec_amt = 0
    spec = np.exp(-((X + 0.35 * R) ** 2 + (Y + 0.4 * R) ** 2) / (2 * (0.22 * R) ** 2))
    img += (spec * disk * spec_amt)[..., None]


# indice: (colore, r0, r1, forma: ModelFace.knob in model_faces.h)
ROUND, SKIRT, POINTED, POINTED_CREAM = 0, 1, 2, 3
POINTER = {'plexi': ((24, 20, 14), 0.0, 0.58, SKIRT), 'plexi80': ((24, 20, 14), 0.0, 0.58, SKIRT),
           'blackface': ((240, 240, 240), 0.62, 0.96, False), 'pedal': ((245, 245, 245), 0.2, 0.9, False),
           'chrome': ((24, 24, 24), 0.25, 0.9, False), 'cream': ((40, 26, 18), 0.15, 0.92, False),
           'pointed': ((244, 244, 240), 0.5, 0.98, POINTED),
           'pointed_cream': ((40, 30, 24), 0.5, 0.98, POINTED_CREAM), 'alu': ((20, 20, 22), 0.38, 0.92, False),
           'soft': ((16, 62, 72), 0.22, 0.74, False)}



AMP, PED, RACK, CAB = 'amp', 'pedal', 'rack', 'cab'
FACES = [
    dict(key='plexi', kind=AMP, name='Brit Crunch', model='Britannico anni \u201960 (plexi)',
         tolex=(34, 32, 30), grille=('weave', (210, 198, 164)), piping=(236, 226, 200),
         panel=('brushed', (232, 192, 96), (196, 150, 58)), knob='plexi', tick=(46, 34, 10), lab=(34, 24, 6),
         edge=(214, 176, 92)),
    dict(key='brit80', kind=AMP, name='Rock 80', model='Britannico anni \u201980',
         tolex=(28, 28, 28), grille=('weave_dark', (66, 62, 56)), piping=(226, 216, 190),
         panel=('brushed', (214, 172, 76), (170, 128, 42)), knob='plexi80', tick=(40, 30, 8), lab=(30, 20, 4),
         edge=(200, 164, 80)),
    dict(key='blackface', kind=AMP, name='Clean Blues', model='Americano anni \u201960 (blackface)',
         tolex=(30, 30, 32), grille=('silver',), piping=(214, 218, 224),
         panel=('black', (26, 26, 29)), knob='blackface', tick=(228, 228, 228), lab=(236, 236, 236),
         edge=(190, 194, 200), trim=(200, 204, 210)),
    dict(key='tweed', kind=AMP, name='Tweed Grit', model='Tweed anni \u201950',
         tolex='tweed', grille=('weave', (118, 50, 38)), piping=(60, 40, 24),
         panel=('chrome',), knob='pointed', tick=(40, 40, 44), lab=(36, 30, 26),
         edge=(190, 192, 198)),
    dict(key='blonde', kind=AMP, name='Blues', model='Blonde anni \u201960',
         tolex=(222, 206, 168), grille=('weave', (110, 46, 36)), piping=(244, 236, 214),
         panel=('flat', (92, 56, 34)), knob='cream', tick=(236, 214, 170), lab=(244, 228, 190),
         edge=(220, 200, 160)),
    dict(key='topboost', kind=AMP, name='Jangle', model='Britannico top boost',
         tolex=(30, 30, 30), grille=('diamond',), piping=(226, 214, 186),
         panel=('brushed', (122, 24, 40), (84, 14, 26)), knob='pointed', tick=(240, 226, 214), lab=(248, 238, 226),
         edge=(214, 186, 120)),
    dict(key='highgain', kind=AMP, name='Metal', model='High gain moderno',
         tolex=(22, 22, 24), grille=('mesh',), piping=(90, 92, 98),
         panel=('black', (20, 20, 22)), knob='pedal', tick=(220, 220, 224), lab=(236, 236, 240),
         edge=(120, 122, 128), strip=(210, 40, 40)),
    dict(key='cab', kind=CAB, name='Solo cabinet', model='Cabinet',
         tolex=(30, 30, 30), grille=('wheat',), piping=(236, 226, 200),
         panel=('black', (30, 30, 32)), knob='chrome', tick=(220, 220, 220), lab=(236, 236, 236),
         edge=(180, 182, 186)),
    dict(key='orange', kind=AMP, name='Brit Orange', model='Britannico arancione',
         tolex=(230, 112, 26), tolex_style='smooth', grille=('weave', (206, 194, 162)),
         piping=(242, 238, 228), panel=('solid', (246, 245, 242)), knob='pedal', tick=(40, 38, 34), lab=(34, 30, 26),
         edge=(236, 230, 216)),
    dict(key='britblack', kind=AMP, name='Brit Black', model='Britannico pannello nero',
         tolex=(26, 26, 27), grille=('weave', (112, 110, 106)), piping=(232, 232, 228),
         panel=('brushed', (78, 78, 82), (46, 46, 50)), knob='blackface', tick=(226, 226, 226), lab=(238, 238, 238),
         edge=(176, 178, 182), trim=(206, 208, 212)),
    # Nessun ampli in particolare: anche per i modelli senza icona (kStandardFace).
    dict(key='standard', kind=AMP, name='Il mio ampli', model='Standard',
         tolex=(52, 66, 72), tolex_style='smooth', grille=('slats',), piping=(150, 170, 174),
         panel=('black', (36, 94, 105)), knob='soft', tick=(214, 232, 232), lab=(236, 246, 246),
         edge=(160, 180, 184)),
    dict(key='wood', kind=AMP, name='Express', model='Boutique in legno',
         tolex=(196, 98, 30), tolex_style='wood', grille=('wood', (206, 108, 36)), piping=(120, 52, 16),
         panel=('wood', (138, 60, 20)), knob='pointed', tick=(250, 228, 190), lab=(255, 238, 208),
         edge=(206, 160, 84)),
    dict(key='suede', kind=AMP, name='Overdrive', model='Boutique scamosciato',
         tolex=(134, 68, 36), tolex_style='suede', grille=('black_diamond',), piping=(206, 208, 210),
         panel=('black', (24, 24, 26)), knob='pointed', tick=(228, 228, 228), lab=(240, 240, 240),
         edge=(190, 192, 196)),
    dict(key='classa', kind=AMP, name='Chime', model='Boutique classe A',
         tolex=(30, 30, 31), grille=('sparkle',), piping=(226, 224, 216),
         panel=('black', (22, 22, 24)), knob='pointed_cream', tick=(236, 228, 206), lab=(244, 238, 222),
         edge=(168, 166, 160)),
    dict(key='blue', kind=AMP, name='Lion', model='Britannico blu',
         tolex=(44, 70, 122), tolex_style='smooth', grille=('light_check',), piping=(240, 238, 230),
         panel=('brushed', (206, 208, 212), (164, 167, 173)), knob='pointed_cream', tick=(34, 36, 42), lab=(26, 28, 34),
         edge=(214, 214, 208)),
    dict(key='od', kind=PED, name='Lead Solo', model='Overdrive verde', body=(40, 150, 84), knob='pedal'),
    dict(key='dist', kind=PED, name='Ritmica', model='Distorsore arancio', body=(232, 120, 28), knob='pedal'),
    dict(key='fuzz', kind=PED, name='Fuzz Lead', model='Fuzz rosso', body=(196, 32, 40), knob='chrome'),
    dict(key='boost', kind=PED, name='Spinta', model='Clean boost', body=(40, 110, 210), knob='cream'),
    dict(key='rack', kind=RACK, name='Studio', model='Preamp rack', knob='alu', tick=(210, 212, 216),
         lab=(226, 228, 232), edge=(150, 152, 156)),
]

# Picture number (BuiltinIcon.num) of each face, in FACES order.
NUMS = {'plexi': 1, 'brit80': 2, 'blackface': 3, 'tweed': 4, 'blonde': 5, 'topboost': 6, 'highgain': 7,
        'cab': 8, 'od': 9, 'dist': 10, 'fuzz': 11, 'boost': 12, 'rack': 13, 'orange': 14, 'britblack': 15, 'standard': 16,
        'wood': 17, 'suede': 18, 'classa': 19, 'blue': 20}
KIND_CODE = {AMP: 0, CAB: 0, PED: 1, RACK: 2}
DEFAULT_LABEL = (240, 250, 242)


def plate_box(f):
    # La piastra ospita anche le barre IN/OUT ai lati (ui.cpp RenderFace).
    if f['kind'] == PED:
        return (24, 28, 296, 109)
    if f['kind'] == RACK:
        return (28, 24, 292, 105)
    return (24, 22, 296, 103)



def amp_bg(f, img):
    k = f['key']
    if f['tolex'] == 'tweed':
        img[:] = tweed_tex(10)
    elif f.get('tolex_style') == 'wood':
        img[:] = wood_tex(60, f['tolex'])
    elif f.get('tolex_style') == 'suede':
        img[:] = suede_tex(62, f['tolex'])
    elif f.get('tolex_style') == 'smooth':  # vinile liscio, goffratura appena accennata
        sh = shade(noise(10, 0.8) * 0.35, 1.0)
        img[:] = rgb(f['tolex'])[None, None] * (0.93 + 0.09 * sh)[..., None]
    else:
        img[:] = tolex(10, f['tolex'])
    g = (10, 9, W - 10, 117)
    gm = mask_rr(g, 6)
    kind = f['grille'][0]
    if kind == 'weave':
        cloth = weave(20, f['grille'][1])
    elif kind == 'weave_dark':
        cloth = weave(20, f['grille'][1], c=8.0)
        gold = ((xx // 8) % 9 == 4) | ((yy // 8) % 9 == 4)
        cloth = np.where(gold[..., None], cloth * rgb((1.5, 1.3, 0.8))[None, None], cloth)
    elif kind == 'silver':
        cloth = silver_cloth(21)
    elif kind == 'diamond':
        cloth = diamond_tex(22)
    elif kind == 'mesh':
        cloth = mesh_tex(23)
    elif kind == 'black_diamond':
        cloth = black_diamond_tex(22)
    elif kind == 'sparkle':
        cloth = sparkle_tex(25)
    elif kind == 'light_check':
        cloth = light_check_tex(26)
    elif kind == 'wood':
        cloth = wood_tex(61, f['grille'][1])
    elif kind == 'slats':
        cloth = slats_tex(20)
    else:
        cloth = wheat_with_speakers(24)
    cloth *= inner_shadow(gm, 5, 0.5)[..., None] * vignette(160, 50, 190, 0.35)[..., None]
    put(img, gm, cloth)
    pm = np.clip(gm - mask_rr((g[0] + 1.5, g[1] + 1.5, g[2] - 1.5, g[3] - 1.5), 5), 0, 1)
    put(img, pm, rgb(f['piping'])[None, None] * (0.7 + 0.5 * shade(bevel(gm, 1.5) * 3, 2))[..., None])
    p = (10, 122, W - 10, 232)
    pmk = mask_rr(p, 6)
    drop_shadow(img, pmk, 0, 2, 2, 0.6)
    pk = f['panel']
    if pk[0] == 'brushed':
        pan = brushed(30, pk[1], pk[2])
    elif pk[0] == 'chrome':  # cromo lucido: riflessi d'ambiente a bande, nessuna spazzolatura
        t = np.clip((yy / S - 122) / 110, 0, 1)
        env = (0.82 - 0.08 * t
               + 0.12 * np.exp(-((t - 0.10) / 0.10) ** 2)      # cielo/luce in alto
               - 0.22 * np.exp(-((t - 0.46) / 0.18) ** 2)      # orizzonte, morbido
               + 0.07 * np.exp(-((t - 0.66) / 0.10) ** 2)      # riflesso del pavimento
               - 0.08 * np.exp(-((t - 0.90) / 0.14) ** 2))
        diag = 0.10 * np.exp(-(((xx / S) - 0.9 * (yy / S) - 40) / 30) ** 2)   # colpo di luce obliquo
        v = np.clip(env + diag, 0, 1.2)
        pan = np.stack([v * 236, v * 238, v * 244], -1) + 1.5 * noise(34, 0.6)[..., None]
    elif pk[0] == 'wood':
        pan = wood_tex(63, pk[1])
    elif pk[0] == 'solid':  # bianco pieno, senza grana
        pan = np.broadcast_to(rgb(pk[1])[None, None], (HH, WW, 3)).copy()
    elif pk[0] == 'flat':
        pan = rgb(pk[1])[None, None] * (1 + 0.05 * noise(32, 0.8) + 0.05 * noise(33, 12))[..., None]
    else:
        pan = rgb(pk[1])[None, None] * (1 + 0.25 * np.exp(-((yy - 128 * S) / (14 * S)) ** 2))[..., None]
        pan = pan + 4 * noise(31, 0.7)[..., None]
    pan *= (0.55 + 0.6 * shade(bevel(pmk, 2.5) * 3, 2.5))[..., None]
    put(img, pmk, pan)
    if 'trim' in f:
        put(img, mask_rr((p[0] + 6, p[1] + 2.5, p[2] - 6, p[1] + 4), 0.5), rgb(f['trim']))
    if 'strip' in f:  # filetto fra tela e pannello, lontano dalle etichette
        put(img, mask_rr((p[0] + 6, 118.7, p[2] - 6, 120.3), 0.5), rgb(f['strip']))
    if f['kind'] == CAB:  # piastra a vista con viti in tutti gli angoli
        for sx, sy in ((18, 130), (W - 18, 130)):
            screw(img, sx, sy, 3.2)
    for sx in (18, W - 18):
        screw(img, sx, 226, 3.2)


def pedal_bg(f, img):
    img[:] = 14
    bm = mask_rr((6, 6, W - 6, H_ - 6), 18)
    g = rgb(f['body'])[None, None] * vignette(110, 40, 330, 0.35)[..., None]
    flake = 1 + 0.05 * noise(40, 0.5)
    spark = (rng(41).random((HH, WW)) < 0.006) * 0.35
    g = g * (flake + spark)[..., None]
    g *= (0.5 + 0.65 * shade(bevel(bm, 7) * 6, 2.0))[..., None]
    put(img, bm, g)
    for sx, sy in ((18, 18), (W - 18, 18), (18, H_ - 18), (W - 18, H_ - 18)):
        screw(img, sx, sy, 4)
    d = np.sqrt((xx - 160 * S) ** 2 + (yy - 17 * S) ** 2)
    put(img, np.clip(6 * S - d + 0.5, 0, 1),
        rgb((170, 172, 170))[None, None] * (0.5 + 0.8 * shade(np.clip(1 - d / (6 * S), 0, 1) * 8, 1))[..., None])
    put(img, np.clip(4 * S - d + 0.5, 0, 1), rgb((70, 16, 16)))


def rack_bg(f, img):
    img[:] = brushed_h(50, (34, 35, 38), 0.08)
    # orecchie con maniglie
    for x0 in (0, W - 22):
        em = mask_rr((x0 + 1, 2, x0 + 21, H_ - 2), 3)
        put(img, em, brushed_h(51, (170, 172, 176), 0.05) * (0.6 + 0.6 * shade(bevel(em, 2) * 3, 2))[..., None])
        for sy in (22, H_ - 22):
            put(img, mask_rr((x0 + 7, sy - 6, x0 + 15, sy + 6), 4), rgb((24, 24, 26)))
        hm = mask_rr((x0 + 6, 40, x0 + 16, H_ - 40), 5)
        drop_shadow(img, hm, 2, 2, 2, 0.6)
        put(img, hm, rgb((200, 202, 206))[None, None] * (0.45 + 0.8 * shade(bevel(hm, 4) * 5, 1.5))[..., None])
    # linea rossa sotto la piastra
    put(img, mask_rr((28, 118, W - 28, 119.5), 0.5), rgb((180, 40, 40)))
    for sx, sy in ((30, 226), (W - 30, 226), (30, 14), (W - 30, 14)):
        screw(img, sx, sy, 3)


def background(f):
    img = np.zeros((HH, WW, 3), np.float32)
    if f['kind'] in (AMP, CAB):
        amp_bg(f, img)
    elif f['kind'] == PED:
        pedal_bg(f, img)
    else:
        rack_bg(f, img)
    pl = plate_box(f)
    plm = mask_rr(pl, 8)
    drop_shadow(img, plm, 0, 2.5, 2.5, 0.7)
    edge = f.get('edge') or tuple(int(c * 0.45) for c in f['body'])
    put(img, plm, rgb(edge)[None, None] * (0.45 + 0.8 * shade(bevel(plm, 2) * 3, 2))[..., None])
    im_ = mask_rr((pl[0] + 2, pl[1] + 2, pl[2] - 2, pl[3] - 2), 7)
    plate = rgb((12, 14, 13))[None, None] * (1 + 0.6 * np.clip(1 - (yy - pl[1] * S) / (30 * S), 0, 1))[..., None]
    put(img, im_, plate * inner_shadow(im_, 3, 0.5)[..., None])
    tick = f.get('tick', (236, 246, 238))
    pointed = f['knob'].startswith('pointed')
    ky, kr = (PKY, PKR) if pointed else (KY, KR)
    for cx in KX:
        ticks(img, cx, ky, kr + (4 if pointed else 7), 11, tick)
        knob_body(img, cx, ky, kr, f['knob'])
    # Finestrelle dei valori sotto le manopole, incassate nel pannello: ombra
    # interna in alto, labbro chiaro in basso. Larghe quanto "-30 dB" in Mono12
    # + 12 (55 px), come in ui.cpp RenderFace, che ci scrive solo il valore.
    for cx in KX:
        box = (cx - 27, VAL_Y, cx + 28, VAL_Y + 16)
        m = mask_rr(box, 6)
        lip = mask_rr((box[0] - 1, box[1] - 1, box[2] + 1, box[3] + 1.2), 7)
        put(img, lip, img * 0.55)
        hl = np.clip(lip - mask_rr((box[0] - 1, box[1] - 1.6, box[2] + 1, box[3] + 0.2), 7), 0, 1)
        put(img, hl, np.full(3, 235 * 0.6, np.float32) + img * 0.4)
        t = np.clip((yy / S - box[1]) / (box[3] - box[1]), 0, 1)
        fill = rgb((10, 12, 11))[None, None] * (0.9 + 1.4 * t)[..., None]
        put(img, m, fill * inner_shadow(m, 2.2, 0.85)[..., None])
    img = np.clip(img, 0, 255).astype(np.uint8)
    return Image.fromarray(img, 'RGB').resize((W, H_), Image.LANCZOS)



def with_pointed_knobs(q, cream):
    """Per l'app, che mostra la faccia ferma: le ali a meta' corsa (PointedKnob in ui.cpp)."""
    k = 4
    im = q.convert('RGB').resize((W * k, H_ * k), Image.LANCZOS)
    dr = ImageDraw.Draw(im)

    def wing(cx, cy, half, tip, col):
        r = PKR
        pts = [(-half, 0.92), (-half, -0.25), (-tip, -1.08), (tip, -1.08), (half, -0.25), (half, 0.92)]
        dr.polygon([((cx + 0.5 + x * r) * k, (cy + 0.5 + y * r) * k) for x, y in pts], fill=col)

    for cx in KX:
        wing(cx, PKY, 0.27, 0.10, (140, 124, 86) if cream else (12, 12, 13))
        wing(cx, PKY, 0.17, 0.05, (242, 232, 204) if cream else (54, 54, 58))
        dr.rectangle([(cx + 0.5 - 1.2) * k, (PKY + 0.5 - 0.98 * PKR) * k, (cx + 0.5 + 1.2) * k, (PKY + 0.5 - 0.5 * PKR) * k],
                     fill=POINTER['pointed_cream' if cream else 'pointed'][0])
    return im.resize((W, H_), Image.LANCZOS).quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)


def rgb565(c):
    r, g, b = (int(v) for v in c)
    return ((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3)


def carray(name, ctype, values, per_line, fmt):
    lines = []
    for i in range(0, len(values), per_line):
        lines.append('    ' + ', '.join(fmt % v for v in values[i:i + per_line]) + ',')
    return 'static const %s %s[%d] = {\n%s\n};\n' % (ctype, name, len(values), '\n'.join(lines))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--png', help='also save the 320x240 backgrounds here')
    ap.add_argument('--app', action='store_true', help='also write app/public/faces/<num>.png')
    args = ap.parse_args()

    parts = []
    table = []
    total = 0
    for f in FACES:
        num = NUMS[f['key']]
        q = background(f).quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        pal = q.getpalette()[:768]
        pal += [0] * (768 - len(pal))
        cols = [tuple(pal[i * 3:i * 3 + 3]) for i in range(256)]
        lum = [min(255, int(0.299 * r + 0.587 * g + 0.114 * b + 0.5)) for r, g, b in cols]
        co = zlib.compressobj(9, zlib.DEFLATED, -15, 9)
        data = co.compress(q.tobytes()) + co.flush()
        total += len(data)
        ident = 'face_%s' % f['key']
        parts.append('// %d: %s (%d bytes compressed)\n' % (num, f['model'], len(data)))
        parts.append(carray(ident + '_pal', 'uint16_t', [rgb565(c) for c in cols], 12, '%5d'))
        parts.append(carray(ident + '_lum', 'uint8_t', lum, 16, '%3d'))
        parts.append(carray(ident + '_data', 'uint8_t', list(data), 20, '%d'))
        parts.append('\n')
        ptr, r0, r1, shape = POINTER[f['knob']]
        table.append('    {%d, %d, %d, %d, %d, %d, %d, %s_pal, %s_lum, %s_data, %d},' % (
            num, KIND_CODE[f['kind']], rgb565(f.get('lab', DEFAULT_LABEL)), rgb565(ptr),
            int(round(r0 * 100)), int(round(r1 * 100)), shape, ident, ident, ident, len(data)))
        print('%2d %-10s %6d bytes' % (num, f['key'], len(data)))
        if args.png:
            os.makedirs(args.png, exist_ok=True)
            q.convert('RGB').save(os.path.join(args.png, 'face_%02d_%s.png' % (num, f['key'])))
        if args.app:
            os.makedirs(APP_DIR, exist_ok=True)
            still = with_pointed_knobs(q, shape == POINTED_CREAM) if shape in (POINTED, POINTED_CREAM) else q
            still.save(os.path.join(APP_DIR, '%d.png' % num), optimize=True)
    print('total %d bytes (%.1f KB)' % (total, total / 1024))

    with open(OUT, 'w', encoding='utf-8') as out:
        out.write('// Full-screen faces for the PLAY screen, 320x240, 256 colours, raw deflate.\n')
        out.write('// Made by tools/make_faces.py: do not edit.\n\n')
        out.write('#include "model_faces.h"\n\nnamespace t3k_pedal {\n\n')
        out.write(''.join(parts))
        out.write('const ModelFace kModelFaces[] = {\n%s\n};\n' % '\n'.join(table))
        out.write('const int kNumModelFaces = %d;\n\n} // namespace t3k_pedal\n' % len(table))


if __name__ == '__main__':
    main()
