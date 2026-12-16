# -*- coding: utf-8 -*-
"""
Texturas de superficie de Kiri (estilo sexta generacion: PS2 / principios de PS3).

Genera assets/textures/surfaces.hztex: un array de texturas 256x256 repetibles (tileables) con
cadena de mipmaps. Aspecto "fotografico" de la epoca: mucho detalle de alta frecuencia (briznas,
guijarros, grietas, estratos) y paletas apagadas. Encima, un pase de desgaste al estilo de ICO:
contraste alto dentro de la textura, manchas irregulares, mugre en juntas, aristas gastadas,
churretones y verdin.

RGB = color (sRGB), A = altura relativa (para mezclar capas por altura). En FLOWERS, A = mascara
de flores (el motor las tine con el color del mapa).

Uso:  python tools/bake_textures.py
"""
import os, struct, math, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import bcn  # compresion BC3/DXT5 (tools/bcn.py)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = 128   # resolucion de diseno: las recetas dibujan a este tamano
OUT = 64  # resolucion final en el juego (comprimida en BC3); --size 128 para la version grande
K = S / 256.0   # escala de tamanos en pixeles (valores de diseno pensados para 256)
CLUT = 256      # paleta por textura (8 bits indexados, como el CLUT de la consola)
LAYERS = ['GRASS', 'DRYGRASS', 'DIRT', 'SAND', 'ROCK', 'STRATA', 'LIMESTONE', 'SNOW', 'BASALT', 'FORESTFLOOR',
          'MOSS', 'MUD', 'CORALSAND', 'BARK', 'LEAVES', 'NEEDLES', 'BRICK', 'FLOWERS', 'ASHRED', 'CLOTH', 'WOOD',
          # Tarjetas de follaje (alfa = cobertura, alpha test al 50 %). No son repetibles: bordes transparentes.
          'LEAFCARD', 'NEEDLECARD', 'FRONDCARD', 'BLOSSOMCARD', 'GRASSCARD', 'MAPLECARD', 'BAMBOOCARD',
          'FARBROAD', 'FARCONIFER', 'CROWNCARD', 'CONIFERCARD',
          # Arquitectura de Edo (1868): en los muros 'v' sube con la altura; en los tejados 'v' va
          # a lo largo de la pendiente (las cumbreras de las mallas van en el eje X local)
          'KAWARA', 'PLASTER', 'NAMAKO', 'ISHIGAKI', 'BOARDS', 'LATTICE', 'SHOJI', 'STREET']
# Variantes de capas existentes (se anaden al final: los indices de arriba no cambian). El shader
# del terreno reparte manchas de cada variante por el mundo (ver groundVariants en common.glsl).
# nombre: (capa base, fotos de origen, contraste, color propio, tinte, giro)
VARIANTS = {
    'GRASS2':    ('GRASS', ['grass_b'], 1.15, 0.6, (0.86, 1.00, 0.84), 1),            # hierba mas tupida y fria
    'GRASS3':    ('GRASS', ['grass_a', 'drygrass'], 1.05, 0.5, (1.10, 1.03, 0.78), 2),  # pradera con calvas secas
    'DRYGRASS2': ('DRYGRASS', ['drygrass', 'dirt'], 1.1, 0.45, (1.04, 0.96, 0.86), 1),  # hierba seca y tierra
    'DIRT2':     ('DIRT', ['gravel'], 1.1, 0.3, (0.94, 0.94, 0.97), 3),                 # suelo pedregoso
    'SAND2':     ('SAND', ['sand', 'gravel'], 1.0, 0.25, (0.93, 0.93, 0.92), 1),        # arena con guijarros
    'ROCK2':     ('ROCK', ['granite', 'rock'], 0.75, 0.25, (0.86, 0.88, 0.94), 1),               # granito oscuro y frio
    'ROCK3':     ('ROCK', ['rock', 'moss'], 1.05, 0.35, (0.95, 1.00, 0.86), 2),         # roca con liquen
    'FOREST2':   ('FORESTFLOOR', ['forestfloor', 'needles'], 1.4, 0.5, (0.92, 0.86, 0.80), 1),  # pinocha
    'MOSS2':     ('MOSS', ['moss', 'forestfloor'], 1.1, 0.5, (1.02, 1.00, 0.84), 1),    # musgo con hojarasca
    'MUD2':      ('MUD', ['mud', 'forestfloor'], 1.05, 0.35, (0.92, 0.94, 0.86), 1),
    'BASALT2':   ('BASALT', ['basalt', 'gravel'], 1.1, 0.2, (1.04, 0.97, 0.95), 1),     # escoria rojiza
    'STREET2':   ('STREET', ['gravel', 'dirt'], 0.75, 0.15, (0.97, 0.95, 0.92), 1),     # calle con grava
}
# Capas nuevas a partir del estudio de juegos de la epoca (ICO, Shadow of the Colossus, GTA San
# Andreas). Solo se toman principios, ni un pixel: rasgos grandes y legibles a 128 px, poco ruido
# fino, roca con vetas curvas que fluyen, paredes de cortado en estratos claros con lineas oscuras
# finas estiradas a lo largo de la pared, tierra agrietada en poligonos grandes y hierba casi lisa.
NEW_LAYERS = ['ROCKFLOW', 'CLIFFBAND', 'CRACKED', 'MEADOW',
              # suelos propios de cada bioma (el Japon de los mitos)
              'SNOWPATCH', 'BAMBOOLEAF', 'MAPLELEAF', 'PETALGRASS', 'VOLCANICASH',
              # follaje de los arboles de bosque (game/ForestTree.h) y techo de hojas de los bosques
              # densos. Desde aqui hasta el final, capas que tambien van a cards_hi.hztex
              'SUGICARD', 'HINOKICARD', 'CANOPY']
# Texturas de los pinos del mod "Beautiful Nature" del usuario (tools/import_bn.py las deja en
# assets/textures/bn): una capa de tarjeta por PNG, BN_<NOMBRE>, en orden alfabetico.
BN_DIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'assets', 'textures', 'bn')
BN_LAYERS = ['BN_' + f[:-4].upper() for f in sorted(os.listdir(BN_DIR)) if f.lower().endswith('.png')] if os.path.isdir(BN_DIR) else []
NEW_LAYERS += BN_LAYERS
# Atlas pintado de los personajes (tools/bake_character.py lo pinta en assets/textures/characters/atlas.png
# con el mapeado UV de game/CharacterModel.cpp). Capa opaca, por UV, tambien en cards_hi.
CHAR_ATLAS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'assets', 'textures', 'characters', 'atlas.png')
if os.path.exists(CHAR_ATLAS): NEW_LAYERS += ['CHARACTER']
LAYERS = LAYERS + list(VARIANTS) + NEW_LAYERS
CARDS = {'LEAFCARD', 'NEEDLECARD', 'FRONDCARD', 'BLOSSOMCARD', 'GRASSCARD', 'MAPLECARD', 'BAMBOOCARD', 'FARBROAD', 'FARCONIFER',
         'CROWNCARD', 'CONIFERCARD', 'SUGICARD', 'HINOKICARD', 'CANOPY'} | set(BN_LAYERS)

def rng(seed): return np.random.default_rng(seed)

# ---------------------------------------------------------------- ruido repetible
def vnoise(period, seed):
    g = rng(seed).random((period, period))
    c = np.arange(S) * period / S
    i0 = np.floor(c).astype(int); f = c - i0
    f = f * f * (3 - 2 * f)
    i1 = (i0 + 1) % period
    # [y, x]
    a = g[np.ix_(i0, i0)]; b = g[np.ix_(i0, i1)]; cc = g[np.ix_(i1, i0)]; d = g[np.ix_(i1, i1)]
    fx = f[None, :]; fy = f[:, None]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (cc * (1 - fx) + d * fx) * fy

def fbm(period, octaves, seed, gain=0.5):
    s = np.zeros((S, S)); a = 1.0; n = 0.0
    for i in range(octaves):
        p = period * (2 ** i)
        if p > S: break
        s += a * vnoise(p, seed + i * 101); n += a; a *= gain
    return s / n

def stretched(px, py, octaves, seed):
    """ruido anisotropo (vetas): periodos distintos en x e y"""
    s = np.zeros((S, S)); a = 1.0; n = 0.0
    for i in range(octaves):
        gx, gy = min(px * 2 ** i, S), min(py * 2 ** i, S)
        g = rng(seed + i * 7).random((gy, gx))
        cx = np.arange(S) * gx / S; cy = np.arange(S) * gy / S
        x0 = np.floor(cx).astype(int); y0 = np.floor(cy).astype(int)
        fx = cx - x0; fy = cy - y0
        fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy)
        x1 = (x0 + 1) % gx; y1 = (y0 + 1) % gy
        v = (g[np.ix_(y0, x0)] * (1 - fx) + g[np.ix_(y0, x1)] * fx) * (1 - fy[:, None]) + \
            (g[np.ix_(y1, x0)] * (1 - fx) + g[np.ix_(y1, x1)] * fx) * fy[:, None]
        s += a * v; n += a; a *= 0.5
    return s / n

def worley(npts, seed, warp=0.0):
    """F1, F2 repetibles (distancia toroidal) normalizadas por el espaciado medio; 'warp'
    deforma las coordenadas (grietas irregulares en vez de poligonos)"""
    p = rng(seed).random((npts, 2)) * S
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    if warp > 0:
        x = (x + (fbm(4, 4, seed + 900) - 0.5) * warp) % S
        y = (y + (fbm(4, 4, seed + 901) - 0.5) * warp) % S
    f1 = np.full((S, S), 1e9, np.float32); f2 = np.full((S, S), 1e9, np.float32)
    for px, py in p:
        dx = np.abs(x - px); dx = np.minimum(dx, S - dx)
        dy = np.abs(y - py); dy = np.minimum(dy, S - dy)
        d = np.sqrt(dx * dx + dy * dy)
        f2 = np.where(d < f1, f1, np.minimum(f2, d))
        f1 = np.minimum(f1, d)
    sp = S / math.sqrt(npts)
    return f1 / sp, f2 / sp

def lerp(a, b, t): return a + (b - a) * t
def sstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1); return t * t * (3 - 2 * t)
def col(*c): return np.array(c, np.float32)
def mixc(c0, c1, t): return c0[None, None, :] * (1 - t[..., None]) + c1[None, None, :] * t[..., None]

# ---------------------------------------------------------------- dibujo repetible
class Canvas:
    """Lienzo 3x3 para dibujar trazos que cruzan los bordes y recortar el centro (tileable)"""
    def __init__(self, base):
        self.img = Image.fromarray((np.clip(np.tile(base, (3, 3, 1)), 0, 1) * 255).astype(np.uint8), 'RGB')
        self.d = ImageDraw.Draw(self.img)
    def line(self, x0, y0, x1, y1, c, w=1):
        for ox in (0, S, 2 * S):
            for oy in (0, S, 2 * S):
                self.d.line([(x0 + ox, y0 + oy), (x1 + ox, y1 + oy)], fill=c, width=w)
    def ellipse(self, cx, cy, rx, ry, c):
        for ox in (S,) if (rx < cx < S - rx and ry < cy < S - ry) else (0, S, 2 * S):
            for oy in (S,) if (rx < cx < S - rx and ry < cy < S - ry) else (0, S, 2 * S):
                self.d.ellipse([cx - rx + ox, cy - ry + oy, cx + rx + ox, cy + ry + oy], fill=c)
    def polygon(self, pts, c):
        for ox in (0, S, 2 * S):
            for oy in (0, S, 2 * S):
                self.d.polygon([(x + ox, y + oy) for x, y in pts], fill=c)
    def result(self, blur=0.0):
        im = self.img
        if blur > 0: im = im.filter(ImageFilter.GaussianBlur(blur))
        a = np.asarray(im.crop((S, S, 2 * S, 2 * S))).astype(np.float32) / 255.0
        return a

def tc(c): return tuple(int(max(0, min(1, v)) * 255) for v in c)

def blades(base, n, seed, cols, lmin, lmax, wmax=1, angle_spread=0.6, blur=0.35):
    r = rng(seed)
    cv = Canvas(base)
    n = int(n * K * K * 0.8)
    for i in range(n):
        x, y = r.random() * S, r.random() * S
        ang = -math.pi / 2 + (r.random() - 0.5) * 2 * angle_spread
        l = (lmin + (lmax - lmin) * r.random()) * K * 1.25
        c = cols[r.integers(len(cols))] * (0.85 + 0.3 * r.random())
        cv.line(x, y, x + math.cos(ang) * l, y + math.sin(ang) * l, tc(c), int(1 + r.integers(wmax)))
    return cv.result(blur)

# ---------------------------------------------------------------- capas
def pebbles(base, n, seed, cmin, cmax, rmin, rmax):
    r = rng(seed)
    cv = Canvas(base)
    n = int(n * K * K * 0.7)
    for i in range(n):
        x, y = r.random() * S, r.random() * S
        rx = max(0.8, (rmin + (rmax - rmin) * r.random() ** 2) * K * 1.4); ry = rx * (0.6 + 0.4 * r.random())
        c = lerp(cmin, cmax, r.random())
        cv.ellipse(x + 0.8, y + 0.8, rx, ry, tc(c * 0.55))       # sombra
        cv.ellipse(x, y, rx, ry, tc(c))
        cv.ellipse(x - rx * 0.3, y - ry * 0.3, rx * 0.45, ry * 0.4, tc(np.minimum(c * 1.25, 1)))  # brillo
    return cv.result(0.3)

def _bands(nb, warp_amp, slant, seed):
    """coordenada de estrato repetible: nb bandas por textura, onduladas y algo inclinadas
    (slant * nb / S debe ser entero para que siga repitiendo)"""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    w = (fbm(2, 4, seed) - 0.5) * S * warp_amp + (fbm(6, 3, seed + 1) - 0.5) * S * warp_amp * 0.25
    return (y + w + x * slant) * nb / S

