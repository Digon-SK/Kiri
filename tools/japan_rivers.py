# -*- coding: utf-8 -*-
"""
Rios reales de Japon para el mapa horneado (lo llama tools/japan_map.py).

Cada rio se da con su curso real (lon/lat, de la fuente a la desembocadura) y el tipo de final: el mar,
un lago, otro rio (afluente) o un punto fijo (el Sumida de Edo, la garganta de Takachiho). Entre los
puntos del curso el cauce busca el fondo del valle (camino de coste minimo sobre el relieve), se suaviza
y meandrea en los llanos. El nivel del agua baja siempre hacia la desembocadura (minimo acumulado y
suavizado del relieve a lo largo del cauce); los afluentes terminan al nivel del rio principal.

Resultado:
  - el relieve macro tallado: valle en V en la montana, cauce y vega en el llano;
  - la franja de agua de cada rio en el canal de nivel del agua, marcada (bit bajo = 1) para que el
    motor la distinga de lagos y mar;
  - assets/world/japan_rivers.bin: muestras del cauce cada ~6 m (x, z, nivel, semiancho) para que el
    motor talle el cauce fino (texeles del mapa de ~19 m) y dibuje el agua.
"""
import math, struct, zlib
import numpy as np
import scipy.ndimage as ndi
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import dijkstra
from scipy.spatial import cKDTree

STEP = 6.0          # separacion de las muestras del cauce (m)
SEA_FILLED = 0.55   # por debajo de este nivel el cauce lo llena el mar (agua a cota 0)

# Takachiho (game/JapanLandmarks.cpp): garganta con el agua a 107 m entre T-(215,85) y T+(215,85)
_T = (-12600.0, 11890.0)
TAKACHIHO_W = (_T[0] - 215.0, _T[1] - 85.0)
TAKACHIHO_E = (_T[0] + 215.0, _T[1] + 85.0)
TAKACHIHO_LEVEL = 107.0
# Edo (game/EdoCity.cpp): el Sumida empieza en S(800, -1450) del trazado (al nivel del mar)
EDO_SUMIDA_N = (6118.0 + 388.0, 2960.0 - 661.0)
# zona del relieve de la ciudad (EdoRelief::at): ni se talla ni se marca agua (la ciudad lo hace)
EDO_BOX = (6118.0 - 518.0, 2960.0 - 912.0, 6118.0 + 828.0, 2960.0 + 602.0)

