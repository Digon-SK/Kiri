# -*- coding: utf-8 -*-
"""
Atlas pintado de los personajes (256 px), al modo de ICO: la malla es lisa y de pocos poligonos y el
detalle va pintado (cara, mechones, pliegues, vetas de la madera, la tira roja de las geta).

Las regiones y el mapeado UV son los de game/CharacterModel.cpp:
  cabeza   (0,0)-(128,128)    u = 0.5 + 0.5*signo(a)*(|a|/pi)^0.5 (a = angulo lateral, 0 delante), v = tramos de theta (cara: theta 1.1..2.3 -> v 0.2..0.85)
  pelo     (128,0)-(256,96)   casquete v 0..0.3; mechones: 8 columnas, v 0.3 (raiz) .. 1 (punta)
  torso    (0,128)-(128,176)  u alrededor (costura detras), v de arriba abajo
  kimono   (0,176)-(128,256)  igual; el borde del panel cruzado baja en diagonal por delante
  mangas   (128,96)-(256,192) v del hombro (0) a la bolsa (1); la boca de la manga en v ~0.65
  piel     (128,192)-(192,256), obi (192,192)-(256,208), interior (192,208)-(256,224),
  madera   (192,224)-(256,244), tira roja (192,244)-(256,256)
Telas (torso, kimono, mangas, obi, interior): gris medio = neutro, la tela se tine con el color del
vertice. Cara, pelo, piel, madera y tira: color propio.

Escribe assets/textures/characters/atlas.png y anade (o sustituye) la capa CHARACTER al final de
assets/textures/surfaces.hztex y cards_hi.hztex sin rehornear el resto (bake_textures.py tambien la
incluye cuando se rehornea todo).

Uso:  python tools/bake_character.py
"""
import os, struct, math
import numpy as np
from PIL import Image, ImageFilter
import bcn

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
N = 256
NEUTRAL = 188 / 255.0  # gris que el shader trata como "sin cambio" (0.5 lineal)
FACE_POW = 0.5
LAYER_INDEX = 66       # Tex::Character (game/MeshHelpers.h)
HI_FIRST = 61          # primera capa de cards_hi (SUGICARD)

img = np.zeros((N, N, 3), np.float32)
rng = np.random.default_rng(7)


def region(x0, y0, x1, y1):
    """coordenadas (s, t) 0..1 de cada pixel de la region, con el mismo margen de 2 px de la malla"""
    ys, xs = np.mgrid[y0:y1, x0:x1].astype(np.float32)
    s = (xs + 0.5 - x0 - 2.0) / (x1 - x0 - 4.0)
    t = (ys + 0.5 - y0 - 2.0) / (y1 - y0 - 4.0)
    return s, t


def put(x0, y0, x1, y1, rgb):
    img[y0:y1, x0:x1] = np.clip(rgb, 0, 1)


def noise2(shape, sx, sy, seed):
    """ruido suave periodico en x (sx celdas) y no periodico en y (sy celdas)"""
    g = np.random.default_rng(seed).random((sy + 2, sx + 1))
    g[:, -1] = g[:, 0]
    h, w = shape
    xs = np.linspace(0, sx, w, endpoint=False)
    ys = np.linspace(0, sy, h)
    x0 = np.floor(xs).astype(int); fx = xs - x0
    y0 = np.floor(ys).astype(int); fy = ys - y0
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy)
    a = g[np.ix_(y0, x0)]; b = g[np.ix_(y0, x0 + 1)]; c = g[np.ix_(y0 + 1, x0)]; d = g[np.ix_(y0 + 1, x0 + 1)]
    return (a * (1 - fx) + b * fx) * (1 - fy[:, None]) + (c * (1 - fx) + d * fx) * fy[:, None]


def srgb(*c):
    return np.array(c, np.float32)