def rockflow():
    """roca con vetas curvas que fluyen (arenisca/toba erosionada): bandas grandes, costuras finas
    oscuras, manchas amplias y muy poco ruido fino"""
    b = _bands(4, 0.30, 0.0, 301)
    v = 0.5 + 0.5 * np.sin(2 * np.pi * b + 0.5 * np.sin(2 * np.pi * 2 * b))
    f = np.mod(b * 3 + (fbm(4, 2, 305) - 0.5) * 0.5, 1.0)
    seam = sstep(0.08, 0.0, np.minimum(f, 1 - f)) * 0.8
    base = mixc(col(0.47, 0.43, 0.38), col(0.68, 0.63, 0.55), v * 0.65 + fbm(3, 3, 307) * 0.35)
    blot = fbm(2, 3, 309)
    base *= (0.82 + 0.3 * blot)[..., None] * (1 - 0.35 * seam)[..., None]
    return base, np.clip(v * 0.6 + blot * 0.4 - seam * 0.3, 0, 1)

def cliffband():
    """pared de cortado: muchos estratos claros de grosor variable, lineas oscuras finas entre
    ellos, ondulados; grietas verticales cortas"""
    nb = 16
    b = _bands(nb, 0.22, 0.0, 321)
    b = b + 0.25 * np.sin(2 * np.pi * b / 2)            # grosores irregulares
    lay = rng(323).random(nb)[np.floor(b).astype(int) % nb]
    f = np.mod(b, 1.0)
    line = sstep(0.12, 0.0, f) * 0.8 + sstep(0.92, 1.0, f) * 0.4
    base = mixc(col(0.50, 0.48, 0.43), col(0.76, 0.73, 0.66), lay * 0.75 + fbm(4, 3, 325) * 0.25)
    vcr = sstep(0.80, 0.92, stretched(14, 2, 2, 327)) * sstep(0.45, 0.7, fbm(4, 2, 329))
    base *= (1 - 0.5 * line)[..., None] * (1 - 0.35 * vcr)[..., None] * (0.85 + 0.25 * fbm(2, 2, 331))[..., None]
    return base, np.clip(lay * 0.7 + 0.3 - line * 0.4 - vcr * 0.3, 0, 1)

def cracked():
    """tierra seca agrietada: poligonos grandes con el borde algo levantado y grietas hondas"""
    f1, f2 = worley(11, 341, 14.0); g1, g2 = worley(60, 343, 6.0)
    crack = sstep(0.07, 0.0, f2 - f1); fine = sstep(0.03, 0.0, g2 - g1) * 0.5
    edge = sstep(0.25, 0.02, f2 - f1)                    # borde de cada placa, levantado y claro
    base = mixc(col(0.50, 0.45, 0.37), col(0.64, 0.58, 0.48), fbm(3, 3, 345))
    base *= (0.9 + 0.18 * edge)[..., None] * (1 - 0.65 * crack)[..., None] * (1 - 0.25 * fine)[..., None]
    return base, np.clip(0.75 - crack * 0.7 - fine * 0.2 + edge * 0.15, 0, 1)

def coralsand():
    n = fbm(8, 5, 121)
    base = mixc(col(0.84, 0.80, 0.70), col(0.96, 0.94, 0.88), n)
    base *= (0.94 + 0.08 * rng(122).random((S, S)))[..., None]
    return pebbles(base, 140, 123, col(0.85, 0.76, 0.72), col(1.0, 0.96, 0.92), 0.8, 2.5), n

# ---------------------------------------------------------------- terreno (ver docs/guia_texturas.md)
# Rehecho a partir del estudio de juegos de la epoca: rasgos de escala media que se leen, 3-5 tonos
# por material, pincelada en vez de ruido. Las fotos CC0 solo aportan grano (ver DESIGN).
from scipy.ndimage import map_coordinates

def warp2(f, amp, seed, period=3):
    """deforma un campo repetible con un desplazamiento de ruido (remolinos, bordes rotos)"""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    dx = (fbm(period, 4, seed) - 0.5) * amp; dy = (fbm(period, 4, seed + 1) - 0.5) * amp
    return map_coordinates(f, [(y + dy) % S, (x + dx) % S], order=1, mode='grid-wrap')

def ramp(t, stops):
    """paleta por tramos: stops = [(posicion, color), ...] ordenados"""
    t = np.clip(t, 0.0, 1.0)
    out = np.zeros(t.shape + (3,), np.float32)
    for (p0, c0), (p1, c1) in zip(stops[:-1], stops[1:]):
        k = np.clip((t - p0) / max(p1 - p0, 1e-6), 0, 1)
        sel = (t >= p0) & (t <= p1)
        out[sel] = (c0[None, :] * (1 - k[..., None]) + c1[None, :] * k[..., None])[sel]
    return out

def worley_id(npts, seed, warp=0.0):
    """F1, F2, indice de la celda y desplazamiento al centro (repetible): facetas y cojines"""
    p = rng(seed).random((npts, 2)) * S
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    if warp > 0:
        x = (x + (fbm(4, 4, seed + 900) - 0.5) * warp) % S
        y = (y + (fbm(4, 4, seed + 901) - 0.5) * warp) % S
    f1 = np.full((S, S), 1e9, np.float32); f2 = np.full((S, S), 1e9, np.float32)
    idx = np.zeros((S, S), np.int32); ox = np.zeros((S, S), np.float32); oy = np.zeros((S, S), np.float32)
    for i, (px, py) in enumerate(p):
        dx = x - px; dx = dx - S * np.round(dx / S)
        dy = y - py; dy = dy - S * np.round(dy / S)
        d = np.sqrt(dx * dx + dy * dy)
        closer = d < f1
        f2 = np.where(closer, f1, np.minimum(f2, d))
        idx = np.where(closer, i, idx); ox = np.where(closer, dx, ox); oy = np.where(closer, dy, oy)
        f1 = np.minimum(f1, d)
    return f1, f2, idx, ox, oy

def strokes(base, n, seed, colfn, lmin, lmax, ang, spread, wmax=1, blur=0.45, density=None):
    """pinceladas cortas: colfn(x, y, r) da el color de cada trazo (sigue las manchas de debajo)"""
    r = rng(seed)
    cv = Canvas(base)
    for _ in range(n):
        x, y = r.random() * S, r.random() * S
        if density is not None and r.random() > density[int(y) % S, int(x) % S]: continue
        a = ang + (r.random() - 0.5) * 2 * spread
        l = lmin + (lmax - lmin) * r.random()
        cv.line(x, y, x + math.cos(a) * l, y + math.sin(a) * l, tc(colfn(x, y, r)), int(1 + r.integers(wmax)))
    return cv.result(blur)

def litter(base, n, seed, shape, cols, weights, rmin, rmax, density=None, shadow=0.45):
    """hojas caidas con su sombra: shape = 'lance' (bambu), 'star' (arce), 'oval' (haya), 'petal'"""
    r = rng(seed)
    cv = Canvas(base)
    w = np.array(weights, np.float32); w /= w.sum()
    for _ in range(n):
        x, y = r.random() * S, r.random() * S
        if density is not None and r.random() > density[int(y) % S, int(x) % S]: continue
        R = rmin + (rmax - rmin) * r.random(); a = r.random() * 2 * math.pi
        c = cols[r.choice(len(cols), p=w)] * (0.85 + 0.3 * r.random())
        if shape == 'lance':
            L, Wd = R, R * 0.16
            pts = [(-L / 2, 0), (-L * 0.1, -Wd), (L / 2, 0), (-L * 0.1, Wd)]
        elif shape == 'star':
            pts = []
            for k in range(10):
                rr = R if k % 2 == 0 else R * 0.45
                t = k * math.pi / 5
                pts.append((math.cos(t) * rr, math.sin(t) * rr))
        elif shape == 'petal':
            pts = [(math.cos(t) * R, math.sin(t) * R * 0.6) for t in np.linspace(0, 2 * math.pi, 7)[:-1]]
        else:
            pts = [(math.cos(t) * R, math.sin(t) * R * 0.55) for t in np.linspace(0, 2 * math.pi, 9)[:-1]]
        ca, sa = math.cos(a), math.sin(a)
        P = [(x + px * ca - py * sa, y + px * sa + py * ca) for px, py in pts]
        if shadow > 0:
            cv.polygon([(px + 1.0, py + 1.0) for px, py in P], tc(c * (1 - shadow) * 0.6))
        cv.polygon(P, tc(np.minimum(c, 1)))
    return cv.result(0.35)

def cushions(npts, seed, warp=6.0):
    """cojines redondeados (musgo, nieve, matas): altura en cupula por celda e iluminacion"""
    f1, f2, idx, ox, oy = worley_id(npts, seed, warp)
    rad = np.maximum((f1 + f2) * 0.5, 1e-3)
    h = np.sqrt(np.clip(1 - (f1 / rad) ** 2, 0, 1))
    # luz desde arriba-izquierda: la cara que mira a la luz es la de desplazamiento (-,-)
    lit = np.clip(0.5 - 0.5 * (ox + oy) / (rad * 1.414), 0, 1)
    return h, lit, sstep(0.08, 0.0, f2 - f1)

# ---- hierba y praderas
GR_SHADE, GR_MID, GR_SUN, GR_TIP = col(0.09, 0.19, 0.07), col(0.20, 0.34, 0.10), col(0.38, 0.49, 0.14), col(0.56, 0.60, 0.26)

def grass():
    """hierba de verano: zonas de sol amarillo verdosas, matas y sombra verde azulada, a pincel"""
    L = fbm(2, 4, 1); M = fbm(6, 3, 2)
    tone = np.clip(0.15 + 0.85 * (0.55 * L + 0.45 * M), 0, 1)
    stops = [(0.0, GR_SHADE), (0.4, GR_MID), (0.75, GR_SUN), (1.0, GR_TIP)]
    base = ramp(tone, stops)
    def c(x, y, r):
        t = tone[int(y) % S, int(x) % S] + (r.random() - 0.45) * 0.45
        return ramp(np.array([t]), stops)[0]
    t = strokes(base, 5200, 3, c, 3.0, 7.0, -math.pi / 2, 0.55, wmax=2, blur=0.5)
    return t, np.clip(tone * 0.7 + fbm(16, 2, 4) * 0.3, 0, 1)

def meadow():
    """pradera casi lisa (colinas de la epoca): verde con manchas amplias y trazos muy suaves"""
    L = fbm(2, 3, 351)
    stops = [(0.0, col(0.17, 0.29, 0.09)), (0.6, col(0.26, 0.39, 0.12)), (1.0, col(0.36, 0.46, 0.15))]
    base = ramp(L, stops)
    def c(x, y, r):
        return ramp(np.array([L[int(y) % S, int(x) % S] + (r.random() - 0.5) * 0.2]), stops)[0]
    t = strokes(base, 1600, 352, c, 3.0, 6.0, -math.pi / 2, 0.5, blur=0.8)
    return t, np.clip(0.5 + (L - 0.5) * 0.6, 0, 1)

def grass_bare():
    """pradera con calvas: claros de tierra seca y hierba agostada entre la verde"""
    t, h = grass()
    bare = sstep(0.62, 0.68, warp2(fbm(6, 4, 361), 12, 362))
    dry = sstep(0.5, 0.62, warp2(fbm(5, 3, 363), 14, 364)) * (1 - bare)
    soil = ramp(fbm(8, 3, 365), [(0.0, col(0.30, 0.23, 0.14)), (1.0, col(0.46, 0.37, 0.24))])
    soil = pebbles(soil, 60, 366, col(0.30, 0.27, 0.22), col(0.55, 0.50, 0.42), 0.8, 2.0)
    straw = t.mean(-1, keepdims=True) * np.array([1.32, 1.22, 0.82], np.float32)
    t = t * (1 - dry[..., None] * 0.6) + straw * (dry[..., None] * 0.6)
    t = t * (1 - bare[..., None]) + soil * bare[..., None]
    return t, np.clip(h * (1 - bare * 0.6), 0, 1)

def petalgrass():
    """hierba bajo los cerezos: petalos rosas a la deriva, amontonados en remolinos"""
    t, h = grass()
    t = t * 0.92 + 0.04
    drift = sstep(0.5, 0.78, warp2(fbm(6, 4, 371), 14, 372))
    t = litter(t, 1300, 373, 'petal', [col(0.93, 0.66, 0.74), col(0.97, 0.78, 0.84), col(0.85, 0.55, 0.65), col(0.99, 0.90, 0.92)],
               [4, 3, 2, 1], 1.2, 2.0, density=0.04 + 0.96 * drift, shadow=0.25)
    return t, np.clip(h * 0.7 + drift * 0.3, 0, 1)

def drygrass():
    """paja dorada peinada por el viento (susuki, altiplano): trazos largos y huecos oscuros"""
    L = fbm(2, 4, 11); M = fbm(8, 3, 12)
    tone = np.clip(0.55 * L + 0.45 * M, 0, 1)
    stops = [(0.0, col(0.26, 0.21, 0.11)), (0.35, col(0.46, 0.39, 0.21)), (0.7, col(0.62, 0.54, 0.31)), (1.0, col(0.78, 0.70, 0.46))]
    base = ramp(tone * 0.6, stops)
    def c(x, y, r):
        return ramp(np.array([tone[int(y) % S, int(x) % S] * 0.5 + 0.35 + (r.random() - 0.4) * 0.5]), stops)[0]
    t = strokes(base, 4600, 13, c, 7.0, 14.0, -math.pi * 0.62, 0.22, wmax=2, blur=0.45)
    return t, np.clip(tone * 0.6 + M * 0.4, 0, 1)

# ---- tierra y caminos
def dirt():
    """tierra de camino (ocre claro) con manchas pardas de borde roto y guijarros sueltos"""
    n = fbm(3, 4, 21)
    base = ramp(n, [(0.0, col(0.46, 0.36, 0.23)), (1.0, col(0.62, 0.51, 0.35))])
    s1 = sstep(0.58, 0.68, warp2(fbm(8, 4, 22), 12, 23))
    s2 = sstep(0.60, 0.70, warp2(fbm(14, 3, 24), 8, 25)) * (1 - s1)
    base = base * (1 - s1[..., None] * 0.45) + col(0.30, 0.22, 0.14) * (s1[..., None] * 0.45)
    base = base * (1 - s2[..., None] * 0.3) + col(0.38, 0.29, 0.19) * (s2[..., None] * 0.3)
    t = pebbles(base, 140, 26, col(0.26, 0.22, 0.17), col(0.58, 0.52, 0.42), 0.7, 2.0)
    return t, np.clip(0.6 - s1 * 0.3 + n * 0.3, 0, 1)