# (nombre, curso [lon/lat o ('w', x, z) en metros del mundo], semiancho fuente -> desembocadura (m),
#  final: 'sea' | 'lake' | 'join:<rio>' | ('level', cota), inicio: None | 'lake' | ('level', cota))
RIVERS = [
    # ---------------- Hokkaido ----------------
    ('Ishikari', [(143.0,43.62),(142.92,43.72),(142.77,43.84),(142.55,43.8),(142.36,43.77),(142.2,43.73),(142.03,43.71),
                  (141.9,43.55),(141.8,43.32),(141.6,43.13),(141.45,43.18),(141.3,43.3)], (4, 40), 'sea', None),
    ('Sorachi', [(142.55,43.12),(142.42,43.3),(142.3,43.45),(142.1,43.52),(141.93,43.55)], (4, 16), 'join:Ishikari', None),
    ('Tokachi', [(142.68,43.36),(142.78,43.2),(142.9,43.05),(143.15,42.95),(143.42,42.9),(143.58,42.76),(143.7,42.6)], (4, 30), 'sea', None),
    ('Kushiro', [(144.36,43.6),(144.42,43.48),(144.55,43.33),(144.5,43.15),(144.4,43.02),(144.38,42.9)], (5, 20), 'sea', 'lake'),
    # ---------------- Tohoku ----------------
    ('Kitakami', [(141.2,40.25),(141.15,39.72),(141.12,39.35),(141.13,38.95),(141.2,38.65),(141.3,38.4),(141.32,38.3)], (4, 30), 'sea', None),
    ('Mogami', [(140.15,37.78),(140.1,37.95),(140.22,38.15),(140.3,38.4),(140.32,38.68),(140.15,38.78),(139.95,38.85),
                (139.8,38.92),(139.7,38.95)], (4, 28), 'sea', None),
    ('Agano', [(140.05,37.48),(139.92,37.52),(139.8,37.6),(139.6,37.68),(139.4,37.8),(139.2,37.98),(139.15,38.05)], (6, 28), 'sea', 'lake'),
    # ---------------- Chubu: Alpes ----------------
    ('Shinano', [(138.72,35.92),(138.55,36.12),(138.45,36.28),(138.25,36.4),(138.2,36.65),(138.35,36.85),(138.6,37.02),
                 (138.82,37.4),(138.95,37.7),(139.05,37.92),(139.07,38.0)], (5, 38), 'sea', None),
    ('Azusa', [(137.66,36.24),(137.72,36.19),(137.82,36.19),(137.92,36.22),(137.92,36.36),(138.02,36.47),(138.12,36.58),
               (138.2,36.63)], (3, 22), 'join:Shinano', None),
    ('Kurobe', [(137.64,36.42),(137.67,36.57),(137.66,36.72),(137.58,36.84),(137.47,36.92),(137.42,36.96)], (3, 18), 'sea', None),
    ('Jinzu', [(137.27,36.1),(137.24,36.3),(137.22,36.5),(137.21,36.72),(137.21,36.8)], (4, 22), 'sea', None),
    ('Kiso', [(137.76,36.03),(137.7,35.88),(137.62,35.72),(137.52,35.56),(137.35,35.46),(137.1,35.42),(136.85,35.32),
              (136.74,35.12),(136.7,35.0)], (4, 32), 'sea', None),
    ('Tenryu', [(138.08,36.05),(138.04,35.98),(138.0,35.85),(137.99,35.72),(137.97,35.58),(137.94,35.42),(137.88,35.22),
                (137.8,34.95),(137.78,34.68)], (6, 28), 'sea', 'lake'),
    ('Fuji', [(138.3,35.86),(138.42,35.72),(138.52,35.62),(138.47,35.45),(138.43,35.3),(138.55,35.16),(138.62,35.1)], (4, 24), 'sea', None),
    # ---------------- Kanto ----------------
    ('Tone', [(139.0,36.88),(139.05,36.65),(139.1,36.42),(139.35,36.5),(139.7,36.55),(140.1,36.52),(140.45,36.35),(140.65,36.02),
              (140.82,35.76),(140.9,35.72)], (5, 40), 'sea', None),
    ('Kinu', [(139.47,36.74),(139.6,36.75),(139.75,36.65),(139.88,36.55),(139.98,36.53)], (3, 16), 'join:Tone', 'lake'),
    ('Arakawa', [(138.85,35.92),(139.08,35.99),(139.15,36.1),(139.35,36.15),(139.6,36.3),(139.85,36.33),('w',) + EDO_SUMIDA_N],
     (4, 18), ('level', 0.0), None),
    # ---------------- Kinki ----------------
    ('Yodo', [(135.97,35.04),(135.9,34.96),(135.82,34.9),(135.7,34.86),(135.56,34.77),(135.44,34.68),(135.38,34.66)], (14, 34), 'sea', 'lake'),
    ('Katsura', [(135.42,35.12),(135.55,35.04),(135.665,35.012),(135.71,34.94),(135.7,34.87)], (4, 16), 'join:Yodo', None),
    ('Kinokawa', [(136.05,34.28),(135.92,34.37),(135.8,34.36),(135.6,34.31),(135.38,34.25),(135.17,34.22),(135.1,34.22)], (4, 22), 'sea', None),
    ('Kumano', [(135.72,34.18),(135.76,34.0),(135.77,33.85),(135.88,33.77),(135.99,33.72),(136.05,33.7)], (4, 22), 'sea', None),
    # ---------------- Shikoku ----------------
    ('Shimanto', [(133.12,33.45),(133.02,33.35),(132.86,33.25),(132.9,33.1),(132.95,32.97),(132.97,32.9)], (4, 20), 'sea', None),
    ('Yoshino', [(133.3,33.72),(133.55,33.78),(133.78,33.88),(134.0,34.03),(134.3,34.06),(134.58,34.08),(134.65,34.08)], (4, 26), 'sea', None),
    # ---------------- Kyushu ----------------
    ('Chikugo', [(131.15,33.05),(131.0,33.25),(130.75,33.32),(130.5,33.3),(130.36,33.15),(130.3,33.1)], (4, 24), 'sea', None),
    ('Gokase', [(131.12,32.62),(131.2,32.68),(131.27,32.7),('w',) + TAKACHIHO_W], (3, 8), ('level', TAKACHIHO_LEVEL + 0.5), None),
    ('Gokase bajo', [('w',) + TAKACHIHO_E, (131.45,32.7),(131.58,32.62),(131.68,32.58),(131.75,32.57)], (7, 16), 'sea',
     ('level', TAKACHIHO_LEVEL)),
]