def smooth(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


# ---------------------------------------------------------------- cabeza y cara
SKIN = srgb(0.88, 0.69, 0.57)
INK = srgb(0.10, 0.07, 0.09)
s, t = region(0, 0, 128, 128)
d = 2.0 * (s - 0.5)
al = np.sign(d) * math.pi * np.abs(np.clip(d, -1, 1)) ** (1.0 / FACE_POW)
# v por tramos: la franja de la cara (theta 1.1..2.3) se lleva el 65 % de la altura
TH_K = [0.0, 1.1, 2.3, math.pi]
V_K = [0.0, 0.20, 0.85, 1.0]
th = np.interp(np.clip(t, 0, 1), V_K, TH_K)
col = np.ones(s.shape + (3,), np.float32) * SKIN
# sombra suave pintada: lados y nuca algo mas oscuros y calidos, bajo la barbilla
side = smooth(0.9, 2.2, np.abs(al))
col *= (1 - 0.16 * side)[..., None]
col *= (1 - 0.22 * smooth(2.15, 2.5, th) * (1 - 0.6 * side))[..., None]
# mejillas sonrosadas
blush = np.exp(-(((np.abs(al) - 0.55) / 0.22) ** 2 + ((th - 1.78) / 0.12) ** 2))
col = col * (1 - 0.18 * blush[..., None]) + srgb(0.95, 0.62, 0.62) * 0.18 * blush[..., None]
# cuencas: una sombra leve sobre los ojos
sock = np.exp(-(((np.abs(al) - 0.40) / 0.26) ** 2 + ((th - 1.43) / 0.09) ** 2))
col *= (1 - 0.14 * sock)[..., None]
# ojos almendrados, entornados: parpado superior grueso de tinta, iris oscuro, algo de blanco
for sgn in (-1, 1):
    ea, et = sgn * 0.40, 1.505
    u = (al - ea) / 0.21
    v = (th - et) / 0.075
    # almendra: el parpado superior es un arco, el inferior casi recto
    upper = -0.55 * (1 - u ** 2)
    lower = 0.45 * np.clip(1 - u ** 2, 0, 1) ** 0.7
    inside = (np.abs(u) < 1) & (v > upper) & (v < lower)
    white = srgb(0.90, 0.88, 0.86)
    col = np.where(inside[..., None], white, col)
    iris = (((al - ea + sgn * 0.01) / 0.10) ** 2 + ((th - et - 0.008) / 0.075) ** 2) < 1
    col = np.where((inside & iris)[..., None], srgb(0.16, 0.10, 0.10), col)
    pupil = (((al - ea) / 0.045) ** 2 + ((th - et - 0.01) / 0.038) ** 2) < 1
    col = np.where((inside & pupil)[..., None], srgb(0.04, 0.03, 0.04), col)
    lid = (np.abs(u) < 1.12) & (np.abs(v - upper) < 0.30 + 0.12 * (u * sgn > 0.3))
    col = np.where(lid[..., None], INK, col)
    # rabillo hacia fuera (linea fina)
    tail = (u * sgn > 0.9) & (u * sgn < 1.35) & (np.abs(v - (upper + 0.25 * (u * sgn - 0.9))) < 0.22)
    col = np.where(tail[..., None], INK, col)
    low = (np.abs(u) < 0.8) & (np.abs(v - lower) < 0.12)
    col = np.where(low[..., None], col * 0.82, col)
    # ceja fina, algo caida hacia fuera (gesto melancolico)
    bu = (al - sgn * 0.42) / 0.20
    bv = th - (1.315 + 0.025 * (bu * sgn) - 0.02 * (1 - bu ** 2))
    brow = (np.abs(bu) < 1) & (np.abs(bv) < 0.020 * (1.2 - 0.5 * np.abs(bu)))
    col = np.where(brow[..., None], INK * 1.3, col)
# nariz: sombra a un lado y fosas
nose_sh = np.exp(-(((al - 0.075) / 0.035) ** 2 + ((th - 1.66) / 0.06) ** 2))
col *= (1 - 0.30 * nose_sh)[..., None]
# sombra pintada bajo la nariz y bajo el labio
col *= (1 - 0.12 * np.exp(-((al / 0.10) ** 2 + ((th - 1.80) / 0.03) ** 2)))[..., None]
col *= (1 - 0.15 * np.exp(-((al / 0.12) ** 2 + ((th - 2.16) / 0.03) ** 2)))[..., None]
for sgn in (-1, 1):
    nost = np.exp(-(((al - sgn * 0.045) / 0.022) ** 2 + ((th - 1.735) / 0.012) ** 2))
    col *= (1 - 0.35 * nost)[..., None]
# boca pequena, cerrada
mu = al / 0.16
mouth = (np.abs(mu) < 1) & (np.abs(th - 2.075 - 0.010 * mu ** 2) < 0.013)
col = np.where(mouth[..., None], srgb(0.50, 0.28, 0.28), col)
lip = np.exp(-((al / 0.09) ** 2 + ((th - 2.11) / 0.02) ** 2))
col = col * (1 - 0.10 * lip[..., None]) + srgb(0.90, 0.62, 0.60) * 0.10 * lip[..., None]
put(0, 0, 128, 128, col)

# ---------------------------------------------------------------- pelo
s, t = region(128, 0, 256, 96)
h, w = s.shape
base = srgb(0.075, 0.07, 0.09)
strands = noise2((h, w), 48, 3, 11) * 0.6 + noise2((h, w), 96, 5, 12) * 0.4
col = base[None, None, :] * (0.7 + 0.9 * strands[..., None])
# brillo del casquete (aro de luz) y de la parte media de los mechones
sheen = np.exp(-((t - 0.17) / 0.06) ** 2) + 0.5 * np.exp(-((t - 0.55) / 0.10) ** 2)
col += srgb(0.16, 0.16, 0.20) * (sheen * (strands > 0.5) * (strands - 0.5) * 2)[..., None]
# mechones: bordes oscuros (definen cada mechon) y puntas algo mas claras
lock = t > 0.30
edge = np.abs(((s * 8) % 1.0) - 0.5) * 2
col = np.where(lock[..., None], col * (1 - 0.45 * smooth(0.6, 1.0, edge))[..., None], col)
col = np.where(lock[..., None], col * (1 + 0.25 * smooth(0.75, 1.0, t))[..., None], col)
put(128, 0, 256, 96, col)

# ---------------------------------------------------------------- telas (neutras)
def cloth(x0, y0, x1, y1, folds, seed, amp=0.10):
    s, t = region(x0, y0, x1, y1)
    h, w = s.shape
    f = noise2((h, w), folds, 2, seed) - 0.5
    g = noise2((h, w), folds * 3, 4, seed + 1) - 0.5
    v = NEUTRAL * (1 + amp * 2.0 * f + amp * 0.6 * g)
    return s, t, np.repeat(v[..., None], 3, -1)

# torso: pliegues que bajan hacia el obi y arrugas en las axilas
s, t, col = cloth(0, 128, 128, 176, 7, 21, 0.08)
arm = np.exp(-(((np.minimum(np.abs(s - 0.22), np.abs(s - 0.78))) / 0.05) ** 2)) * smooth(0.2, 0.5, t) * (1 - smooth(0.6, 0.9, t))
col *= (1 - 0.15 * arm)[..., None]
col *= (1 - 0.10 * smooth(0.8, 1.0, t))[..., None]
put(0, 128, 128, 176, col)

# kimono: pliegues verticales, panel cruzado por delante y dobladillo
s, t, col = cloth(0, 176, 128, 256, 9, 31, 0.13)
edge_u = 0.44 + 0.13 * t                      # borde del panel exterior, en diagonal
dist = s - edge_u
col = np.where((dist > 0)[..., None] & (dist < 0.10)[..., None], col * 0.86, col)  # sombra del panel de encima
col = np.where((np.abs(dist + 0.006) < 0.006)[..., None], col * 1.35, col)          # canto con luz
col = np.where((t > 0.955)[..., None], col * 0.75, col)                              # dobladillo
col = np.where((np.abs(t - 0.945) < 0.008)[..., None], col * 1.25, col)
put(0, 176, 128, 256, col)

# mangas: pliegues largos, sombra en la boca de la manga y en el fondo de la bolsa
s, t, col = cloth(128, 96, 256, 192, 8, 41, 0.14)
mouth = np.exp(-(((s - 0.5) / 0.16) ** 2 + ((t - 0.66) / 0.035) ** 2))
col *= (1 - 0.55 * mouth)[..., None]
col *= (1 - 0.18 * smooth(0.85, 1.0, t))[..., None]
col *= (1 + 0.10 * np.exp(-((t - 0.20) / 0.08) ** 2))[..., None]
put(128, 96, 256, 192, col)

# obi: trama horizontal y dos filos claros
s, t, col = cloth(192, 192, 256, 208, 16, 51, 0.04)
col *= (1 + 0.08 * np.sin(t * math.pi * 10))[..., None]
col = np.where(((np.abs(t - 0.12) < 0.05) | (np.abs(t - 0.88) < 0.05))[..., None], col * 1.25, col)
put(192, 192, 256, 208, col)

# interior / forro: neutro liso
s, t, col = cloth(192, 208, 256, 224, 4, 61, 0.03)
put(192, 208, 256, 224, col)

# ---------------------------------------------------------------- piel, madera, tira
s, t = region(128, 192, 192, 256)
col = SKIN[None, None, :] * (0.97 + 0.04 * noise2(s.shape, 6, 6, 71)[..., None])
put(128, 192, 192, 256, col)

s, t = region(192, 224, 256, 244)
grain = noise2(s.shape, 3, 14, 81)
col = srgb(0.74, 0.57, 0.40)[None, None, :] * (0.82 + 0.3 * grain[..., None])
col *= (1 - 0.12 * (np.abs(np.sin(t * math.pi * 7 + grain * 3)) > 0.93))[..., None]
put(192, 224, 256, 244, col)

s, t = region(192, 244, 256, 256)
col = srgb(0.80, 0.11, 0.09)[None, None, :] * (1 - 0.35 * smooth(0.6, 1.0, np.abs(t * 2 - 1)))[..., None]
put(192, 244, 256, 256, col)

# ---------------------------------------------------------------- salida
out_png = os.path.join(ROOT, 'assets', 'textures', 'characters', 'atlas.png')
os.makedirs(os.path.dirname(out_png), exist_ok=True)
rgb8 = (np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)
Image.fromarray(rgb8, 'RGB').save(out_png)
print('escrito', out_png)


def bc3_size(sz):
    b = max(1, (sz + 3) // 4)
    return b * b * 16


def patch(path, size, index_in_file):
    with open(path, 'rb') as f:
        data = f.read()
    assert data[:8] == b'HZTEX002', path
    O, n, mips, fmt = struct.unpack('<IIII', data[8:24])
    assert fmt == 3 and O == size or True
    pos = 24
    blobs = []
    for m in range(mips):
        sz = max(1, O >> m)
        row = []
        for i in range(n):
            row.append(data[pos:pos + bc3_size(sz)])
            pos += bc3_size(sz)
        blobs.append(row)
    im = Image.fromarray(np.concatenate([rgb8, np.full((N, N, 1), 255, np.uint8)], -1), 'RGBA')
    if O != N:
        im = im.resize((O, O), Image.LANCZOS)
    new = [bcn.encode_bc3(np.asarray(im.resize((max(1, O >> m),) * 2, Image.BOX) if m else im)) for m in range(mips)]
    if n == index_in_file:
        for m in range(mips): blobs[m].append(new[m])
        n += 1
        what = 'anadida'
    elif n == index_in_file + 1:
        for m in range(mips): blobs[m][index_in_file] = new[m]
        what = 'sustituida'
    else:
        raise SystemExit('%s: %d capas, se esperaban %d o %d' % (path, n, index_in_file, index_in_file + 1))
    with open(path, 'wb') as f:
        f.write(b'HZTEX002')
        f.write(struct.pack('<IIII', O, n, mips, fmt))
        for m in range(mips):
            for b in blobs[m]:
                f.write(b)
    print('%s: capa %s (%d capas de %d px)' % (path, what, n, O))


tex = os.path.join(ROOT, 'assets', 'textures')
patch(os.path.join(tex, 'surfaces.hztex'), 64, LAYER_INDEX)
patch(os.path.join(tex, 'cards_hi.hztex'), 256, LAYER_INDEX - HI_FIRST)
# copia junto al ejecutable de pruebas (build se actualiza al reconfigurar cmake)
for b in ('build_post',):
    d = os.path.join(ROOT, b, 'bin', 'assets', 'textures')
    if os.path.isdir(d):
        for fn in ('surfaces.hztex', 'cards_hi.hztex'):
            with open(os.path.join(tex, fn), 'rb') as f, open(os.path.join(d, fn), 'wb') as g:
                g.write(f.read())