def dirt_stony():
    """suelo pedregoso: la misma tierra cubierta de cantos"""
    t, h = dirt()
    t = pebbles(t * 0.95, 520, 27, col(0.30, 0.28, 0.25), col(0.62, 0.60, 0.55), 0.9, 3.2)
    return t, np.clip(h * 0.5 + fbm(16, 2, 28) * 0.5, 0, 1)

def street():
    """calle de tierra apisonada de Edo: arena gris parda, manchas de humedad, gravilla y rodadas"""
    n = fbm(4, 4, 391)
    base = ramp(n, [(0.0, col(0.50, 0.45, 0.37)), (1.0, col(0.62, 0.57, 0.48))])
    s1 = sstep(0.60, 0.66, warp2(fbm(6, 4, 392), 16, 393))
    base = base * (1 - s1[..., None] * 0.35) + col(0.34, 0.30, 0.25) * (s1[..., None] * 0.35)
    base = pebbles(base, 200, 394, col(0.38, 0.36, 0.32), col(0.64, 0.62, 0.57), 0.6, 1.8)
    rut = stretched(8, 64, 3, 395)
    base *= (0.95 + 0.07 * rut)[..., None]
    return base, np.clip(n * 0.6 + 0.2 - s1 * 0.2, 0, 1)

def sand():
    """arena de playa: rizos suaves, manchas humedas y conchas"""
    n = fbm(6, 4, 31); w = fbm(4, 3, 32)
    y = np.arange(S)[:, None] * np.ones((1, S))
    x = np.arange(S)[None, :] * np.ones((S, 1))
    ripple = 0.5 + 0.5 * np.sin((y + w * 60 + fbm(8, 2, 36) * 10) * 2 * math.pi / 8 + np.sin(x * 2 * math.pi / S) * 2)
    ripple = 0.5 + (ripple - 0.5) * sstep(0.25, 0.7, fbm(3, 3, 37))
    base = ramp(n * 0.6 + ripple * 0.4, [(0.0, col(0.66, 0.58, 0.42)), (1.0, col(0.84, 0.77, 0.60))])
    damp = sstep(0.6, 0.7, warp2(fbm(3, 3, 33), 20, 34))
    base = base * (1 - damp[..., None] * 0.25)
    base = pebbles(base, 40, 35, col(0.80, 0.74, 0.66), col(0.98, 0.95, 0.90), 0.6, 1.4)
    return base, np.clip(ripple * 0.5 + n * 0.5, 0, 1)

def mud():
    """barro de marisma: pardo gris oscuro, charcos claros que reflejan el cielo, restos de juncos"""
    n = fbm(4, 4, 111)
    base = ramp(n, [(0.0, col(0.13, 0.11, 0.09)), (1.0, col(0.27, 0.23, 0.18))])
    pud = sstep(0.58, 0.68, warp2(fbm(4, 4, 112), 18, 113))
    base = base * (1 - pud[..., None] * 0.45) + col(0.30, 0.33, 0.35) * (pud[..., None] * 0.45)
    def c(x, y, r): return col(0.36, 0.32, 0.22) * (0.7 + 0.5 * r.random())
    t = strokes(base, 110, 114, c, 4.0, 10.0, 0.0, math.pi, blur=0.4, density=1 - pud)
    return t, np.clip(0.55 - pud * 0.45 + n * 0.3, 0, 1)

# ---- suelos de bosque (el Japon de los mitos)
def forestfloor():
    """suelo de cedros y hayas: tierra oscura, agujas pardo rojizas, hojas y manchas de musgo"""
    n = fbm(3, 4, 91)
    base = ramp(n, [(0.0, col(0.10, 0.07, 0.05)), (1.0, col(0.22, 0.15, 0.09))])
    mossm = sstep(0.55, 0.63, warp2(fbm(4, 4, 92), 16, 93))
    h, lit, _ = cushions(140, 94, 6.0)
    h, lit = wblur(h, 1.0), wblur(lit, 1.2)
    mosscol = ramp(h * 0.6 + lit * 0.4, [(0.0, col(0.10, 0.17, 0.05)), (1.0, col(0.32, 0.43, 0.12))])
    dens = 0.25 + 0.75 * sstep(0.3, 0.7, fbm(5, 3, 95))
    def c(x, y, r): return lerp(col(0.26, 0.16, 0.09), col(0.46, 0.31, 0.17), r.random())
    t = strokes(base, 3400, 96, c, 2.5, 5.0, 0.0, math.pi, blur=0.35, density=dens * (1 - mossm))
    t = litter(t, 260, 97, 'oval', [col(0.40, 0.24, 0.11), col(0.55, 0.36, 0.15), col(0.30, 0.18, 0.09)], [3, 2, 2], 1.6, 3.0,
               density=(1 - mossm) * dens)
    t = t * (1 - mossm[..., None]) + mosscol * mossm[..., None]
    return t, np.clip(n * 0.4 + mossm * h * 0.4 + 0.2, 0, 1)

def bambooleaf():
    """bambusal: hojas largas y palidas de bambu sobre tierra oscura, en capas"""
    n = fbm(3, 4, 401)
    base = ramp(n, [(0.0, col(0.12, 0.09, 0.06)), (1.0, col(0.22, 0.17, 0.10))])
    t = litter(base, 680, 402, 'lance', [col(0.56, 0.49, 0.30), col(0.47, 0.40, 0.23), col(0.64, 0.59, 0.40), col(0.40, 0.42, 0.24)],
               [4, 3, 2, 1], 9.0, 17.0, shadow=0.5)
    return t, np.clip(t.mean(-1) * 1.6, 0, 1)

def mapleleaf():
    """otono: alfombra de hojas de arce rojas, naranjas y amarillas sobre hojarasca parda"""
    n = fbm(3, 4, 411)
    base = ramp(n, [(0.0, col(0.14, 0.08, 0.05)), (1.0, col(0.28, 0.16, 0.08))])
    warm = sstep(0.3, 0.7, fbm(3, 3, 412))
    t = litter(base, 1500, 413, 'star', [col(0.58, 0.13, 0.07), col(0.72, 0.32, 0.09), col(0.76, 0.58, 0.16), col(0.38, 0.20, 0.10)],
               [4, 4, 2, 3], 2.4, 4.2, shadow=0.5)
    t = t * (0.9 + 0.2 * warm)[..., None]
    return t, np.clip(t.mean(-1) * 1.8, 0, 1)

def moss():
    """musgo de jardin (koke): cojines aterciopelados con luz arriba y borde oscuro, dos escalas"""
    h1, l1, e1 = cushions(22, 101, 16.0); h2, l2, e2 = cushions(90, 102, 8.0)
    h1, l1, h2, l2 = wblur(h1, 2.0), wblur(l1, 2.5), wblur(h2, 1.0), wblur(l2, 1.2)
    v = 0.5 * (h1 * 0.4 + l1 * 0.6) + 0.5 * (h2 * 0.4 + l2 * 0.6) - 0.08 * wblur(e1, 1.0)
    v = np.clip(v + (wblur(rng(104).random((S, S)), 0.6) - 0.5) * 0.12, 0, 1)
    base = ramp(v, [(0.0, col(0.06, 0.12, 0.03)), (0.4, col(0.15, 0.27, 0.06)), (0.75, col(0.28, 0.42, 0.10)),
                    (1.0, col(0.44, 0.55, 0.17))])
    return base, np.clip(h1 * 0.5 + h2 * 0.5, 0, 1)

# ---- rocas
def rock(c0=None, seed=41, lichen=True):
    """granito con musgo: remolinos claros y oscuros, vetas oscuras que siguen el flujo, liquen
    verde azulado en lo hundido y alguna grieta grande"""
    f = fbm(2, 5, seed)
    f = warp2(f, S * 0.6, seed + 10, 2)
    f = warp2(f, S * 0.2, seed + 20, 5)
    tone = sstep(0.22, 0.78, f)
    # vetas: algunos contornos del campo deformado, oscuros y que siguen el flujo
    vein = sstep(0.2, 0.0, np.abs(np.sin(math.pi * f * 5))) * sstep(0.45, 0.65, fbm(3, 3, seed + 3)) * (1.1 - tone)
    base = ramp(tone, [(0.0, col(0.13, 0.15, 0.13)), (0.35, col(0.33, 0.35, 0.31)), (0.72, col(0.54, 0.55, 0.51)),
                       (1.0, col(0.72, 0.72, 0.68))])
    base *= (1 - 0.6 * np.clip(vein, 0, 1))[..., None]
    if lichen:
        lm = sstep(0.5, 0.68, fbm(4, 3, seed + 5)) * (1 - tone)
        base = base * (1 - lm[..., None] * 0.7) + col(0.24, 0.33, 0.25) * (lm[..., None] * 0.7)
    f1, f2 = worley(4, seed + 7, 40.0)
    crack = sstep(0.035, 0.0, f2 - f1) * sstep(0.4, 0.6, fbm(3, 2, seed + 8))
    base *= (1 - 0.45 * crack)[..., None]
    return base, np.clip(tone * 0.75 - vein * 0.15 - crack * 0.3 + 0.12, 0, 1)

def basalt():
    """roca en facetas (basalto/andesita): bloques angulosos, cada cara de un tono, aristas oscuras"""
    f1, f2, idx, ox, oy = worley_id(30, 81, 3.0)
    r = rng(82); shade = r.random(30); ang = r.random(30) * 2 * math.pi
    sp = S / math.sqrt(30)
    facet = shade[idx] * 0.6 + 0.35 * (ox * np.cos(ang[idx]) + oy * np.sin(ang[idx])) / sp + 0.2
    edge = sstep(0.07, 0.0, (f2 - f1) / sp)
    base = ramp(np.clip(facet, 0, 1), [(0.0, col(0.09, 0.09, 0.09)), (0.6, col(0.22, 0.21, 0.20)), (1.0, col(0.36, 0.34, 0.32))])
    base *= (1 - 0.6 * edge)[..., None] * (0.92 + 0.12 * fbm(16, 2, 83))[..., None]
    return base, np.clip(facet * 0.7 - edge * 0.4 + 0.2, 0, 1)

def volcanicash():
    """volcan: arena negra fina con rizos, escoria rojiza y manchas de ceniza gris"""
    n = fbm(6, 4, 421); w = fbm(3, 3, 422)
    y = np.arange(S)[:, None] * np.ones((1, S))
    rip = 0.5 + 0.5 * np.sin((y + w * 56 + fbm(8, 2, 426) * 10) * 2 * math.pi / 9)
    rip = 0.5 + (rip - 0.5) * sstep(0.2, 0.7, fbm(3, 3, 427))
    base = ramp(n * 0.7 + rip * 0.3, [(0.0, col(0.06, 0.055, 0.05)), (1.0, col(0.17, 0.155, 0.14))])
    ash = sstep(0.6, 0.68, warp2(fbm(4, 3, 423), 18, 424))
    base = base * (1 - ash[..., None] * 0.5) + col(0.33, 0.31, 0.29) * (ash[..., None] * 0.5)
    base = pebbles(base, 220, 425, col(0.24, 0.11, 0.07), col(0.46, 0.24, 0.14), 0.8, 2.6)
    return base, np.clip(n * 0.5 + rip * 0.3 + 0.1, 0, 1)

def strata():
    """estratos de costa (arenisca y lutita): capas de grosor irregular ocre, beis y gris"""
    nb = 9
    b = _bands(nb, 0.25, 0.0, 51)
    b = b + 0.3 * np.sin(2 * np.pi * b / 3)
    pal = [col(0.50, 0.42, 0.32), col(0.63, 0.54, 0.41), col(0.42, 0.37, 0.31), col(0.71, 0.63, 0.49), col(0.56, 0.47, 0.35),
           col(0.47, 0.44, 0.40), col(0.66, 0.57, 0.43), col(0.53, 0.45, 0.36), col(0.60, 0.55, 0.47)]
    idx = np.floor(b).astype(int) % nb
    base = np.stack([np.choose(idx, [p[i] for p in pal]) for i in range(3)], -1).astype(np.float32)
    base = base * 0.7 + base.reshape(-1, 3).mean(0) * 0.3
    fr = np.mod(b, 1.0)
    base *= (0.82 + 0.22 * sstep(0.0, 0.3, fr) - 0.25 * sstep(0.9, 1.0, fr))[..., None]
    pits = sstep(0.22, 0.05, worley(90, 54)[0])
    base *= (1 - 0.3 * pits)[..., None] * (0.88 + 0.2 * fbm(3, 3, 55))[..., None]
    return base, np.clip(fr * 0.5 + 0.3 - pits * 0.3, 0, 1)

def limestone():
    """caliza del karst: gris palido, surcos verticales de disolucion, alveolos y liquen negro"""
    n = fbm(3, 4, 61)
    base = ramp(n, [(0.0, col(0.58, 0.58, 0.54)), (1.0, col(0.82, 0.81, 0.77))])
    groove = sstep(0.62, 0.8, stretched(18, 2, 3, 62))
    pits = sstep(0.12, 0.03, worley(70, 63, 8.0)[0]) * 0.6
    black = sstep(0.55, 0.72, stretched(10, 1, 3, 64)) * sstep(0.45, 0.65, fbm(4, 3, 65))
    base *= (1 - 0.35 * groove)[..., None] * (1 - 0.4 * pits)[..., None]
    base = base * (1 - black[..., None] * 0.55) + col(0.16, 0.16, 0.15) * (black[..., None] * 0.55)
    return base, np.clip(n * 0.6 - groove * 0.3 - pits * 0.3 + 0.3, 0, 1)

# ---- nieve
def snow():
    """nieve: blanco casi puro, ondulaciones suaves gris azuladas y pequenas copas de sol"""
    u = fbm(2, 4, 71)
    h, lit, _ = cushions(46, 72, 12.0)
    h = wblur(h, 1.5); lit = wblur(lit, 2.0)
    v = 0.6 * u + 0.4 * (lit * 0.7 + h * 0.3)
    base = ramp(v, [(0.0, col(0.66, 0.72, 0.84)), (0.55, col(0.86, 0.89, 0.95)), (1.0, col(0.98, 0.985, 1.0))])
    sp = rng(73).random((S, S)) > 0.997
    base[sp] = 1.0
    return base, np.clip(u * 0.6 + h * 0.4, 0, 1)