def smin(a, b, k):
    h = np.maximum(k - np.abs(a - b), 0.0) / k
    return np.minimum(a, b) - h * h * k * 0.25


def carve(jm, height, land, lake_id, lake_levels, wall_slope):
    """Talla los rios en 'height' (in situ). Devuelve (nivel del agua de los rios por texel (nan fuera),
    distancia al borde del cauce por texel (inf lejos), lista de rios para el motor)."""
    N, TEX, MINX, MINZ = jm.N, jm.TEX, jm.MINX, jm.MINZ
    h0 = height.copy()  # relieve sin tallar: el perfil de cada rio se mide aqui

    def W(p):
        return (p[1], p[2]) if p[0] == 'w' else jm.to_world(*p)

    def px(x, z):  # mundo -> indice de texel (fila, columna)
        return int(np.clip((z - MINZ) / TEX, 0, N - 1)), int(np.clip((x - MINX) / TEX, 0, N - 1))

    def sample(arr, x, z, order=1):
        r = (np.asarray(z) - MINZ) / TEX - 0.5
        c = (np.asarray(x) - MINX) / TEX - 0.5
        return ndi.map_coordinates(arr, [np.atleast_1d(r), np.atleast_1d(c)], order=order, mode='nearest')

    def valley_path(a, b, allow_water):
        """Camino de coste minimo de a a b (mundo) por el fondo de los valles (texeles, 8 vecinos)."""
        ra, ca = px(*a)
        rb, cb = px(*b)
        pad = max(40, int(0.35 * math.hypot(rb - ra, cb - ca)))
        r0, r1 = max(min(ra, rb) - pad, 0), min(max(ra, rb) + pad, N - 1)
        c0, c1 = max(min(ca, cb) - pad, 0), min(max(ca, cb) + pad, N - 1)
        hw = h0[r0:r1 + 1, c0:c1 + 1]
        H, Wd = hw.shape
        cost = 1.0 + np.maximum(hw, 0.0) / 22.0
        wet = ~land[r0:r1 + 1, c0:c1 + 1] | (lake_id[r0:r1 + 1, c0:c1 + 1] > 0)
        if not allow_water:
            cost = np.where(wet, cost + 80.0, cost)
        idx = np.arange(H * Wd).reshape(H, Wd)
        rows, cols, wts = [], [], []
        for dr, dc in ((0, 1), (1, 0), (1, 1), (1, -1)):
            ra_, rb_ = slice(0, H - dr), slice(dr, H)
            ca_, cb_ = slice(max(0, -dc), Wd - max(0, dc)), slice(max(0, dc), Wd - max(0, -dc))
            i1 = idx[ra_, ca_].ravel()
            i2 = idx[rb_, cb_].ravel()
            w = 0.5 * (cost[ra_, ca_].ravel() + cost[rb_, cb_].ravel()) * math.hypot(dr, dc)
            rows += [i1, i2]; cols += [i2, i1]; wts += [w, w]
        g = coo_matrix((np.concatenate(wts), (np.concatenate(rows), np.concatenate(cols))), shape=(H * Wd, H * Wd)).tocsr()
        src = idx[ra - r0, ca - c0]
        dst = idx[rb - r0, cb - c0]
        _, pred = dijkstra(g, indices=src, return_predecessors=True)
        path = [dst]
        while path[-1] != src and pred[path[-1]] >= 0:
            path.append(pred[path[-1]])
        path.reverse()
        pr, pc = np.divmod(np.array(path), Wd)
        xs = MINX + (pc + c0 + 0.5) * TEX
        zs = MINZ + (pr + r0 + 0.5) * TEX
        xs[0], zs[0], xs[-1], zs[-1] = a[0], a[1], b[0], b[1]
        return xs, zs

    def resample(xs, zs, step):
        d = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(xs), np.diff(zs)))])
        n = max(int(d[-1] / step), 1)
        s = np.linspace(0.0, d[-1], n + 1)
        return np.interp(s, d, xs), np.interp(s, d, zs)

    rivers = {}
    order = []
    river_level = np.full((N, N), np.nan)
    river_edge = np.full((N, N), np.inf)   # distancia al borde del agua (negativa dentro del cauce)
    is_bed = np.zeros((N, N), bool)        # lecho de algun rio ya tallado (los diques no lo tapan)
    gy, gx = np.gradient(h0, TEX)
    slope_map = np.hypot(gx, gy)
    ex0, ez0, ex1, ez1 = EDO_BOX

    for name, course, (w0, w1), end, start in RIVERS:
        pts = [W(p) for p in course]
        xs, zs = [], []
        for i in range(len(pts) - 1):
            allow = (i == len(pts) - 2) or (i == 0 and start == 'lake')
            a, b = valley_path(pts[i], pts[i + 1], allow)
            if i:
                a, b = a[1:], b[1:]
            xs.append(a); zs.append(b)
        xs = np.concatenate(xs); zs = np.concatenate(zs)
        # suavizado (el camino de texeles va en escalera) y remuestreo
        xs, zs = resample(xs, zs, TEX * 0.5)
        for _ in range(2):
            xs[1:-1] = ndi.gaussian_filter1d(xs, 3.0, mode='nearest')[1:-1]
            zs[1:-1] = ndi.gaussian_filter1d(zs, 3.0, mode='nearest')[1:-1]
        xs, zs = resample(xs, zs, STEP)
        # meandros: desplazamiento lateral, mayor en el llano y en los rios anchos
        tx, tz = np.gradient(xs), np.gradient(zs)
        tl = np.hypot(tx, tz) + 1e-9
        nx, nz = -tz / tl, tx / tl
        s = np.arange(len(xs)) * STEP
        t = s / max(s[-1], 1.0)
        wid = w0 + (w1 - w0) * t ** 0.85
        flat = 1.0 - jm.smoothstep(0.04, 0.2, sample(slope_map, xs, zs))
        flat = ndi.gaussian_filter1d(flat, 40, mode='nearest')
        lam = 170.0 + 9.0 * wid
        ph = np.cumsum(STEP / lam) * 2 * math.pi
        rnd = np.random.default_rng(zlib.crc32(name.encode()))
        wob = np.sin(ph + rnd.uniform(0, 6.3)) * 0.75 + np.sin(ph * 0.43 + rnd.uniform(0, 6.3)) * 0.5
        amp = (5.0 + 1.1 * wid) * (0.25 + 0.75 * flat)
        off = ndi.gaussian_filter1d(wob * amp, 6, mode='nearest')
        off *= jm.smoothstep(0, 200, s) * jm.smoothstep(0, 200, s[-1] - s)  # los extremos no se mueven
        xs, zs = resample(xs + nx * off, zs + nz * off, STEP)
        # recorte: empieza al salir de su lago, acaba al llegar al mar, a su lago o al rio principal
        rr = np.clip(((zs - MINZ) / TEX).astype(int), 0, N - 1)
        cc = np.clip(((xs - MINX) / TEX).astype(int), 0, N - 1)
        start_level = None
        if start == 'lake':
            lid = lake_id[rr[0], cc[0]]
            if lid > 0:
                start_level = lake_levels[lid - 1]
                k = 0
                while k < len(xs) - 2 and lake_id[rr[k + 1], cc[k + 1]] == lid:
                    k += 1
                xs, zs, rr, cc = xs[k:], zs[k:], rr[k:], cc[k:]
        elif isinstance(start, tuple):
            start_level = start[1]
        end_level = None
        if end == 'sea':
            sea = np.nonzero(~land[rr, cc])[0]
            sea = sea[sea > len(xs) // 3]
            if len(sea):
                k = sea[0] + 1
                xs, zs, rr, cc = xs[:k], zs[:k], rr[:k], cc[:k]
            end_level = 0.0
        elif end == 'lake':
            pass
        elif isinstance(end, str) and end.startswith('join:'):
            m = rivers[end[5:]]
            tree = cKDTree(np.stack([m['x'], m['z']], -1))
            dist, j = tree.query(np.stack([xs, zs], -1))
            hit = np.nonzero(dist < m['w'][j] + 2.0)[0]
            hit = hit[hit > len(xs) // 3]
            k = hit[0] if len(hit) else len(xs) - 1
            jm_ = j[k]
            xs = np.append(xs[:k], m['x'][jm_]); zs = np.append(zs[:k], m['z'][jm_])
            end_level = float(m['L'][jm_])
        elif isinstance(end, tuple):
            end_level = end[1]
        s = np.arange(len(xs)) * STEP
        s = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(xs), np.diff(zs)))])
        S = s[-1]
        t = s / max(S, 1.0)
        wid = w0 + (w1 - w0) * t ** 0.85

        # nivel del agua: siempre cuesta abajo, un poco bajo el terreno, suavizado
        hs = sample(h0, xs, zs)
        s0 = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(xs), np.diff(zs)))])
        L = hs - 1.2
        if start_level is not None:
            L = np.minimum(L, start_level)
        L = np.minimum.accumulate(L)
        if isinstance(start, tuple):
            # nace a una cota fija (salida de la garganta de Takachiho): baja desde ahi como mucho un 30 %
            L = np.maximum(L, start_level - s0 * 0.3)
        for _ in range(4):
            L = np.minimum.accumulate(np.minimum(L, ndi.gaussian_filter1d(L, 30, mode='nearest')))
        if end_level is not None:
            if end != 'sea':
                # llega a su cota final (rio principal, garganta, Edo) sin un salto: como mucho un 20 % de
                # pendiente en el ultimo tramo. Al mar no hace falta: la costa ya esta a cota baja y, si
                # es un acantilado, el rio cae al mar en cascada.
                L = np.minimum(L, end_level + (S - s) * 0.2)
            L = np.maximum(L, end_level)
            L[-1] = end_level
        # dentro de Edo el mapa no marca agua (la ciudad es un paraje): el tramo final, de marea, llega a la
        # cota del mar al entrar y lo llena el mar hasta el Sumida
        inbox = (xs > ex0) & (xs < ex1) & (zs > ez0) & (zs < ez1)
        if inbox.any():
            sb = s[int(np.argmax(inbox))]
            L = np.minimum(L, max(end_level or 0.0, 0.0) + np.maximum(sb - s, 0.0) * 0.2)
        L = np.maximum(L, 0.0)
        rivers[name] = dict(x=xs, z=zs, L=L, w=wid)
        order.append(name)
        # control: cuanto queda el agua por encima del terreno (el cauce no lo talla: inundaria la vega)
        over = L - hs
        print('  rio %-12s %5.1f km de juego, nivel %6.1f -> %5.1f m, sobre el terreno: max %4.1f m, %3.0f m de cauce'
              % (name, S / 1000.0, L[0], L[-1], over.max(), (over > 1.0).sum() * STEP))

        # --- tallado macro y franja de agua (solo tierra fuera de lagos y de la ciudad de Edo)
        R = 320.0
        rlo, clo = px(xs.min() - R, zs.min() - R)
        rhi, chi = px(xs.max() + R, zs.max() + R)
        sl = (slice(rlo, rhi + 1), slice(clo, chi + 1))
        rows, cols = np.mgrid[sl]
        X = MINX + (cols + 0.5) * TEX
        Z = MINZ + (rows + 0.5) * TEX
        tree = cKDTree(np.stack([xs, zs], -1))
        d, j = tree.query(np.stack([X.ravel(), Z.ravel()], -1), distance_upper_bound=R)
        d = d.reshape(X.shape)
        j = np.minimum(j.reshape(X.shape), len(xs) - 1)
        near = np.isfinite(d)
        Lj = L[j]
        Ls = np.where(Lj > SEA_FILLED, Lj, 0.0)
        wj = wid[j]
        ok = near & land[sl] & (lake_id[sl] == 0) & ~((X > ex0) & (X < ex1) & (Z > ez0) & (Z < ez1))
        hh = height[sl]
        # la vega queda por encima del agua: smin(k=6) baja hasta 1.5 m del menor de los dos
        target = Ls + 2.0 + np.maximum(d - wj - 10.0, 0.0) * wall_slope[sl]
        new = smin(hh, target, 6.0)
        # el cauce del mapa mide al menos dos texeles: su relieve bilineal baja del nivel del agua y
        # recorta el agua del rio en el motor (water.frag) aunque el rio sea estrecho
        bed = d < np.maximum(wj - 9.0, 19.0)
        new = np.where(bed, np.minimum(new, Ls - 1.0), new)
        # diques naturales: si el agua va por encima de la llanura (un afluente que llega al nivel del rio
        # principal), el rio deposita a sus lados y la vega no se inunda
        levee = Ls + 0.8 - np.maximum(d - wj - 15.0, 0.0) * 0.12
        new = np.where(~bed & ~is_bed[sl] & (Lj > SEA_FILLED), np.maximum(new, levee), new)
        is_bed[sl] |= ok & bed
        height[sl] = np.where(ok, new, hh)
        edge = d - wj
        better = ok & (edge < river_edge[sl])
        river_edge[sl] = np.where(better, edge, river_edge[sl])
        lv = river_level[sl]
        river_level[sl] = np.where(better, np.where(Lj > SEA_FILLED, Lj, np.nan), lv)

    river_level = np.where(river_edge < 45.0, river_level, np.nan)
    # fuera del lecho, donde el terreno queda bajo el agua (el rio va a media ladera o pasado el dique), la
    # franja no vale: si no, el agua quedaria colgada en la ladera
    river_level = np.where(~is_bed & (river_edge > 0.0) & (height < river_level - 0.3), np.nan, river_level)
    return river_level, river_edge, [(n, rivers[n]) for n in order]


def write(path, rivers):
    with open(path, 'wb') as f:
        f.write(b'HZRIV001')
        f.write(struct.pack('<I', len(rivers)))
        for name, r in rivers:
            nb = name.encode('utf-8')
            f.write(struct.pack('<B', len(nb)))
            f.write(nb)
            n = len(r['x'])
            f.write(struct.pack('<I', n))
            f.write(np.stack([r['x'], r['z'], r['L'], r['w']], -1).astype('<f4').tobytes())