def snowpatch():
    """nieve que se funde: tierra y hierba parda asomando en manchas de borde moteado"""
    t, h = snow()
    m = warp2(fbm(7, 4, 431), 10, 432) + (fbm(24, 2, 433) - 0.5) * 0.3
    patch = sstep(0.62, 0.67, m)
    soil = ramp(fbm(8, 3, 434), [(0.0, col(0.30, 0.25, 0.18)), (0.6, col(0.42, 0.35, 0.24)), (1.0, col(0.52, 0.46, 0.32))])
    flecks = (rng(435).random((S, S)) > 0.96) & (patch > 0.5)
    soil[flecks] = soil[flecks] * 0.4 + 0.5
    t = t * (1 - patch[..., None]) + soil * patch[..., None]
    return t, np.clip(h * (1 - patch) + 0.2 * patch, 0, 1)

def bark():
    v = stretched(24, 2, 4, 131)   # vetas verticales
    base = mixc(col(0.22, 0.16, 0.12), col(0.42, 0.34, 0.27), v)
    f1, f2 = worley(28, 132)
    # fisuras alargadas: worley estirado en y
    fis = sstep(0.12, 0.0, np.abs(stretched(32, 1, 2, 133) - 0.5))
    base *= (1 - 0.65 * fis)[..., None]
    base *= (0.85 + 0.3 * fbm(8, 3, 134))[..., None]
    return base, v

def leaves():
    base = np.zeros((S, S, 3)) + col(0.06, 0.11, 0.05)
    r = rng(141)
    cv = Canvas(base)
    greens = [col(0.16, 0.28, 0.10), col(0.24, 0.38, 0.13), col(0.32, 0.46, 0.16), col(0.42, 0.54, 0.22), col(0.20, 0.32, 0.14)]
    for i in range(int(1600 * K * K * 0.8)):
        x, y = r.random() * S, r.random() * S
        L = (4 + r.random() * 6) * K * 1.25; Wd = L * (0.35 + 0.2 * r.random()); a = r.random() * math.pi * 2
        ca, sa = math.cos(a), math.sin(a)
        pts = [(x + ca * L, y + sa * L), (x - sa * Wd, y + ca * Wd), (x - ca * L * 0.6, y - sa * L * 0.6), (x + sa * Wd, y - ca * Wd)]
        k = min(len(greens) - 1, int(r.random() ** 0.8 * len(greens)))
        cv.polygon(pts, tc(greens[k] * (0.85 + 0.3 * r.random())))
    t = cv.result(0.3)
    return t, np.clip(t.mean(-1) * 2.5, 0, 1)

def needles():
    n = fbm(4, 4, 151)
    base = mixc(col(0.05, 0.10, 0.08), col(0.10, 0.18, 0.13), n)
    r = rng(152)
    cv = Canvas(base)
    for c in range(int(260 * K * K)):
        cx, cy = r.random() * S, r.random() * S
        cc = lerp(col(0.12, 0.24, 0.18), col(0.24, 0.40, 0.28), r.random())
        for k in range(9):
            a = r.random() * math.pi * 2; l = (4 + r.random() * 6) * K * 1.3
            cv.line(cx, cy, cx + math.cos(a) * l, cy + math.sin(a) * l, tc(cc * (0.8 + 0.4 * r.random())), 1)
    t = cv.result(0.25)
    return t, np.clip(t.mean(-1) * 3, 0, 1)

def brick():
    y, x = np.mgrid[0:S, 0:S]
    rowh = S // 8; row = y // rowh
    off = (row % 2) * (S // 8)
    bw = S // 4
    bx = (x + off) % bw; by = y % rowh
    bid = ((x + off) // bw) + row * 7
    r = rng(161).random(256)
    tint = r[bid % 256]
    n = fbm(8, 5, 162)
    base = mixc(col(0.42, 0.38, 0.33), col(0.62, 0.57, 0.50), np.clip(tint * 0.6 + n * 0.4, 0, 1))
    edge = np.minimum(np.minimum(bx, bw - 1 - bx), np.minimum(by, rowh - 1 - by)).astype(np.float32)
    edge += fbm(32, 2, 163) * 1.5
    mortar = sstep(1.6, 0.6, edge)
    base = base * (1 - mortar[..., None]) + col(0.24, 0.22, 0.20) * mortar[..., None]
    base *= (0.9 + 0.15 * sstep(0, 3, edge))[..., None]
    return base, 1 - mortar

def flowers():
    t, h = grass()
    r = rng(171)
    mask = Image.new('L', (3 * S, 3 * S), 0)
    md = ImageDraw.Draw(mask)
    cv = Canvas(t)
    for i in range(int(700 * K * K)):
        x, y = r.random() * S, r.random() * S; rr = max(0.9, (1.2 + r.random() * 1.8) * K * 1.3)
        for ox in (0, S, 2 * S):
            for oy in (0, S, 2 * S):
                md.ellipse([x - rr + ox, y - rr + oy, x + rr + ox, y + rr + oy], fill=255)
        cv.ellipse(x, y, rr, rr, tc(col(0.95, 0.95, 0.92)))
    m = np.asarray(mask.crop((S, S, 2 * S, 2 * S))).astype(np.float32) / 255.0
    return cv.result(0.3), m

def ashred():
    n = fbm(4, 6, 181); s = fbm(8, 4, 182)
    base = mixc(col(0.46, 0.20, 0.12), col(0.66, 0.36, 0.20), n)
    base = np.where((s > 0.64)[..., None], base * 0.3 + col(0.86, 0.78, 0.34) * 0.7, base)  # costra de azufre
    base = np.where((s < 0.2)[..., None], base * 0.5 + col(0.86, 0.84, 0.80) * 0.5, base)   # sales blancas
    return pebbles(base, 90, 183, col(0.30, 0.16, 0.10), col(0.50, 0.30, 0.20), 1, 3), n

def cloth():
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    weave = 0.5 + 0.25 * np.sin(x * 2 * math.pi / 4) * np.sign(np.sin(y * 2 * math.pi / 8)) + 0.25 * np.sin(y * 2 * math.pi / 4)
    n = fbm(8, 4, 191)
    base = np.zeros((S, S, 3)) + (0.80 + 0.12 * weave[..., None] + 0.10 * (n[..., None] - 0.5))
    fib = stretched(128, 8, 2, 192)
    base *= (0.94 + 0.1 * fib)[..., None]
    return base, weave

def wood():
    v = stretched(4, 48, 4, 201)
    y = np.arange(S)[:, None] * np.ones((1, S))
    plank = (y % (S // 4))
    base = mixc(col(0.30, 0.20, 0.12), col(0.50, 0.36, 0.22), v)
    base *= (1 - 0.6 * sstep(2.0, 0.5, np.minimum(plank, S // 4 - 1 - plank)))[..., None]
    return base, v


# ---------------------------------------------------------------- arquitectura de Edo
def kawara():
    """Tejado de teja ibushi (gris plata): canales y cobijas en columnas (8 por repeticion), hiladas
    solapadas en filas (6) con la sombra del borde inferior de cada teja"""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    cw = S / 8.0; rh = S / 6.0
    u = (x % cw) / cw                         # 0..1 a traves de una columna (canal + cobija)
    cov = sstep(0.62, 0.74, u) * sstep(1.0, 0.88, u)   # cobija redonda (maru-gawara) sobre el canal
    roundness = np.sin(np.clip((u - 0.62) / 0.38, 0, 1) * math.pi)
    trough = 0.5 + 0.5 * np.cos((u / 0.62) * math.pi * 2) * (1 - cov)
    row = np.floor(y / rh); fr = (y % rh) / rh
    lip = sstep(0.80, 0.97, fr)               # borde de la teja de arriba
    tint = rng(321).random(64)[((row * 8 + np.floor(x / cw)) % 64).astype(int)]
    n = fbm(8, 4, 322)
    base = mixc(col(0.24, 0.26, 0.29), col(0.36, 0.38, 0.41), np.clip(tint * 0.5 + n * 0.5, 0, 1))
    shade = 0.78 + 0.18 * trough * (1 - cov) + cov * (0.75 + 0.45 * roundness) - 0.35 * lip * (1 - cov)
    shade -= 0.45 * sstep(0.05, 0.0, np.abs(u - 0.62)) + 0.35 * sstep(0.05, 0.0, np.abs(u - 1.0) % 1.0)
    base *= np.clip(shade, 0.25, 1.4)[..., None]
    moss = fbm(16, 3, 323)
    base = np.where((moss > 0.74)[..., None] & (cov < 0.5)[..., None], base * 0.6 + col(0.32, 0.34, 0.22) * 0.4, base)
    return base, np.clip(cov * roundness * 0.8 + 0.2 - lip * 0.2, 0, 1)

def plaster():
    """Enlucido de cal (shikkui): blanco roto, manchas suaves y churretes de lluvia"""
    n = fbm(4, 6, 331)
    base = mixc(col(0.80, 0.79, 0.74), col(0.90, 0.89, 0.85), n)
    streak = stretched(48, 2, 3, 332)
    base *= (0.94 + 0.08 * streak)[..., None]
    stain = fbm(8, 3, 333)
    base = np.where((stain > 0.7)[..., None], base * 0.9 + col(0.62, 0.60, 0.52) * 0.1, base)
    return base, n * 0.3 + 0.5

def namako():
    """Namako-kabe: losetas grises en diagonal con juntas de cal en relieve (almacenes y muros)"""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    d = S / 4.0
    a = ((x + y) % d) / d; b = ((x - y) % d) / d
    ja = np.minimum(a, 1 - a); jb = np.minimum(b, 1 - b)
    joint = sstep(0.07, 0.03, np.minimum(ja, jb))
    cell = (np.floor((x + y) / d) * 7 + np.floor((x - y) / d) * 3) % 16
    tint = rng(341).random(16)[cell.astype(int)]
    n = fbm(8, 4, 342)
    tile = mixc(col(0.17, 0.18, 0.19), col(0.28, 0.29, 0.30), np.clip(tint * 0.6 + n * 0.4, 0, 1))
    bulge = np.clip(1 - np.abs(ja - jb) * 0, 0, 1)
    tile *= (0.85 + 0.25 * np.minimum(ja, jb) / 0.5 * bulge)[..., None]
    lime = col(0.86, 0.85, 0.80) * (0.9 + 0.1 * n)[..., None]
    base = tile * (1 - joint[..., None]) + lime * joint[..., None]
    return base, joint

def ishigaki():
    """Muralla de piedra del castillo (uchikomi-hagi): sillares de granito en hiladas irregulares"""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    rows = 5; rh = S / rows
    row = np.floor((y + (fbm(4, 2, 351) - 0.5) * 8 * K) / rh) % rows
    r = rng(352)
    widths = [r.uniform(0.7, 1.4, 4) for _ in range(rows)]
    bid = np.zeros((S, S)); edge = np.zeros((S, S))
    for k in range(rows):
        w = widths[k] / widths[k].sum() * S
        cuts = np.concatenate([[0], np.cumsum(w)]) + r.uniform(0, S)
        xx = (x + 0) % S
        m = row == k
        pos = (xx[m] - cuts[0]) % S
        cum = np.cumsum(w)
        idx = np.searchsorted(cum, pos)
        lo = np.where(idx > 0, cum[np.maximum(idx - 1, 0)], 0)
        hi = cum[np.minimum(idx, len(cum) - 1)]
        bid[m] = idx + k * 7
        edge[m] = np.minimum(pos - lo, hi - pos)
    fy = (y % rh); ey = np.minimum(fy, rh - fy)
    e = np.minimum(edge, ey) + (fbm(16, 2, 353) - 0.5) * 3 * K
    joint = sstep(2.2 * K, 0.6 * K, e)
    tint = rng(354).random(256)[(bid % 256).astype(int)]
    n = fbm(8, 5, 355)
    base = mixc(col(0.46, 0.44, 0.40), col(0.66, 0.64, 0.58), np.clip(tint * 0.55 + n * 0.45, 0, 1))
    base *= (0.8 + 0.3 * sstep(0, 10 * K, e))[..., None]       # cara abombada
    base = base * (1 - joint[..., None]) + col(0.12, 0.11, 0.10) * joint[..., None]
    l = fbm(16, 3, 356)
    base = np.where((l > 0.7)[..., None], base * 0.7 + col(0.40, 0.44, 0.28) * 0.3, base)  # verdin
    return base, np.clip(1 - joint, 0, 1) * (0.6 + 0.4 * sstep(0, 10 * K, e))

def boards():
    """Tablas verticales de cedro ennegrecido (yakisugi) con tapajuntas"""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    bw = S / 10.0
    u = (x % bw) / bw
    v = stretched(48, 3, 4, 361)
    tint = rng(362).random(16)[(np.floor(x / bw) % 16).astype(int)]
    base = mixc(col(0.13, 0.10, 0.08), col(0.27, 0.20, 0.14), np.clip(v * 0.6 + tint * 0.4, 0, 1))
    base *= (1 - 0.55 * sstep(0.10, 0.0, np.minimum(u, 1 - u)))[..., None]
    return base, v

def lattice():
    """Koshi: celosia de listones verticales de madera delante de un fondo oscuro"""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    sw = S / 16.0
    u = (x % sw) / sw
    slat = sstep(0.62, 0.52, np.abs(u - 0.35) * 1.6)
    v = stretched(32, 2, 3, 371)
    wood = mixc(col(0.30, 0.20, 0.12), col(0.44, 0.30, 0.18), v) * (0.8 + 0.3 * np.cos((u - 0.35) * 3.0))[..., None]
    rail = sstep(3 * K, 1 * K, np.abs((y % (S / 2.0)) - S / 4.0))   # travesano
    gap = col(0.05, 0.04, 0.035)
    base = gap * (1 - slat[..., None]) + wood * slat[..., None]
    base = base * (1 - rail[..., None]) + wood * 0.85 * rail[..., None]
    return base, np.maximum(slat, rail)

def shoji():
    """Shoji: papel washi translucido en una reticula fina de madera clara"""
    y, x = np.mgrid[0:S, 0:S].astype(np.float32)
    cx = S / 4.0; cy = S / 6.0
    gx = np.minimum(x % cx, cx - x % cx); gy = np.minimum(y % cy, cy - y % cy)
    frame = sstep(1.6 * K, 0.6 * K, np.minimum(gx, gy))
    n = fbm(8, 4, 381); fib = stretched(64, 16, 2, 382)
    paper = mixc(col(0.84, 0.82, 0.74), col(0.93, 0.91, 0.84), np.clip(n * 0.6 + fib * 0.4, 0, 1))
    wood = col(0.58, 0.45, 0.30)
    base = paper * (1 - frame[..., None]) + wood * frame[..., None]
    return base, 1 - frame * 0.5

# ---------------------------------------------------------------- tarjetas de follaje
# Se dibujan a 4x (512 px) y se reducen a 128 con filtro: bordes de alfa suaves (el alpha test
# los recorta limpios y los mips conservan la silueta). Los detalles (hojas de 10-17 px finales)
# se leen a la resolucion de la consola.
from scipy.ndimage import gaussian_filter
SS = 4
W4 = S * SS

class Card:
    def __init__(self):
        self.img = Image.new('RGBA', (W4, W4), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.img)
    def poly(self, pts, c, a=255):
        self.d.polygon([(float(x), float(y)) for x, y in pts], fill=tc(c) + (a,))
    def line(self, x0, y0, x1, y1, c, w):
        self.d.line([(x0, y0), (x1, y1)], fill=tc(c) + (255,), width=int(max(1, w)))
    def circle(self, x, y, r, c):
        self.d.ellipse([x - r, y - r, x + r, y + r], fill=tc(c) + (255,))
    def result(self):
        im = self.img.resize((S, S), Image.LANCZOS)
        a = np.asarray(im).astype(np.float32) / 255.0
        return bleed(a[..., :3], a[..., 3])

def bleed(rgb, a):
    """Rellena el RGB transparente con el color opaco vecino (sin halo oscuro al filtrar)"""
    out = rgb.copy()
    filled = a > 0.02
    mean = (rgb * a[..., None]).sum((0, 1)) / max(a.sum(), 1e-3)
    for sig in (1.5, 3, 6, 12, 24):
        num = np.stack([gaussian_filter(rgb[..., i] * a, sig) for i in range(3)], -1)
        den = gaussian_filter(a, sig)
        ok = (~filled) & (den > 1e-3)
        out[ok] = num[ok] / den[ok][:, None]
        filled = filled | ok
    out[~filled] = mean
    return np.clip(out, 0, 1), np.clip(a, 0, 1)

def leaf_poly(x, y, L, Wd, ang):
    """hoja lanceolada: 8 puntos, punta afilada"""
    ca, sa = math.cos(ang), math.sin(ang)
    pts = []
    for t, w in ((0, 0), (0.15, 0.7), (0.4, 1.0), (0.65, 0.85), (0.85, 0.45), (1.0, 0)):
        pts.append((t, w))
    poly = [(x + ca * L * t - sa * Wd * w * 0.5, y + sa * L * t + ca * Wd * w * 0.5) for t, w in pts]
    poly += [(x + ca * L * t + sa * Wd * w * 0.5, y + sa * L * t - ca * Wd * w * 0.5) for t, w in reversed(pts[1:-1])]
    return poly

def blob_inside(x, y, cx, cy, r, noise):
    d = math.hypot(x - cx, y - cy)
    a = math.atan2(y - cy, x - cx)
    rr = r * (1 + 0.16 * math.sin(a * 5 + noise) + 0.1 * math.sin(a * 9 + noise * 2))
    return d < rr

# ---------------------------------------------------------------- racimos de hojas
# Lo que se aprende de las tarjetas de la epoca: no una hoja grande, sino RACIMOS de muchas hojas
# pequenas (5-9 px a 128) sobre ramitas, con huecos entre racimos por los que se ve el fondo, la
# luz horneada (cada racimo claro arriba y oscuro abajo, la tarjeta entera mas oscura hacia el
# centro) y cada hoja a dos tonos (una mitad recibe luz). A distancia se lee como follaje con
# volumen; de cerca, como hojas.
SRC = os.path.join(ROOT, 'assets', 'source_photos')
_SPRITES = {}
def sprites(prefix):
    """hojas fotografiadas sueltas (assets/source_photos/<prefix>_N.png): (rgb detalle, alfa)"""
    if prefix not in _SPRITES:
        out = []
        for k in range(16):
            f = os.path.join(SRC, '%s_%d.png' % (prefix, k))
            if not os.path.exists(f): break
            a = np.asarray(Image.open(f).convert('RGBA')).astype(np.float32) / 255.0
            lum = a[..., :3] @ np.array([0.2126, 0.7152, 0.0722], np.float32)
            m = float((lum * a[..., 3]).sum() / max(a[..., 3].sum(), 1e-3))
            out.append((lum / max(m, 1e-3), a[..., 3]))
        _SPRITES[prefix] = out
    return _SPRITES[prefix]

def _leaf_photo(cv, x, y, L, ang, cc, spr, r):
    det, al = spr[int(r.random() * len(spr)) % len(spr)]
    rgb = np.clip(cc[None, None, :] * np.clip(det, 0.4, 1.6)[..., None], 0, 1)
    im = Image.fromarray((np.dstack([rgb, al]) * 255 + 0.5).astype(np.uint8), 'RGBA')
    h = max(3, int(L)); w = max(2, int(L * im.width / im.height))
    im = im.resize((w, h), Image.LANCZOS).rotate(-math.degrees(ang + math.pi / 2), Image.BILINEAR, expand=True)
    mx, my = x + math.cos(ang) * L * 0.5, y + math.sin(ang) * L * 0.5
    mask = im.getchannel('A').point(lambda v: 255 if v > 110 else 0)
    cv.img.paste(im, (int(mx - im.width / 2), int(my - im.height / 2)), mask)

def _leaf2(cv, x, y, L, Wd, ang, cc, shape='lance'):
    ca, sa = math.cos(ang), math.sin(ang)
    if shape == 'palm':  # hoja palmeada (arce): estrella de 5-7 lobulos
        R = L * 0.55; poly = []
        for k in range(14):
            a = ang + k * math.pi / 7
            rr = R if k % 2 == 0 else R * 0.45
            poly.append((x + math.cos(a) * rr, y + math.sin(a) * rr))
        cv.poly(poly, cc)
        cv.poly([(x, y)] + poly[0:5], np.minimum(cc * 1.22, 1))  # lobulos que reciben luz
        return
    poly = leaf_poly(x, y, L, Wd, ang)
    cv.poly(poly, cc)
    half = poly[:6]  # mitad iluminada de la hoja
    cv.poly(half, np.minimum(cc * 1.2 + 0.02, 1))
    cv.line(x, y, x + ca * L * 0.8, y + sa * L * 0.8, cc * 0.75, 2)

def clumps_card(seed, cols, n_clumps, per, Lr, wr=0.45, spread=0.40, shape='lance', twig=col(0.24, 0.17, 0.12),
                clump_r=(0.10, 0.17), center_dark=0.35, holes=True, twigs=99, photo_leaves=None):
    spr = []
    for pf in (photo_leaves or []): spr += sprites(pf)
    r = rng(seed); cv = Card(); c = W4 / 2
    # centros de racimo dentro de una silueta irregular
    cents = []
    tries = 0
    while len(cents) < n_clumps and tries < 5000:
        tries += 1
        x, y = r.random() * W4, r.random() * W4
        if not blob_inside(x, y, c, c * 1.02, W4 * spread, seed * 0.37): continue
        rc = W4 * (clump_r[0] + (clump_r[1] - clump_r[0]) * r.random())
        if holes and any(math.hypot(x - a, y - b) < (rc + rb) * 0.42 for a, b, rb in cents): continue
        cents.append((x, y, rc))
    # ramitas: del pie de la tarjeta a cada racimo (se ven por los huecos)
    for x, y, rc in cents[:twigs]:
        mx, my = (c + x) / 2 + (r.random() - 0.5) * 40, (W4 * 0.92 + y) / 2
        cv.d.line([(c + (r.random() - 0.5) * 30, W4 * 0.96), (mx, my), (x, y)], fill=tc(twig) + (255,), width=7, joint='curve')
    cents.sort(key=lambda q: q[1], reverse=True)  # de abajo (detras, oscuros) a arriba
    ncol = len(cols)
    for x, y, rc in cents:
        g = (W4 - y) / W4  # 0 abajo .. 1 arriba
        dc = math.hypot(x - c, y - c) / (W4 * spread)
        lit = 0.55 + 0.45 * g
        lit *= 1 - center_dark * max(0.0, 1 - dc)  # interior de la tarjeta mas oscuro
        pts = []
        for k in range(per):
            a = r.random() * 2 * math.pi; d = rc * math.sqrt(r.random())
            pts.append((x + math.cos(a) * d, y + math.sin(a) * d * 0.85))
        pts.sort(key=lambda q: q[1], reverse=True)
        for k, (px, py) in enumerate(pts):
            t = 1 - (py - (y - rc)) / (2 * rc)  # 1 arriba del racimo
            v = lit * (0.62 + 0.55 * t) * (0.85 + 0.3 * r.random())
            ci = min(ncol - 1, max(0, int(t * ncol * 0.8 + r.random() * ncol * 0.45)))
            cc = np.clip(cols[ci] * v, 0, 1)
            L = Lr[0] + (Lr[1] - Lr[0]) * r.random()
            ang = math.atan2(py - y, px - x) + (r.random() - 0.5) * 1.8
            if spr: _leaf_photo(cv, px - math.cos(ang) * L * 0.3, py - math.sin(ang) * L * 0.3, L * 1.15, ang, cc, spr, r)
            else: _leaf2(cv, px - math.cos(ang) * L * 0.3, py - math.sin(ang) * L * 0.3, L, L * wr, ang, cc, shape)
    return cv.result()

def leafcard():
    cols = [col(0.20, 0.30, 0.12), col(0.28, 0.40, 0.15), col(0.36, 0.48, 0.19), col(0.46, 0.56, 0.24)]
    return clumps_card(301, cols, 15, 62, (22, 34), 0.5, spread=0.42, photo_leaves=['leaf_serrated'])

def crowncard():
    """copa entera para los planos cruzados interiores: masa de racimos diminutos, con el vientre
    en sombra y huecos pequenos (rellena el centro de la copa sin hojas gigantes)"""
    cols = [col(0.20, 0.30, 0.12), col(0.28, 0.40, 0.15), col(0.36, 0.48, 0.19), col(0.44, 0.54, 0.23)]
    return clumps_card(391, cols, 40, 60, (13, 20), 0.5, spread=0.44, clump_r=(0.08, 0.13), center_dark=0.45, holes=False, twigs=6,
                       photo_leaves=['leaf_round', 'leaf_serrated'])

def maplecard():
    # gris neutro con mucho valor: el tinte del arbol pone el rojo/naranja/amarillo
    cols = [col(0.55, 0.55, 0.55), col(0.70, 0.70, 0.70), col(0.85, 0.84, 0.82), col(0.98, 0.96, 0.92)]
    return clumps_card(351, cols, 15, 44, (26, 38), shape='palm', twig=col(0.22, 0.13, 0.10), spread=0.42)

def blossomcard():
    """racimos de flor de cerezo: motas de petalos (no flores dibujadas una a una: a 128 px una flor
    son 2-3 texeles), centros rosa fuerte, ramitas oscuras y algunas hojas nuevas"""
    r = rng(331); cv = Card(); c = W4 / 2
    cents = []
    while len(cents) < 15:
        x, y = r.random() * W4, r.random() * W4
        if blob_inside(x, y, c, c, W4 * 0.4, 0.7) and all(math.hypot(x - a, y - b) > W4 * 0.1 for a, b in cents):
            cents.append((x, y))
    for x, y in cents:
        cv.d.line([(c, W4 * 0.97), ((c + x) / 2, (W4 + y) / 2), (x, y)], fill=tc(col(0.36, 0.24, 0.22)) + (255,), width=4, joint='curve')
    cents.sort(key=lambda q: q[1], reverse=True)
    for x, y in cents:
        g = 0.6 + 0.4 * (W4 - y) / W4
        for k in range(55):
            a = r.random() * 6.28; d = W4 * 0.085 * math.sqrt(r.random())
            px, py = x + math.cos(a) * d, y + math.sin(a) * d * 0.85
            t = 1 - (py - y + W4 * 0.085) / (W4 * 0.17)
            if r.random() < 0.08:
                cv.poly(leaf_poly(px, py, 26, 12, r.random() * 6.28), col(0.36, 0.46, 0.20) * g)
                continue
            base = lerp(col(0.86, 0.56, 0.68), col(1.0, 0.90, 0.94), min(1.0, t * 0.8 + r.random() * 0.4)) * g
            pr = 7 + 5 * r.random(); rot = r.random() * 6.28
            for p in range(5):
                aa = rot + p * 1.2566
                cv.circle(px + math.cos(aa) * pr * 0.7, py + math.sin(aa) * pr * 0.7, pr * 0.6, np.minimum(base * (0.92 + 0.12 * r.random()), 1))
            cv.circle(px, py, pr * 0.32, col(0.78, 0.30, 0.42) * g)
    return cv.result()

def needlecard():
    """rama de conifera (u = del tronco a la punta): ramillas colgantes cubiertas de penachos de
    aguja, oscuras en el nacimiento y claras en las puntas y en la cara alta"""
    r = rng(311); cv = Card()
    dark, light = col(0.06, 0.13, 0.10), col(0.26, 0.40, 0.32)
    def tuft(x, y, ang, t, up):
        for k in range(14):
            na = ang + (r.random() - 0.5) * 2.6
            nl = (14 + 16 * r.random()) * (1.1 - 0.3 * t)
            v = 0.25 + 0.75 * r.random() * (0.5 + 0.5 * t) * (0.7 + 0.3 * up)
            cv.line(x, y, x + math.cos(na) * nl, y + math.sin(na) * nl, dark + (light - dark) * v, 4)
    y0 = W4 * 0.42
    def mainP(t): return 10 + t * (W4 - 30), y0 + (t ** 2) * W4 * 0.10
    for i in range(30):
        t = i / 29
        x, y = mainP(t)
        for side in (-1, 1):
            L = W4 * 0.30 * (1 - 0.7 * t) * (0.8 + 0.4 * r.random())
            ang = (0.55 + 0.4 * r.random()) * side + 0.25  # ramillas hacia delante y un poco caidas
            ex, ey = x + math.cos(ang) * L, y + math.sin(ang) * L
            cv.line(x, y, ex, ey, col(0.20, 0.14, 0.10), 3)
            for k in range(5):
                tt = (k + 1) / 5
                tuft(x + (ex - x) * tt, y + (ey - y) * tt, ang, t, 1.0 if side < 0 else 0.6)
    for i in range(29):
        (ax, ay), (bx, by) = mainP(i / 29), mainP((i + 1) / 29)
        cv.line(ax, ay, bx, by, col(0.24, 0.16, 0.10), int(9 - 5 * i / 29))
    return cv.result()


# Follaje de los arboles de bosque. Recetas independientes de la resolucion (todo en fracciones de
# W4; grosor de trazo * k): se dibujan a 128 px para el array principal y a HI px para cards_hi.
def sugicard():
    """rama de sugi (u = del tronco a la punta): tallo y brotes alternos hacia delante, cada uno un
    "cordon" de agujas cortas y punzantes en racimos que se solapan; verde azulado en el
    nacimiento, verde amarillento calido en las puntas; huecos entre cordones"""
    r = rng(631); cv = Card(); k = W4 / 512
    dark, mid, tip = col(0.07, 0.15, 0.10), col(0.17, 0.30, 0.16), col(0.42, 0.50, 0.22)
    cy = W4 * 0.5
    def stem(t): return W4 * (0.03 + 0.92 * t), cy + W4 * 0.04 * math.sin(t * 3.0)
    def cord(x, y, ang, L, t0):
        n = int(10 + 10 * L / (W4 * 0.3))
        for i in range(n):
            u = i / max(n - 1, 1)
            px, py = x + math.cos(ang) * L * u, y + math.sin(ang) * L * u
            w = W4 * 0.035 * (1 - 0.6 * u) + 2 * k
            c = lerp(lerp(dark, mid, min(1, t0 * 1.4 + u * 0.6)), tip, max(0.0, u + t0 - 0.9) * 1.2 * r.random())
            for _ in range(7):
                na = ang + (r.random() - 0.5) * 2.0
                nl = w * (0.7 + 0.8 * r.random())
                cv.line(px, py, px + math.cos(na) * nl, py + math.sin(na) * nl, c * (0.8 + 0.4 * r.random()), 3 * k)
    n = 15
    for i in range(n):
        t = 0.06 + 0.88 * i / (n - 1)
        x, y = stem(t)
        side = 1 if i % 2 else -1
        half = W4 * 0.44 * math.sin(math.pi * min(1.0, 0.15 + t)) ** 0.7 * (1 - 0.55 * t)
        ang = side * (0.75 + 0.25 * r.random()) * (1 - 0.3 * t)
        L = min(half / max(abs(math.sin(ang)), 0.3), (W4 * 0.98 - x) / max(math.cos(ang), 0.2))
        cv.line(x, y, x + math.cos(ang) * L * 0.9, y + math.sin(ang) * L * 0.9, col(0.20, 0.13, 0.09), 3 * k)
        cord(x, y, ang, L, t)
        if r.random() < 0.6:  # brote secundario
            u = 0.45 + 0.2 * r.random()
            bx, by = x + math.cos(ang) * L * u, y + math.sin(ang) * L * u
            cord(bx, by, ang - side * (0.6 + 0.3 * r.random()), L * 0.4, min(1.0, t + 0.3))
    cord(*stem(0.9), 0.0, W4 * 0.1, 1.0)
    for i in range(30):
        (ax, ay), (bx, by) = stem(i / 30 * 0.92), stem((i + 1) / 30 * 0.92)
        cv.line(ax, ay, bx, by, col(0.24, 0.15, 0.10), (8 - 5 * i / 30) * k)
    return cv.result()

def hinokicard():
    """rama de hinoki (u = del tronco a la punta): abanico plano de brotes pinnados cubiertos de
    hojitas escamosas; bandas planas de borde festoneado, verde vivo, mas oscuro en el eje"""
    r = rng(641); cv = Card(); k = W4 / 512
    deep, green, light = col(0.06, 0.16, 0.08), col(0.15, 0.34, 0.12), col(0.30, 0.50, 0.18)
    cy = W4 * 0.5
    def band(x0, y0, ang, L, w0, t):
        segs = max(4, int(L / (W4 * 0.022)))
        ca, sa = math.cos(ang), math.sin(ang)
        for i in range(segs):
            u0, u1 = i / segs, (i + 1) / segs
            w = w0 * (1 - 0.65 * u0) * (1.0 if i % 2 else 0.75)  # festoneado de las escamas
            ax, ay = x0 + ca * L * u0, y0 + sa * L * u0
            bx, by = x0 + ca * L * u1, y0 + sa * L * u1
            c = lerp(green, light, min(1.0, 0.25 + 0.6 * u0 * r.random() + 0.3 * t))
            cv.poly([(ax - sa * w, ay + ca * w), (bx - sa * w * 0.8, by + ca * w * 0.8), (bx + sa * w * 0.8, by - ca * w * 0.8),
                     (ax + sa * w, ay - ca * w)], c)
            cv.line(ax, ay, bx, by, lerp(deep, green, 0.4), 2 * k)
    def shoot(x, y, ang, L, level, t):
        n = 7 if level == 0 else 4
        for i in range(n):
            u = 0.12 + 0.8 * i / n
            px, py = x + math.cos(ang) * L * u, y + math.sin(ang) * L * u
            for side in (-1, 1):
                a2 = ang + side * (1.0 - 0.3 * u)
                L2 = L * (0.75 if level == 0 else 0.55) * (1 - 0.55 * u) * (0.8 + 0.4 * r.random())
                if level == 0 and r.random() < 0.8: shoot(px, py, a2, L2, 1, min(1.0, t + u * 0.5))
                else: band(px, py, a2, L2, W4 * 0.018 + 2 * k, t + u * 0.4)
        band(x, y, ang, L, W4 * 0.022 + 2 * k, t)
    for j in range(3):  # tres abanicos solapados a lo largo de la rama
        t = j / 2
        x0 = W4 * (0.04 + 0.30 * j)
        ang = (r.random() - 0.5) * 0.3 + (0.25 if j == 1 else -0.2 if j == 2 else 0.0)
        shoot(x0, cy + (r.random() - 0.5) * W4 * 0.1, ang, W4 * (0.62 - 0.12 * j), 0, t)
    cv.line(W4 * 0.02, cy, W4 * 0.68, cy - W4 * 0.02, col(0.30, 0.17, 0.11), 6 * k)
    return cv.result()

def canopy():
    """techo de hojas visto desde abajo (bosques densos, como el de Shadow of the Colossus): masa
    de hojas pequenas solapadas, oscura, con claros donde entra el sol y huecos irregulares; el
    borde se deshilacha para que las piezas se solapen sin costura"""
    r = rng(651); cv = Card(); k = W4 / 512
    n = fbm(4, 4, 6510)
    holes = fbm(12, 3, 6520)
    yy, xx = np.mgrid[0:S, 0:S] / S
    # mancha redondeada de borde irregular: las piezas solapadas no dejan esquinas rectas
    rad = np.sqrt((xx - 0.5) ** 2 + (yy - 0.5) ** 2) * 2.0
    keep = (holes > 0.30) & (rad + (n - 0.5) * 0.55 < 0.9)
    dark, mid, lit = col(0.05, 0.11, 0.06), col(0.12, 0.24, 0.10), col(0.32, 0.44, 0.16)
    for _ in range(14000):
        x, y = r.random() * W4, r.random() * W4
        ix, iy = min(int(x / W4 * S), S - 1), min(int(y / W4 * S), S - 1)
        if not keep[iy, ix]: continue
        lv = float(n[iy, ix])
        c = lerp(dark, mid, min(1, lv * 1.3)) if r.random() > 0.12 else lerp(mid, lit, r.random())
        ang = r.random() * 6.283
        cv.poly(leaf_poly(x, y, W4 * (0.018 + 0.016 * r.random()), W4 * 0.011, ang), c * (0.75 + 0.5 * r.random()))
    return cv.result()

def bncard(name):
    """capa de una textura del mod del usuario (PNG con alfa recortado), reducida a S x S"""
    im = Image.open(os.path.join(BN_DIR, name[3:].lower() + '.png')).convert('RGBA')
    a0 = np.asarray(im.getchannel('A')).astype(np.float32) / 255.0
    BN_COVER[name] = float((a0 >= 0.5).mean())
    rgb = np.asarray(im.convert('RGB').resize((S, S), Image.LANCZOS)).astype(np.float32) / 255.0
    a = np.asarray(im.getchannel('A').resize((S, S), Image.BOX)).astype(np.float32) / 255.0
    return bleed(rgb, match_cover(a, BN_COVER[name]))

BN_COVER = {}

def match_cover(a, c0):
    """escala el alfa para que el recorte al 50 % cubra la fraccion c0 (las agujas finas, al
    reducirse, quedan por debajo de 0,5 y el pino se quedaria 'pelado' y semitransparente)"""
    lo, hi = 0.5, 12.0
    for _ in range(24):
        k = (lo + hi) / 2
        if (np.minimum(a * k, 1) >= 0.5).mean() < c0: lo = k
        else: hi = k
    return np.clip(a * max(hi, 1.0), 0, 1)

def frondcard():
    """fronda (palmera/helecho/cica): nervio vertical, v = 1 base (abajo) -> 0 punta"""
    r = rng(321); cv = Card(); cx = W4 / 2
    for i in range(21):
        t = i / 20
        y = W4 - 10 - t * (W4 - 30)
        L = (W4 * 0.46) * math.sin(math.pi * (0.12 + 0.88 * t)) ** 0.7 * (1 - 0.65 * t)
        for side in (-1, 1):
            ang = -math.pi / 2 + side * (1.05 - 0.35 * t) + (r.random() - 0.5) * 0.1
            cc = lerp(col(0.18, 0.36, 0.14), col(0.46, 0.64, 0.24), 0.3 + 0.7 * r.random())
            cv.poly(leaf_poly(cx, y, L, 13 + 4 * (1 - t), ang), cc)
    cv.line(cx, W4 - 4, cx, 16, col(0.42, 0.46, 0.22), 7)
    return cv.result()

def grasscard():
    """mata de hierba: briznas que nacen del borde inferior (v = 1)"""
    r = rng(341); cv = Card()
    for i in range(70):
        x0 = W4 * (0.08 + 0.84 * r.random()); h = W4 * (0.35 + 0.6 * r.random())
        bend = (r.random() - 0.5) * W4 * 0.35; w = 10 + 8 * r.random()
        segs = 6
        c0 = col(0.12, 0.22, 0.06) * (0.8 + 0.4 * r.random()); c1 = lerp(col(0.40, 0.52, 0.16), col(0.66, 0.66, 0.32), r.random() * 0.6)
        for sgi in range(segs):
            t0, t1 = sgi / segs, (sgi + 1) / segs
            def P(t): return (x0 + bend * t * t, W4 - 2 - h * t)
            (ax, ay), (bx, by) = P(t0), P(t1)
            w0, w1 = w * (1 - t0 * 0.9), w * (1 - t1 * 0.9)
            cv.poly([(ax - w0 / 2, ay), (ax + w0 / 2, ay), (bx + w1 / 2, by), (bx - w1 / 2, by)], lerp(c0, c1, (t0 + t1) / 2))
    return cv.result()

def bamboocard():
    r = rng(361); cv = Card()
    for i in range(5):
        x0, y0 = W4 * (0.2 + 0.6 * r.random()), W4 * 0.1
        cv.line(x0, y0, x0 + (r.random() - 0.5) * 120, W4 * 0.9, col(0.36, 0.40, 0.20), 5)
        for k in range(9):
            py = y0 + k * W4 * 0.09
            for side in (-1, 1):
                ang = math.pi / 2 + side * (0.9 + 0.4 * r.random())
                cc = lerp(col(0.24, 0.40, 0.16), col(0.48, 0.64, 0.26), r.random())
                cv.poly(leaf_poly(x0, py, 120 + 40 * r.random(), 24, ang), cc)
    return cv.result()

def farbroad():
    """silueta de arbol de hoja ancha para los SLOD (gris neutro: el color es el tinte de instancia):
    copa de racimos con huecos pequenos, vientre en sombra y un tronco que asoma"""
    greys = [col(0.45, 0.45, 0.45), col(0.62, 0.62, 0.62), col(0.80, 0.80, 0.80), col(0.95, 0.95, 0.95)]
    rgb, a = clumps_card(371, greys, 34, 55, (18, 28), 0.5, spread=0.44, clump_r=(0.08, 0.13), center_dark=0.3, holes=False, twigs=0)
    crown = Image.fromarray((np.concatenate([rgb, a[..., None]], -1) * 255).astype(np.uint8), 'RGBA').resize((S, int(S * 0.8)), Image.LANCZOS)
    out = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(out)
    d.polygon([(S / 2 - 3.5, S), (S / 2 + 3.5, S), (S / 2 + 2, S * 0.6), (S / 2 - 2, S * 0.6)], fill=(70, 62, 58, 255))
    out.alpha_composite(crown, (0, 0))
    arr = np.asarray(out).astype(np.float32) / 255
    return bleed(arr[..., :3], arr[..., 3])

def farconifer():
    """silueta de conifera para los SLOD: la misma copa de penachos, en gris neutro (tinte por bioma)"""
    rgb, a = conifercard()
    lum = rgb @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    g = np.clip(lum / max(float((lum * a).sum() / max(a.sum(), 1e-3)), 1e-3) * 0.62, 0, 1)
    return np.repeat(g[..., None], 3, -1), a

def conifercard():
    """silueta de copa de conifera para los planos cruzados: pisos de ramas colgantes hechos de
    penachos de aguja, oscuros dentro y claros en el borde de cada piso; huecos entre pisos"""
    r = rng(401); cv = Card(); c = W4 / 2
    dark, light = col(0.05, 0.11, 0.09), col(0.24, 0.38, 0.30)
    tiers = 11
    for i in range(tiers):
        t = i / (tiers - 1)
        yb = W4 * (0.99 - 0.93 * t)
        w = W4 * 0.47 * (1 - 0.88 * t) * (0.85 + 0.3 * r.random())
        for k in range(int(260 * (1 - 0.6 * t)) + 30):
            u = (r.random() * 2 - 1)
            x = c + u * w
            y = yb - W4 * 0.075 * r.random() * (1.2 - abs(u)) - abs(u) * W4 * 0.02 * (1 - t)
            edge = abs(u)
            v = (0.25 + 0.75 * r.random()) * (0.45 + 0.55 * edge) * (0.75 + 0.25 * t)
            cc = dark + (light - dark) * v
            for j in range(5):
                a = math.pi / 2 + (r.random() - 0.5) * 2.4 + u * 0.6
                L = 12 + 12 * r.random()
                cv.line(x, y, x + math.cos(a) * L, y + math.sin(a) * L, cc, 4)
    cv.line(c, W4, c, W4 * 0.05, col(0.22, 0.15, 0.10), 5)
    return cv.result()

GEN_CARDS = dict(SUGICARD=sugicard, HINOKICARD=hinokicard, CANOPY=canopy, LEAFCARD=leafcard, NEEDLECARD=needlecard, FRONDCARD=frondcard, BLOSSOMCARD=blossomcard, GRASSCARD=grasscard,
                 MAPLECARD=maplecard, BAMBOOCARD=bamboocard, FARBROAD=farbroad, FARCONIFER=farconifer, CROWNCARD=crowncard, CONIFERCARD=conifercard)
for _n in BN_LAYERS: GEN_CARDS[_n] = (lambda n=_n: bncard(n))
def character_atlas():
    im = Image.open(CHAR_ATLAS).convert('RGB').resize((S, S), Image.LANCZOS)
    return np.asarray(im).astype(np.float32) / 255.0, np.ones((S, S), np.float32)
GEN_CARDS['CHARACTER'] = character_atlas

def coverage_mips(chain_rgba):
    """Mantiene la cobertura del alpha test en cada mip (si no, las copas se 'pelan' a lo lejos)"""
    a0 = chain_rgba[0][..., 3].astype(np.float32) / 255.0
    c0 = (a0 >= 0.5).mean()
    out = [chain_rgba[0]]
    for m in chain_rgba[1:]:
        a = m[..., 3].astype(np.float32) / 255.0
        lo, hi = 0.5, 8.0
        for _ in range(24):
            s_ = (lo + hi) / 2
            if (np.minimum(a * s_, 1) >= 0.5).mean() < c0: lo = s_
            else: hi = s_
        mm = m.copy()
        mm[..., 3] = (np.clip(a * hi, 0, 1) * 255 + 0.5).astype(np.uint8)
        out.append(mm)
    return out

GEN = dict(GRASS=grass, DRYGRASS=drygrass, DIRT=dirt, SAND=sand, ROCK=rock, STRATA=strata, LIMESTONE=limestone, SNOW=snow,
           BASALT=basalt, FORESTFLOOR=forestfloor, MOSS=moss, MUD=mud, CORALSAND=coralsand, BARK=bark, LEAVES=leaves,
           NEEDLES=needles, BRICK=brick, FLOWERS=flowers, ASHRED=ashred, CLOTH=cloth, WOOD=wood,
           KAWARA=kawara, PLASTER=plaster, NAMAKO=namako, ISHIGAKI=ishigaki, BOARDS=boards, LATTICE=lattice,
           SHOJI=shoji, STREET=street, ROCKFLOW=rockflow, CLIFFBAND=cliffband, CRACKED=cracked, MEADOW=meadow,
           # recetas propias de algunas variantes y suelos de bioma
           GRASS3=grass_bare, DIRT2=dirt_stony, SNOWPATCH=snowpatch, BAMBOOLEAF=bambooleaf, MAPLELEAF=mapleleaf,
           PETALGRASS=petalgrass, VOLCANICASH=volcanicash)
# Capas del terreno rehechas a mano (docs/guia_texturas.md): el dibujo es la receta; la foto solo
# aporta grano (como en la arquitectura)
DESIGN = {'GRASS', 'DRYGRASS', 'DIRT', 'SAND', 'ROCK', 'STRATA', 'LIMESTONE', 'SNOW', 'BASALT', 'FORESTFLOOR', 'MOSS',
          'MUD', 'STREET', 'MEADOW', 'SNOWPATCH', 'BAMBOOLEAF', 'MAPLELEAF', 'PETALGRASS', 'VOLCANICASH'}

# ---------------------------------------------------------------- pase "foto" de la epoca
# Las texturas de PS2 eran fotos de 128 px comprimidas a 8 bits y aun asi daban detalle: traian la
# luz y la oclusion horneadas (cada guijarro con su cara iluminada y su sombra), grano de pelicula
# y manchas de tono (zonas mas secas o calidas). Este pase lo imita sobre cualquier capa: relieve
# a partir de la luminancia y de la altura, iluminado desde arriba a la izquierda, mas cavidades
# oscuras, grano y manchas de color de baja frecuencia.
def wblur(x, sg): return gaussian_filter(x, sg, mode='wrap')

PHOTO = dict(GRASS=(1.0, 1), DRYGRASS=(1.0, 1), DIRT=(1.1, 1), SAND=(0.6, 0), ROCK=(1.2, 0), STRATA=(1.0, 0), LIMESTONE=(1.1, 0),
             SNOW=(0.35, 0), BASALT=(1.0, 0), FORESTFLOOR=(0.7, 1), MOSS=(1.0, 1), MUD=(0.9, 1), CORALSAND=(0.6, 0),
             BARK=(1.1, 0), LEAVES=(0.8, 1), NEEDLES=(0.8, 1), BRICK=(0.7, 0), FLOWERS=(0.8, 1), ASHRED=(1.0, 0),
             CLOTH=(0.3, 0), WOOD=(0.7, 0), KAWARA=(0.8, 0), PLASTER=(0.4, 0), NAMAKO=(0.7, 0), ISHIGAKI=(1.0, 0),
             BOARDS=(0.8, 0), LATTICE=(0.6, 0), SHOJI=(0.3, 0), STREET=(0.9, 1),
             ROCKFLOW=(0.6, 0), CLIFFBAND=(0.7, 0), CRACKED=(0.8, 0), MEADOW=(0.3, 1),
             SNOWPATCH=(0.5, 0), BAMBOOLEAF=(0.8, 0), MAPLELEAF=(0.8, 0), PETALGRASS=(0.6, 1), VOLCANICASH=(0.8, 0))

def photo(rgb, h, strength, organic, seed):
    lum = rgb @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    hd = wblur(lum, 0.6) / max(float(lum.mean()), 1e-3)
    hb = wblur(h.astype(np.float32), 1.5)
    def emboss(x):  # luz rasante desde arriba-izquierda
        return np.roll(x, (-1, -1), (0, 1)) - np.roll(x, (1, 1), (0, 1))
    shade = 1 + strength * (0.30 * emboss(hd) + 1.2 * emboss(hb))
    cav = hd - wblur(hd, 3.0)
    shade *= 1 + strength * 0.55 * cav
    out = rgb * np.clip(shade, 0.45, 1.6)[..., None]
    g = rng(seed + 7000)
    out *= (1 + strength * 0.05 * g.standard_normal((S, S)))[..., None]
    out += strength * 0.012 * g.standard_normal((S, S, 3))
    if organic:  # manchas mas calidas/secas y mas frias/humedas
        p = (fbm(2, 3, seed + 7100) - 0.5) * 2
        out *= 1 + strength * 0.09 * p[..., None] * np.array([1.0, 0.45, -0.7], np.float32)
        gray = out.mean(-1, keepdims=True)
        out = gray + (out - gray) * 0.85  # verdes apagados, nunca de caramelo
    return np.clip(out, 0, 1)

# ---------------------------------------------------------------- fotos de origen (CD de texturas)
# Como en la epoca, las superficies parten de fotos de una coleccion de texturas (assets/source_photos:
# Pixar One Twenty Eight de 1993 y ambientCG; ver CREDITS.md). De la foto se toma el detalle (la
# luminancia relativa) y un poco de su variacion de color; el color medio y las manchas grandes
# (zonas secas, humedas) salen de la capa procedural, para que todas las texturas compartan paleta.
# (fotos, contraste del detalle, cuanto color propio de la foto se conserva)
PHOTO_SRC = dict(GRASS=(['grass_a', 'grass_b'], 1.0, 0.5), DRYGRASS=(['drygrass'], 1.0, 0.4), DIRT=(['dirt', 'gravel'], 1.0, 0.3),
                 SAND=(['sand'], 0.9, 0.3), ROCK=(['rock'], 1.0, 0.3), STRATA=(['strata'], 1.0, 0.08), LIMESTONE=(['limestone', 'rock'], 0.8, 0.2),
                 SNOW=(['snow'], 0.35, 0.0), BASALT=(['basalt'], 1.0, 0.2), FORESTFLOOR=(['forestfloor'], 1.5, 0.6), MOSS=(['moss'], 1.0, 0.5),
                 MUD=(['mud'], 1.0, 0.3), BARK=(['bark'], 1.1, 0.2), LEAVES=(['leaves'], 1.0, 0.5), NEEDLES=(['needles'], 1.5, 0.3),
                 BRICK=(['brick'], 1.0, 0.6), ASHRED=(['ashred'], 1.0, 0.3), WOOD=(['wood'], 1.0, 0.4),
                 # arquitectura: el dibujo es procedural; la foto aporta el grano (detalle con poco peso)
                 KAWARA=(['shingle'], 0.35, 0.0), PLASTER=(['limestone'], 0.25, 0.0), ISHIGAKI=(['granite'], 0.35, 0.05),
                 BOARDS=(['boards'], 0.7, 0.1), STREET=(['dirt'], 0.6, 0.15))
PHOTO_SRC.update({k: (v[1], v[2], v[3]) for k, v in VARIANTS.items()})
# capas nuevas: el dibujo grande es procedural; la foto aporta grano (y en la pradera, su detalle suave)
PHOTO_SRC.update(ROCKFLOW=(['rock'], 0.4, 0.0), CLIFFBAND=(['strata', 'limestone'], 0.35, 0.0), CRACKED=(['dirt'], 0.4, 0.1),
                 MEADOW=(['grass_a'], 0.35, 0.3), SNOWPATCH=(['snow', 'dirt'], 0.3, 0.0),
                 BAMBOOLEAF=(['leaves'], 0.3, 0.1), MAPLELEAF=(['leaves'], 0.3, 0.1), PETALGRASS=(['grass_a'], 0.3, 0.2),
                 VOLCANICASH=(['basalt'], 0.35, 0.0))
ARCH = {'KAWARA', 'PLASTER', 'NAMAKO', 'ISHIGAKI', 'BOARDS', 'LATTICE', 'SHOJI', 'ROCKFLOW', 'CLIFFBAND', 'CRACKED'}
LUMW = np.array([0.2126, 0.7152, 0.0722], np.float32)

def load_src(name):
    im = Image.open(os.path.join(SRC, name + '.png')).convert('RGB')
    if im.size != (S, S): im = im.resize((S, S), Image.BOX)  # 256 -> 128 exacto: sigue siendo repetible
    return np.asarray(im).astype(np.float32) / 255.0

def from_photo(name, rgb, a):
    files, contrast, chroma = PHOTO_SRC[name]
    turn = VARIANTS[name][5] if name in VARIANTS else 0
    det = np.zeros((S, S), np.float32); ch = np.zeros((S, S, 3), np.float32)
    for f in files:
        im = np.rot90(load_src(f), turn)  # las variantes giran la foto: otro dibujo, sigue repetible
        lum = im @ LUMW
        det += lum / max(float(lum.mean()), 1e-3)
        c = im / np.maximum(lum, 1e-3)[..., None]
        ch += c / c.reshape(-1, 3).mean(0)
    det /= len(files); ch /= len(files)
    det = np.clip(det, 0.05, 3.0) ** contrast
    ch = 1 + (np.clip(ch, 0.3, 2.5) - 1) * chroma
    grain = name in DESIGN or (name in VARIANTS and VARIANTS[name][0] in DESIGN)
    if grain:  # terreno rehecho: grano suave de la foto (las variantes lo traen mas marcado)
        det = np.clip(det, 0.05, 3.0) ** (min(contrast, 1.0) * 0.35 / max(contrast, 1e-3))
    if name in ARCH or grain:  # el dibujo (tejas, juntas, listones) es procedural: la foto solo aporta grano
        hp = wblur(det, 1.0); hp = (hp - hp.min()) / max(float(hp.max() - hp.min()), 1e-3)
        return np.clip(rgb * det[..., None] * ch, 0, 1), np.clip(0.8 * a + 0.2 * hp, 0, 1)
    target = rgb.reshape(-1, 3).mean(0)
    low = gaussian_filter(rgb, (4, 4, 0), mode='wrap') / np.maximum(target, 1e-3)
    out = target[None, None, :] * det[..., None] * ch * np.clip(low, 0.3, 3.0) ** 0.8
    hp = wblur(det, 1.0); hp = (hp - hp.min()) / max(float(hp.max() - hp.min()), 1e-3)
    return np.clip(out, 0, 1), np.clip(0.5 * a + 0.5 * hp, 0, 1)

# ---------------------------------------------------------------- pase "desgaste" (ICO)
# Las texturas de ICO / Shadow of the Colossus son estilizadas pero sucias: mucho contraste dentro
# de la textura, manchas irregulares a varias escalas, mugre en las juntas y cavidades, aristas
# gastadas mas claras, churretones de agua en los muros y verdin en la piedra. Este pase lo imita
# sobre cada capa (todo repetible). (mugre/contraste, churretones verticales, verdin)
WEATHER = dict(GRASS=(0.4, 0, 0), DRYGRASS=(0.45, 0, 0), DIRT=(0.55, 0, 0), SAND=(0.35, 0, 0), ROCK=(0.6, 0.3, 0.5),
               STRATA=(0.9, 0.4, 0.4), LIMESTONE=(1.0, 0.5, 0.6), SNOW=(0.25, 0, 0), BASALT=(0.8, 0.2, 0.2),
               FORESTFLOOR=(0.7, 0, 0.3), MOSS=(0.6, 0, 0), MUD=(0.7, 0, 0), CORALSAND=(0.45, 0, 0), BARK=(0.7, 0.3, 0.5),
               BRICK=(1.0, 0.7, 0.5), ASHRED=(0.7, 0, 0), WOOD=(0.8, 0.5, 0.2), KAWARA=(0.8, 0.6, 0.4),
               PLASTER=(0.9, 1.0, 0.3), NAMAKO=(0.8, 0.8, 0.3), ISHIGAKI=(1.0, 0.7, 0.8), BOARDS=(0.8, 0.6, 0.2),
               LATTICE=(0.6, 0.4, 0.0), SHOJI=(0.4, 0.3, 0.0), STREET=(0.9, 0, 0),
               ROCKFLOW=(0.6, 0.3, 0.25), CLIFFBAND=(0.8, 0.6, 0.25), CRACKED=(0.6, 0, 0), MEADOW=(0.25, 0, 0),
               SNOWPATCH=(0.3, 0, 0), BAMBOOLEAF=(0.45, 0, 0), MAPLELEAF=(0.4, 0, 0), PETALGRASS=(0.35, 0, 0),
               VOLCANICASH=(0.5, 0, 0))
GRIME = col(0.17, 0.16, 0.12)   # hollin y barro: pardo verdoso oscuro
VERDIN = col(0.30, 0.34, 0.19)

def weather(rgb, h, name, seed):
    g, st, mo = WEATHER[name] if name in WEATHER else WEATHER[VARIANTS[name][0]]
    if name == 'ROCK3': mo = 1.0  # roca con liquen: mas verdin
    h = h.astype(np.float32)
    # 1) contraste: se estira la luminancia relativa a la media (en log: sombras mas hondas)
    lum = rgb @ LUMW
    rel = lum / max(float(lum.mean()), 1e-3)
    rgb = rgb * (np.clip(rel, 0.05, 4.0) ** (0.7 * g))[..., None]
    # 2) manchas irregulares a varias escalas (humedad, hollin, zonas lavadas)
    blot = (fbm(2, 4, seed + 1) - 0.5) * 1.1 + (fbm(6, 3, seed + 2) - 0.5) * 0.7 + (fbm(16, 2, seed + 3) - 0.5) * 0.3
    rgb = rgb * np.clip(1 + g * 0.7 * blot, 0.3, 1.7)[..., None]
    # 3) mugre en juntas y huecos, aristas gastadas mas claras
    cav = h - wblur(h, 2.5)
    dirt = sstep(0.0, -0.16, cav)
    rgb = rgb * (1 - g * 0.55 * dirt)[..., None] + GRIME * (g * 0.18 * dirt)[..., None]
    rgb = rgb * (1 + g * 0.30 * sstep(0.02, 0.2, cav))[..., None]
    # 4) churretones: vetas verticales largas que bajan desde las juntas
    if st > 0:
        streak = stretched(20, 1, 3, seed + 4)
        drip = sstep(0.52, 0.82, streak) * (0.55 + 0.45 * fbm(3, 2, seed + 5))
        rgb = rgb * (1 - st * 0.42 * drip)[..., None] + GRIME * (st * 0.10 * drip)[..., None]
    # 5) verdin: manchas verdosas que prefieren los huecos
    if mo > 0:
        mm = sstep(0.56, 0.78, fbm(4, 4, seed + 6) + 0.3 * dirt)
        lum = rgb @ LUMW
        rgb = rgb * (1 - mo * 0.5 * mm)[..., None] + VERDIN * ((0.6 + 0.8 * lum) * mo * 0.5 * mm)[..., None]
    # 6) algo menos de color: piedra y tierra grisaceas, sucias
    gray = rgb.mean(-1, keepdims=True)
    rgb = gray + (rgb - gray) * (1 - 0.18 * g)
    return np.clip(rgb, 0, 1)

def feather_card(rgb, a, sigma=2.6):
    """Borde gradual de las tarjetas de follaje (como la vegetacion de los sandbox de PS2).

    El nucleo (alfa >= 0,5) no cambia: todo lo que se veia con el recorte duro sigue opaco. Fuera
    de el se anade una franja de alfa < 0,5 que baja poco a poco (desenfoque gaussiano de la
    mascara), y el juego la mezcla con semitransparencia. El color de la hoja se extiende a la
    franja (convolucion normalizada) para que el borde no se oscurezca con el fondo de la textura.
    """
    from scipy.ndimage import gaussian_filter
    core = (a >= 0.5).astype(np.float32)
    fringe = gaussian_filter(core, sigma, mode='constant')
    out_a = np.where(core > 0, a, 0.49 * np.clip(fringe / 0.5, 0.0, 1.0) ** 1.3)
    out_rgb = rgb.copy()
    w = gaussian_filter(core, sigma * 1.5, mode='constant')
    col = np.stack([gaussian_filter(rgb[..., c] * core, sigma * 1.5, mode='constant') for c in range(3)], -1)
    wide_w = gaussian_filter(core, sigma * 5, mode='constant')
    wide = np.stack([gaussian_filter(rgb[..., c] * core, sigma * 5, mode='constant') for c in range(3)], -1)
    bleed = np.where(w[..., None] > 1e-3, col / np.maximum(w, 1e-6)[..., None], wide / np.maximum(wide_w, 1e-6)[..., None])
    out_rgb = np.where(core[..., None] > 0, rgb, bleed)
    return np.clip(out_rgb, 0, 1).astype(np.float32), out_a.astype(np.float32)

def clut(rgb):
    """Realce de microcontraste (lectura a baja resolucion) + paleta indexada de CLUT colores"""
    im = Image.fromarray((rgb * 255 + 0.5).astype(np.uint8), 'RGB')
    im = im.filter(ImageFilter.UnsharpMask(radius=1.0, percent=80, threshold=1))
    q = im.quantize(colors=CLUT, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).convert('RGB')
    return np.asarray(q).astype(np.float32) / 255.0

def main():
    layers = []
    for name in LAYERS:
        base = VARIANTS[name][0] if name in VARIANTS else name
        own = name in VARIANTS and name in GEN  # variante con receta propia
        rgb, a = GEN[name]() if own else (GEN[base]() if base in GEN else GEN_CARDS[base]())
        if name in VARIANTS and not own:  # misma receta, otro encuadre: giro + desplazamiento (repetible)
            v = VARIANTS[name]
            rgb = np.roll(np.rot90(rgb, v[5]), (S // 3, S // 5), (0, 1)); a = np.roll(np.rot90(a, v[5]), (S // 3, S // 5), (0, 1))
        rgb = np.clip(rgb, 0, 1); a = np.clip(a, 0, 1)
        src = name in PHOTO_SRC and os.path.exists(os.path.join(SRC, PHOTO_SRC[name][0][0] + '.png'))
        if src:
            rgb, a = from_photo(name, rgb, a)
        if name in VARIANTS:
            rgb = np.clip(rgb * np.array(VARIANTS[name][4], np.float32), 0, 1)
        if base in PHOTO:  # las fotos ya traen su luz: el pase "foto" se aplica a la mitad
            rgb = photo(rgb, a, PHOTO[base][0] * (0.45 if src else 1.0), PHOTO[base][1], LAYERS.index(name) * 31 + 5)
        if base in WEATHER:
            rgb = weather(rgb, a, name, LAYERS.index(name) * 53 + 900)
        rgb = clut(rgb)
        if name in CARDS or (name in VARIANTS and VARIANTS[name][0] in CARDS):
            rgb, a = feather_card(rgb, a)
        img = np.concatenate([rgb, a[..., None]], -1)
        layers.append((img * 255 + 0.5).astype(np.uint8))
        print('  %-12s media %s' % (name, np.round(rgb.reshape(-1, 3).mean(0), 2)))
    # Salida: las recetas se dibujan a 128 px y se reducen a OUT px (filtro Lanczos + enfoque, para
    # que los rasgos sigan leyendose) y se comprimen en BC3/DXT5: 1 byte por texel en vez de 4
    O = OUT
    mips = int(math.log2(O)) + 1
    out = os.path.join(ROOT, 'assets', 'textures', 'surfaces.hztex')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    chains = []
    for i, L in enumerate(layers):
        im = Image.fromarray(L, 'RGBA')
        if O != S:
            rgb_ = Image.fromarray(L[..., :3]).resize((O, O), Image.LANCZOS).filter(ImageFilter.UnsharpMask(radius=0.8, percent=60, threshold=1))
            a_ = Image.fromarray(L[..., 3]).resize((O, O), Image.BOX if LAYERS[i] in CARDS else Image.LANCZOS)
            if LAYERS[i] in BN_COVER:  # pinos importados: la misma cobertura que la textura original
                a_ = Image.fromarray((match_cover(np.asarray(a_).astype(np.float32) / 255.0, BN_COVER[LAYERS[i]]) * 255 + 0.5).astype(np.uint8))
            im = Image.merge('RGBA', (*rgb_.split(), a_))
        chain = []
        for m in range(mips):
            sz = max(1, O >> m)
            chain.append(np.asarray(im.resize((sz, sz), Image.BOX) if m else im))
        if LAYERS[i] in CARDS: chain = coverage_mips(chain)
        chains.append(chain)
    blobs = [[bcn.encode_bc3(c[m]) for c in chains] for m in range(mips)]
    with open(out, 'wb') as f:
        f.write(b'HZTEX002')
        f.write(struct.pack('<IIII', O, len(layers), mips, 3))  # 3 = BC3 (DXT5) sRGB
        for m in range(mips):              # por mip, todas las capas seguidas
            for b in blobs[m]:
                f.write(b)
    print('escrito %s (%.2f MB, %d capas de %d px BC3, %d mips)' % (out, os.path.getsize(out) / 1e6, len(layers), O, mips))
    # hoja de contacto para revisar (lo que vera el juego: comprimido y descomprimido)
    layers = [bcn.decode_bc3(blobs[0][i], O, O) for i in range(len(layers))]
    S_ = O * 2
    rows = (len(layers) + 6) // 7
    sheet = Image.new('RGB', (S_ * 7, S_ * rows), (90, 90, 96))
    for i, L in enumerate(layers):
        L = np.asarray(Image.fromarray(L, 'RGBA').resize((S_, S_), Image.NEAREST))
        im = Image.fromarray(L, 'RGBA')
        if LAYERS[i] in CARDS:  # tarjetas: se muestran recortadas por el alpha test sobre gris
            a = (L[..., 3] >= 128).astype(np.uint8) * 255
            sheet.paste(Image.fromarray(L[..., :3]), ((i % 7) * S_, (i // 7) * S_), Image.fromarray(a))
        else:
            sheet.paste(im.convert('RGB'), ((i % 7) * S_, (i // 7) * S_))
    sheet.save(os.path.join(ROOT, 'docs', 'texturas_preview.png'))
    bake_cards_hi()

HI = 256  # resolucion de las tarjetas importadas en cards_hi.hztex

def bake_cards_hi():
    """assets/textures/cards_hi.hztex: las ultimas capas del array principal (follaje de los arboles
    de bosque, techo de hojas y tarjetas del mod) a HI px. Las recetas se redibujan a HI px; las
    del mod se leen del PNG original. Misma paleta CLUT, borde gradual y cobertura."""
    global S, W4, K
    out = os.path.join(ROOT, 'assets', 'textures', 'cards_hi.hztex')
    first = LAYERS.index('SUGICARD')
    names = LAYERS[first:]
    mips = int(math.log2(HI)) + 1
    chains = []
    for name in names:
        if name == 'CHARACTER':  # atlas opaco: tal cual, sin paleta ni borde de tarjeta
            im = Image.open(CHAR_ATLAS).convert('RGBA').resize((HI, HI), Image.LANCZOS)
            top = Image.fromarray(np.asarray(im).copy(), 'RGBA')
            chains.append([np.asarray(top.resize((max(1, HI >> m),) * 2, Image.BOX) if m else top) for m in range(mips)])
            continue
        if name in BN_LAYERS:
            im = Image.open(os.path.join(BN_DIR, name[3:].lower() + '.png')).convert('RGBA')
            a0 = np.asarray(im.getchannel('A')).astype(np.float32) / 255.0
            cov = float((a0 >= 0.5).mean())
            rgb = np.asarray(im.convert('RGB').resize((HI, HI), Image.LANCZOS)).astype(np.float32) / 255.0
            a = match_cover(np.asarray(im.getchannel('A').resize((HI, HI), Image.BOX)).astype(np.float32) / 255.0, cov)
            rgb, a = bleed(rgb, a)
        else:
            s0, w0, k0 = S, W4, K
            S, W4, K = HI, HI * SS, HI / 256.0
            try:
                rgb, a = GEN_CARDS[name]()
            finally:
                S, W4, K = s0, w0, k0
        rgb = clut(rgb)
        rgb, a = feather_card(rgb, a, sigma=2.6 * HI / 128)
        L = (np.concatenate([rgb, a[..., None]], -1) * 255 + 0.5).astype(np.uint8)
        top = Image.fromarray(L, 'RGBA')
        chain = [np.asarray(top.resize((max(1, HI >> m),) * 2, Image.BOX) if m else top) for m in range(mips)]
        chains.append(coverage_mips(chain))
    blobs = [[bcn.encode_bc3(c[m]) for c in chains] for m in range(mips)]
    with open(out, 'wb') as f:
        f.write(b'HZTEX002')
        f.write(struct.pack('<IIII', HI, len(chains), mips, 3))
        for m in range(mips):
            for b in blobs[m]:
                f.write(b)
    print('escrito %s (%.2f MB, %d tarjetas de %d px BC3: %s)' % (out, os.path.getsize(out) / 1e6, len(chains), HI, ', '.join(names)))
    sheet = Image.new('RGB', (HI * len(chains), HI), (90, 110, 150))
    for i, c in enumerate(chains):
        im = Image.fromarray(np.asarray(c[0]), 'RGBA')
        sheet.paste(im.convert('RGB'), (i * HI, 0), Image.fromarray(((np.asarray(c[0])[..., 3] >= 128) * 255).astype(np.uint8)))
    sheet.save(os.path.join(ROOT, 'docs', 'tarjetas_hi_preview.png'))

if __name__ == '__main__':
    if '--size' in sys.argv:
        OUT = int(sys.argv[sys.argv.index('--size') + 1])
    main()
