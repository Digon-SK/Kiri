# -*- coding: utf-8 -*-
"""
Horneado del mapa de Japon de Kiri.

Genera assets/world/japan.hzmap a partir de datos geograficos simplificados (lon/lat reales):
  - costas de las islas principales y menores (escala horizontal 1:80)
  - cordilleras, volcanes, llanuras y lagos (relieve exagerado con libertades artisticas)
  - biomas de Japon (boreal de Hokkaido, hayedos de Tohoku, Alpes, mar de arboles de Aokigahara,
    cedros gigantes de Yakushima, dunas de Tottori, karst de Akiyoshidai, infiernos de Beppu,
    bosques de escarcha de Zao, subtropical de Okinawa, manglares de Iriomote...)

Las Ryukyu se acercan a Kyushu (como el recuadro de los mapas) para que el mundo sea jugable.
El motor anade el detalle fino (ruido) encima de este mapa.

Uso:  python tools/japan_map.py        (escribe assets/world/japan.hzmap y docs/mapa_japon_preview.png)
"""
import os, struct, sys, math
import numpy as np
import scipy.ndimage as ndi
from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
N = 3072                      # resolucion del mapa (texeles por lado)
SIZE = 57344.0                # metros por lado (~18.7 m por texel)
MINX, MINZ = -30700.0, -26000.0
TEX = SIZE / N
LON0, LAT0 = 137.0, 37.0
SCALE = 40.0                  # 1:40 en horizontal (mundo de ~57 km)
M_LAT = 111320.0 / SCALE
M_LON = M_LAT * math.cos(math.radians(LAT0))
VS = 0.15                     # metros reales -> metros de juego (relieve exagerado ~6x: laderas suaves)
VH = 1.15                     # escala de las alturas de volcanes
SS = 2                        # supersampling para las mascaras

# ----------------------------------------------------------------------------------------
# Biomas (deben coincidir con engine/world/WorldMap.h)
B = dict(OCEAN=0, TEMPERATE=1, CEDAR=2, BEECH=3, BOREAL=4, ALPINE=5, VOLCANIC=6, BAMBOO=7, SUBTROPICAL=8,
         MANGROVE=9, ANCIENT_CEDAR=10, SEA_OF_TREES=11, DUNES=12, KARST=13, WETLAND=14, RIME=15, FLOWERS=16,
         AUTUMN=17, COASTAL_PINE=18, SUSUKI=19, HELLS=20, BLOSSOM=21, CITY=22, MEADOW=23, MIXED=24, LAUREL=25)

# Color de suelo por bioma (valores de pantalla)
GROUND = {
    B['TEMPERATE']: (0.50, 0.68, 0.38), B['CEDAR']: (0.30, 0.46, 0.33), B['BEECH']: (0.50, 0.64, 0.34),
    B['BOREAL']: (0.36, 0.50, 0.40), B['ALPINE']: (0.58, 0.62, 0.46), B['VOLCANIC']: (0.33, 0.29, 0.31),
    B['BAMBOO']: (0.55, 0.70, 0.42), B['SUBTROPICAL']: (0.42, 0.72, 0.40), B['MANGROVE']: (0.40, 0.44, 0.32),
    B['ANCIENT_CEDAR']: (0.28, 0.56, 0.34), B['SEA_OF_TREES']: (0.20, 0.38, 0.28), B['DUNES']: (0.93, 0.82, 0.62),
    B['KARST']: (0.64, 0.74, 0.44), B['WETLAND']: (0.58, 0.62, 0.40), B['RIME']: (0.90, 0.93, 0.98),
    B['FLOWERS']: (0.62, 0.70, 0.40), B['AUTUMN']: (0.66, 0.48, 0.32), B['COASTAL_PINE']: (0.68, 0.70, 0.48),
    B['SUSUKI']: (0.80, 0.70, 0.46), B['HELLS']: (0.72, 0.42, 0.32), B['BLOSSOM']: (0.64, 0.70, 0.46),
    B['CITY']: (0.62, 0.57, 0.47), B['MEADOW']: (0.60, 0.72, 0.38), B['MIXED']: (0.44, 0.58, 0.32),
    B['LAUREL']: (0.27, 0.42, 0.26),
}

# ----------------------------------------------------------------------------------------
# Costas (lon, lat), en orden alrededor de cada isla
HOKKAIDO = [(141.94,45.52),(142.2,45.3),(142.6,44.95),(142.95,44.6),(143.35,44.35),(143.9,44.15),(144.27,44.02),
    (144.65,43.92),(145.0,44.15),(145.33,44.35),(145.19,44.02),(145.13,43.66),(145.32,43.6),(145.25,43.5),(145.58,43.33),
    (145.82,43.38),(145.6,43.26),(145.1,43.08),(144.85,43.0),(144.38,42.98),(144.0,42.95),(143.65,42.65),(143.35,42.28),
    (143.25,41.93),(142.93,42.13),(142.77,42.16),(142.37,42.33),(141.93,42.57),(141.6,42.63),(141.35,42.55),(141.1,42.42),
    (140.97,42.3),(140.85,42.47),(140.7,42.58),(140.45,42.55),(140.38,42.48),(140.58,42.1),(140.82,42.03),(141.15,41.8),
    (140.95,41.72),(140.72,41.77),(140.43,41.68),(140.2,41.4),(140.08,41.45),(140.12,41.87),(140.1,42.13),(139.85,42.45),
    (140.05,42.7),(140.23,42.8),(140.5,42.98),(140.35,43.33),(140.78,43.2),(141.0,43.2),(141.3,43.2),(141.42,43.4),
    (141.52,43.85),(141.63,43.94),(141.7,44.37),(141.75,44.88),(141.62,45.2),(141.67,45.42)]
HONSHU = [(140.91,41.53),(141.46,41.43),(141.4,40.95),(141.53,40.52),(141.8,40.2),(141.98,39.64),(142.07,39.55),
    (141.9,39.27),(141.73,39.03),(141.62,38.88),(141.55,38.4),(141.3,38.42),(141.07,38.36),(140.97,38.2),(140.95,37.8),
    (140.98,37.4),(140.95,37.0),(140.68,36.6),(140.58,36.3),(140.65,35.95),(140.87,35.72),(140.6,35.55),(140.4,35.4),
    (140.3,35.15),(140.1,34.98),(139.88,34.9),(139.83,34.98),(139.82,35.3),(139.9,35.38),(140.1,35.6),(139.8,35.68),
    (139.65,35.45),(139.68,35.28),(139.62,35.13),(139.55,35.28),(139.3,35.3),(139.15,35.25),(139.07,35.1),(139.1,34.95),
    (139.05,34.75),(138.95,34.65),(138.85,34.6),(138.76,34.75),(138.77,34.97),(138.85,35.1),(138.7,35.13),(138.5,35.02),
    (138.32,34.87),(138.23,34.6),(137.75,34.66),(137.55,34.68),(137.25,34.62),(137.0,34.58),(137.1,34.65),(137.33,34.73),
    (137.22,34.8),(137.05,34.8),(136.97,34.69),(136.88,34.85),(136.85,35.05),(136.63,34.97),(136.52,34.72),(136.75,34.5),
    (136.88,34.45),(136.9,34.27),(136.6,34.2),(136.2,34.05),(136.1,33.88),(135.99,33.72),(135.77,33.43),(135.55,33.55),
    (135.35,33.68),(135.15,33.88),(135.15,34.22),(135.32,34.45),(135.4,34.65),(135.2,34.68),(134.98,34.65),(134.68,34.75),
    (134.3,34.7),(133.95,34.58),(133.6,34.5),(133.38,34.42),(133.2,34.38),(132.9,34.3),(132.55,34.2),(132.45,34.33),
    (132.2,34.15),(132.1,33.92),(131.8,34.02),(131.57,33.98),(131.25,33.93),(130.93,33.94),(130.88,34.15),(131.18,34.38),
    (131.4,34.42),(131.85,34.68),(132.08,34.9),(132.45,35.15),(132.62,35.42),(132.9,35.52),(133.08,35.6),(133.3,35.55),
    (133.35,35.48),(133.7,35.5),(134.23,35.54),(134.6,35.65),(135.0,35.72),(135.22,35.78),(135.2,35.58),(135.4,35.5),
    (135.75,35.53),(136.07,35.66),(135.98,35.92),(136.12,36.18),(136.35,36.35),(136.6,36.6),(136.77,36.9),(136.73,37.2),
    (136.85,37.38),(137.05,37.42),(137.35,37.52),(137.2,37.3),(137.0,37.15),(136.98,36.9),(137.2,36.77),(137.45,36.83),
    (137.86,37.04),(138.25,37.18),(138.55,37.37),(138.85,37.7),(139.05,37.95),(139.47,38.22),(139.65,38.6),(139.83,38.92),
    (139.95,39.25),(140.05,39.72),(139.85,39.85),(139.7,39.95),(139.95,40.05),(140.0,40.25),(139.93,40.62),(140.05,40.8),
    (140.35,41.25),(140.55,41.1),(140.65,40.88),(140.75,40.83),(141.12,40.88),(141.22,41.15),(141.2,41.28),(141.0,41.25),
    (140.78,41.13),(140.86,41.43)]
SHIKOKU = [(134.6,34.2),(134.58,34.07),(134.7,33.88),(134.73,33.8),(134.42,33.55),(134.18,33.25),(133.9,33.48),
    (133.55,33.5),(133.28,33.38),(133.0,33.05),(132.95,32.9),(133.02,32.72),(132.85,32.75),(132.72,32.93),(132.5,33.2),
    (132.42,33.42),(132.02,33.34),(132.3,33.47),(132.55,33.62),(132.7,33.85),(132.85,34.05),(133.0,34.07),(133.28,33.97),
    (133.65,34.13),(133.85,34.32),(134.05,34.35),(134.4,34.23)]
KYUSHU = [(130.97,33.95),(131.0,33.78),(131.2,33.6),(131.45,33.58),(131.7,33.65),(131.72,33.45),(131.5,33.32),
    (131.65,33.25),(131.92,33.22),(131.9,32.95),(131.68,32.58),(131.62,32.35),(131.45,31.92),(131.38,31.6),(131.33,31.38),
    (131.1,31.45),(130.95,31.28),(130.67,31.0),(130.68,31.3),(130.72,31.5),(130.78,31.68),(130.6,31.62),(130.55,31.45),
    (130.65,31.25),(130.5,31.17),(130.3,31.25),(130.18,31.45),(130.2,31.8),(130.2,32.03),(130.4,32.2),(130.6,32.5),
    (130.6,32.68),(130.65,32.82),(130.45,33.0),(130.4,33.15),(130.27,33.18),(130.12,33.08),(130.05,32.88),(130.37,32.8),
    (130.35,32.65),(130.2,32.58),(130.12,32.73),(129.87,32.73),(129.75,32.57),(129.68,32.85),(129.75,33.05),(129.6,33.2),
    (129.72,33.38),(129.85,33.5),(130.05,33.47),(130.2,33.6),(130.4,33.62),(130.5,33.85),(130.68,33.92),(130.85,33.92)]

def ellipse(lon, lat, rx, ry=None, n=14, rot=0.0):
    ry = rx if ry is None else ry
    pts = []
    for i in range(n):
        a = 2 * math.pi * i / n
        x, y = math.cos(a) * rx, math.sin(a) * ry
        c, s = math.cos(rot), math.sin(rot)
        pts.append((lon + x * c - y * s, lat + x * s + y * c))
    return pts

ISLANDS = [HOKKAIDO, HONSHU, SHIKOKU, KYUSHU,
    [(138.5,38.33),(138.52,38.1),(138.44,38.06),(138.55,37.92),(138.4,37.8),(138.28,37.81),(138.25,37.97),(138.22,38.12),(138.35,38.25)],  # Sado
    [(134.98,34.6),(135.03,34.53),(134.92,34.22),(134.72,34.2),(134.78,34.35),(134.88,34.47)],  # Awaji
    ellipse(134.25,34.5,0.12,0.06),                                   # Shodoshima
    ellipse(133.22,36.25,0.1,0.07), ellipse(133.05,36.07,0.06,0.04), # Oki
    [(129.45,34.7),(129.5,34.55),(129.33,34.15),(129.2,34.15),(129.27,34.4),(129.33,34.65)],  # Tsushima
    ellipse(129.72,33.8,0.07,0.08),                                   # Iki
    ellipse(128.8,32.7,0.12,0.08,rot=0.6), ellipse(129.05,32.95,0.08,0.05,rot=0.6),  # Goto
    [(130.4,32.55),(130.25,32.6),(130.0,32.5),(129.98,32.25),(130.2,32.2),(130.35,32.35)],  # Amakusa
    [(130.97,30.85),(131.07,30.8),(131.0,30.4),(130.88,30.45),(130.93,30.65)],  # Tanegashima
    ellipse(130.53,30.34,0.17),                                       # Yakushima (agrandada)
    ellipse(141.24,45.18,0.09), ellipse(141.05,45.38,0.03,0.08),     # Rishiri, Rebun
    ellipse(139.45,42.15,0.05,0.1),                                   # Okushiri
    ellipse(139.38,34.73,0.07), ellipse(139.53,34.08,0.05), ellipse(139.8,33.1,0.06,0.04),  # Izu Oshima, Miyake, Hachijo
    ellipse(130.66,31.59,0.055),                                      # Sakurajima (en la bahia)
]
# Ryukyu: formas reales, desplazadas hacia Kyushu
def moved(poly, dx, dy): return [(a + dx, b + dy) for a, b in poly]
RYUKYU = [
    (moved([(129.7,28.5),(129.6,28.45),(129.3,28.28),(129.15,28.13),(129.35,28.15),(129.55,28.35)], 0.55, 1.2), 'amami'),
    (moved(ellipse(128.95,27.8,0.06,0.1), 0.55, 1.2), 'tokuno'),
    (moved([(128.27,26.87),(128.25,26.68),(127.97,26.42),(127.85,26.18),(127.7,26.1),(127.67,26.2),(127.75,26.4),
            (127.82,26.55),(127.85,26.65),(128.05,26.72),(128.15,26.82)], 1.15, 2.0), 'okinawa'),
    (moved(ellipse(125.3,24.78,0.1,0.08), 2.4, 2.85), 'miyako'),
    (moved([(124.3,24.6),(124.25,24.45),(124.1,24.33),(124.0,24.42),(124.15,24.5)], 2.6, 2.95), 'ishigaki'),
    (moved(ellipse(123.82,24.33,0.15,0.11), 2.6, 2.95), 'iriomote'),
]
OKI_DX, OKI_DY = 1.15, 2.0
IRI_DX, IRI_DY = 2.6, 2.95

# Lagos: (poligono, profundidad en m de juego, es_caldera)
LAKES = [
    ([(136.1,35.5),(136.25,35.38),(136.26,35.2),(136.0,35.02),(135.9,35.05),(136.02,35.27)], 12.0, False),  # Biwa
    (ellipse(140.85,42.6,0.07), 10.0, True), (ellipse(141.33,42.75,0.075,0.06), 14.0, True),             # Toya, Shikotsu
    (ellipse(144.35,43.62,0.08,0.06), 8.0, True), (ellipse(144.53,43.57,0.035), 10.0, True),              # Kussharo, Mashu
    (ellipse(144.1,43.45,0.04), 6.0, False), (ellipse(140.9,40.47,0.065), 10.0, True),                   # Akan, Towada
    (ellipse(140.67,39.72,0.045), 10.0, True), (ellipse(140.08,37.48,0.08,0.07), 8.0, False),            # Tazawa, Inawashiro
    (ellipse(139.47,36.74,0.035), 8.0, False), (ellipse(138.08,36.05,0.035), 5.0, False),                # Chuzenji, Suwa
    (ellipse(138.76,35.51,0.03,0.015,rot=0.3), 5.0, False), (ellipse(138.87,35.42,0.025,0.012), 5.0, False),  # Kawaguchi, Yamanaka
    (ellipse(140.4,36.05,0.12,0.07,rot=-0.5), 4.0, False), (ellipse(130.57,31.23,0.03), 8.0, True),     # Kasumigaura, Ikeda
]

# Cordilleras: (puntos lon/lat, altura real m, semiancho en grados)
RANGES = [
    ([(142.4,43.1),(142.8,42.55),(143.2,42.0)], 2050, 0.26),        # Hidaka
    ([(142.55,43.95),(142.85,43.65),(142.65,43.3)], 2300, 0.32),     # Daisetsu / Tokachi
    ([(142.1,44.85),(142.35,44.2),(142.4,43.95)], 900, 0.28),        # norte de Hokkaido
    ([(144.95,43.95),(145.3,44.3)], 1600, 0.08),                     # Shiretoko
    ([(143.9,43.8),(144.4,43.5)], 1300, 0.25),                       # Akan
    ([(140.2,41.6),(140.4,42.0),(140.55,42.4)], 1100, 0.15),         # Oshima
    ([(141.05,42.95),(141.15,43.2)], 1300, 0.15),                    # Yubari-Sapporo
    ([(141.0,41.05),(140.95,40.3),(140.8,39.5),(140.6,38.6),(140.45,37.9),(140.15,37.2)], 1900, 0.22),  # Ou
    ([(140.25,40.4),(140.1,39.4),(139.95,38.5)], 1500, 0.16),        # Dewa
    ([(141.55,40.1),(141.55,39.0)], 1900, 0.26),                     # Kitakami
    ([(140.6,37.7),(140.55,36.8)], 1100, 0.2),                       # Abukuma
    ([(139.4,37.6),(139.05,36.95),(138.7,36.6)], 2100, 0.22),        # Echigo / Mikuni
    ([(139.05,36.0),(138.7,35.8)], 2500, 0.2),                       # Chichibu
    ([(136.85,36.35),(136.75,35.9)], 2700, 0.16),                    # Hakusan
    ([(136.9,35.85),(137.2,36.0)], 1600, 0.2),                       # Hida occidental (hacia Hakusan)
    ([(136.45,35.25),(136.4,34.8)], 1200, 0.08),                     # Suzuka
    ([(135.8,34.35),(135.9,33.95)], 1900, 0.26),                     # Kii
    ([(135.45,34.1),(136.2,34.05)], 1400, 0.2),
    ([(134.6,35.2),(133.5,35.2),(132.5,34.85),(131.8,34.4)], 1300, 0.26),  # Chugoku
    ([(132.9,33.75),(133.6,33.8),(134.25,33.85)], 1980, 0.22),       # Shikoku
    ([(132.7,33.5),(133.0,33.15)], 1400, 0.16),
    ([(131.05,32.95),(131.15,32.5),(131.0,32.05)], 1700, 0.3),       # Kyushu
    ([(130.3,33.4),(130.9,33.6)], 1000, 0.2),                        # Tsukushi
    ([(138.98,35.02),(138.95,34.72)], 1400, 0.1),                    # Izu
    ([(140.0,35.15),(140.2,35.15)], 400, 0.15),                      # Boso
    ([(136.9,37.3),(137.2,37.4)], 500, 0.12),                        # Noto
    ([(138.3,38.25),(138.45,38.1)], 1170, 0.07), ([(138.3,37.85),(138.45,37.82)], 650, 0.05),  # Sado
    ([(129.3,34.2),(129.38,34.6)], 600, 0.06),                       # Tsushima
]
# Alpes japoneses: cordilleras estrechas y muy altas, cada una con sus crestas, separadas por los valles y
# cuencas reales (Kurobe, Azusa/Kamikochi, Matsumoto, Kiso, Ina/Tenryu, Suwa). Van aparte de RANGES: con
# muy poca deformacion (si no, los valles entre cordilleras desaparecen) y relieve de cresta afilada.
# (puntos lon/lat, altura real m, semiancho en grados)
ALPS = [
    ([(137.80,36.92),(137.76,36.76),(137.75,36.62),(137.71,36.48),(137.66,36.37),(137.65,36.29),(137.59,36.18),(137.55,36.10)], 3190, 0.075),  # Hida: Shirouma, Kashimayari, Yari, Hotaka
    ([(137.62,36.68),(137.61,36.57),(137.58,36.47)], 3015, 0.055),   # Tateyama y Tsurugi (al oeste del Kurobe)
    ([(137.79,36.44),(137.76,36.31)], 2850, 0.05),                    # Jonen (al este de Kamikochi)
    ([(137.47,36.47),(137.52,36.27)], 2200, 0.09),                    # meseta de Arimine
    ([(137.76,35.99),(137.82,35.87),(137.87,35.78),(137.88,35.66),(137.86,35.53),(137.82,35.42)], 2956, 0.065),  # Kiso: Kisokoma, Utsugi, Ena
    ([(138.24,35.79),(138.24,35.67),(138.19,35.57),(138.15,35.46),(138.12,35.38),(138.05,35.25)], 3193, 0.09),   # Akaishi: Kitadake, Shiomi, Akaishi, Hijiri
    ([(138.37,36.13),(138.37,35.95)], 2899, 0.06),                    # Yatsugatake
    ([(138.10,36.26),(138.24,36.13)], 2000, 0.07),                    # Utsukushigahara
]
ALPS_K = 1.4                  # metros reales -> de juego en los Alpes (crestas ~600 m)
# Norte de Japon (Tohoku y Hokkaido) mas alto: factor sobre montanas, volcanes y tierras altas
def north_boost(lat):
    return 1.0 + 0.55 * np.clip((lat - 37.3) / 2.7, 0, 1) ** 2 * (3 - 2 * np.clip((lat - 37.3) / 2.7, 0, 1))

# Volcanes: (lon, lat, altura de juego m, radio en grados, crater relativo)
VOLCANOES = [
    (138.73,35.36, 600, 0.62, 0.04),   # Fuji (agrandado)
    (138.52,36.4, 360, 0.16, 0.08), (137.48,35.89, 420, 0.14, 0.06), (136.77,36.15, 380, 0.12, 0.0),  # Asama, Ontake, Hakusan
    (140.3,40.65, 280, 0.13, 0.0), (141.0,39.85, 330, 0.15, 0.05), (140.05,39.1, 350, 0.15, 0.04),  # Iwaki, Iwate, Chokai
    (140.44,38.14, 290, 0.13, 0.08), (140.07,37.6, 290, 0.12, 0.12), (139.49,36.77, 340, 0.1, 0.05), # Zao, Bandai, Nantai
    (133.55,35.37, 290, 0.14, 0.0), (130.3,32.76, 240, 0.1, 0.06), (131.25,33.08, 280, 0.12, 0.04),  # Daisen, Unzen, Kuju
    (130.87,31.93, 270, 0.14, 0.1), (130.66,31.59, 200, 0.05, 0.12),                                 # Kirishima, Sakurajima
    (140.82,42.83, 330, 0.12, 0.06), (141.24,45.18, 290, 0.085, 0.0), (142.68,43.42, 320, 0.12, 0.08), # Yotei, Rishiri, Tokachi
    (145.12,44.07, 270, 0.07, 0.0), (141.38,42.69, 200, 0.08, 0.15), (140.68,42.07, 200, 0.1, 0.12),  # Rausu, Tarumae, Komagatake
    (141.1,41.32, 160, 0.08, 0.2), (130.53,30.34, 330, 0.12, 0.0),                                    # Osorezan, Yakushima (Miyanoura)
    (139.02,35.23, 200, 0.12, 0.35),                                                                  # Hakone (caldera)
    (137.55,36.11, 330, 0.09, 0.0),                                                                   # Norikura
]
# Caldera de Aso: anillo
ASO = (131.08, 32.9, 0.16, 300)

# Llanuras: (poligono, supresion 0..1)
PLAINS = [
    ([(139.3,36.4),(140.1,36.5),(140.6,36.0),(140.3,35.55),(139.6,35.5),(139.25,35.8)], 0.92),  # Kanto
    ([(136.55,35.4),(137.05,35.35),(137.0,35.0),(136.6,34.95)], 0.9),   # Nobi
    ([(135.35,34.9),(135.8,34.95),(135.85,34.4),(135.45,34.4)], 0.85),  # Osaka/Nara
    ([(135.65,35.1),(135.85,35.1),(135.85,34.9),(135.65,34.9)], 0.75),  # Kioto
    ([(141.2,43.45),(141.9,43.5),(141.95,42.85),(141.4,42.95)], 0.92),  # Ishikari
    ([(142.8,43.15),(143.6,43.05),(143.55,42.5),(143.0,42.6)], 0.85),   # Tokachi
    ([(144.1,43.3),(144.7,43.25),(144.6,42.95),(144.1,43.0)], 0.9),     # Kushiro
    ([(138.7,38.05),(139.5,38.1),(139.2,37.5),(138.8,37.55)], 0.9),     # Echigo
    ([(140.8,38.5),(141.2,38.5),(141.0,37.9),(140.8,38.0)], 0.85),      # Sendai
    ([(140.1,40.95),(140.6,40.95),(140.6,40.55),(140.2,40.6)], 0.85),   # Tsugaru
    ([(139.75,39.05),(140.05,39.05),(140.0,38.7),(139.75,38.7)], 0.85), # Shonai
    ([(130.2,33.4),(130.7,33.35),(130.8,32.9),(130.4,32.95)], 0.85),    # Tsukushi
    ([(133.7,34.75),(134.2,34.75),(134.1,34.5),(133.7,34.52)], 0.8),    # Okayama
    ([(142.25,43.7),(142.55,43.7),(142.5,43.4),(142.3,43.4)], 0.6),     # Furano (colinas)
    ([(134.0,35.6),(134.45,35.6),(134.45,35.45),(134.0,35.45)], 0.95), # Tottori (dunas)
    # cuencas y valles de los Alpes: separan las cordilleras. El tercer valor es la cota real del fondo
    # (m): cada cuenca queda a su altura, para que los rios bajen de una a otra (Matsumoto -> Nagano)
    ([(137.86,36.47),(137.99,36.47),(138.0,36.12),(137.87,36.1)], 0.9, 580),    # Matsumoto / Azumino
    ([(137.96,35.97),(138.07,35.98),(138.01,35.45),(137.91,35.45)], 0.8, 620),  # Ina (Tenryu)
    ([(137.66,35.96),(137.72,35.95),(137.6,35.55),(137.52,35.56)], 0.6, 780),   # Kiso
    ([(137.2,36.2),(137.31,36.2),(137.31,36.09),(137.2,36.09)], 0.75, 570),     # Takayama
    ([(138.0,36.1),(138.15,36.1),(138.15,35.98),(138.0,35.98)], 0.85, 760),     # Suwa
    ([(138.45,35.75),(138.7,35.75),(138.7,35.55),(138.45,35.55)], 0.85, 270),   # Kofu
    ([(138.1,36.76),(138.3,36.76),(138.26,36.55),(138.12,36.55)], 0.85, 350),   # Nagano (Zenkoji)
    ([(138.4,36.32),(138.55,36.32),(138.52,36.18),(138.4,36.18)], 0.75, 680),   # Saku
]
# Costas acantiladas (rias, cabos): (lon, lat, radio grados)
CLIFFS = [(141.85,39.3,0.6), (145.2,44.15,0.25), (133.0,32.8,0.2), (134.2,33.3,0.15), (135.8,33.5,0.2),
          (139.0,34.7,0.2), (143.25,41.95,0.12), (129.8,32.9,0.3), (131.9,33.0,0.25), (136.7,37.2,0.25)]

# Biomas especiales: (lon, lat, rx, ry, bioma, prioridad)
SPECIAL = [
    (130.53,30.34,0.2,0.2,'ANCIENT_CEDAR',5), (135.85,33.85,0.22,0.18,'ANCIENT_CEDAR',4),
    (138.47,35.53,0.08,0.055,'SEA_OF_TREES',6),
    (134.23,35.535,0.1,0.022,'DUNES',7),
    (131.3,34.25,0.08,0.06,'KARST',6),
    (144.38,43.12,0.16,0.1,'WETLAND',5), (139.25,36.92,0.05,0.035,'WETLAND',6), (141.72,45.05,0.06,0.15,'WETLAND',5),
    (140.44,38.14,0.1,0.1,'RIME',6), (140.88,40.65,0.09,0.07,'RIME',6),
    (142.45,43.5,0.16,0.14,'FLOWERS',5),
    (139.55,36.76,0.16,0.12,'AUTUMN',4), (140.85,40.1,0.2,0.2,'AUTUMN',3), (135.72,35.08,0.1,0.06,'AUTUMN',3),
    (135.68,35.0,0.07,0.06,'BAMBOO',5), (130.75,32.25,0.15,0.1,'BAMBOO',3), (133.2,33.5,0.1,0.08,'BAMBOO',3),
    (135.86,34.37,0.08,0.06,'BLOSSOM',6), (140.15,37.35,0.08,0.06,'BLOSSOM',4), (136.9,35.65,0.1,0.08,'BLOSSOM',3),
    (131.05,32.95,0.22,0.2,'SUSUKI',4), (139.0,35.25,0.06,0.05,'SUSUKI',5),
    (131.48,33.3,0.05,0.045,'HELLS',7),
    (141.08,41.32,0.05,0.04,'VOLCANIC',7), (130.66,31.59,0.06,0.06,'VOLCANIC',7), (131.08,32.88,0.05,0.04,'VOLCANIC',7),
    (142.68,43.42,0.04,0.04,'VOLCANIC',6), (130.87,31.93,0.05,0.05,'VOLCANIC',6), (138.52,36.4,0.05,0.05,'VOLCANIC',6),
    (141.08,38.36,0.12,0.08,'COASTAL_PINE',5),
]

# Edo (1868): centro del castillo en metros de juego (x este, z sur); mismo origen que game/EdoCity.cpp.
# Suelo de tierra apisonada solo en la ciudad baja y el valle del rio (el castillo, la colina y los
# jardines conservan la hierba); la bahia excavada delante de la ciudad es fondo marino.
EDO_ORIGIN = (6118.0, 2960.0)
EDO_SCALE = 0.8  # el trazado de la ciudad es un 20 % mas pequeno que el primer diseno (kS en EdoCity.cpp)
def _edo(poly):
    return [(x * EDO_SCALE, z * EDO_SCALE) for x, z in poly]
EDO_POLYS = [_edo([(280, -760), (1065, -760), (1065, 505), (280, 505)]),
             _edo([(685, -1350), (905, -1350), (905, -760), (685, -760)])]
EDO_SEA = _edo([(-450, 512), (1350, 512), (1350, 1310), (-450, 1310)])
# ciudad alta de los samuraes en la meseta: calles de tierra alrededor del castillo, que conserva su hierba
EDO_HIGH = _edo([(-380, -485), (250, -485), (250, 310), (-380, 310)])
EDO_HIGH_HOLE = _edo([(-215, -185), (195, -185), (195, 165), (-215, 165)])

# ----------------------------------------------------------------------------------------
def to_world(lon, lat):
    return (lon - LON0) * M_LON, -(lat - LAT0) * M_LAT

def to_px(lon, lat, ss=1):
    x, z = to_world(lon, lat)
    return ((x - MINX) / TEX * ss, (z - MINZ) / TEX * ss)

def raster(polys, ss=SS):
    img = Image.new('L', (N * ss, N * ss), 0)
    d = ImageDraw.Draw(img)
    for p in polys:
        d.polygon([to_px(a, b, ss) for a, b in p], fill=255)
    return np.asarray(img) > 127

def downsample(a, ss=SS):
    return a.reshape(N, ss, N, ss).mean(axis=(1, 3))

# --- ruido de gradiente vectorizado
rng = np.random.default_rng(20261213)
PERM = rng.permutation(256)
PERM = np.concatenate([PERM, PERM])
GRAD = np.array([[math.cos(a), math.sin(a)] for a in np.linspace(0, 2 * math.pi, 16, endpoint=False)])

def perlin(x, y):
    xi = np.floor(x).astype(np.int64); yi = np.floor(y).astype(np.int64)
    xf = x - xi; yf = y - yi
    xi &= 255; yi &= 255
    def g(ix, iy, dx, dy):
        h = PERM[PERM[ix] + iy] & 15
        return GRAD[h, 0] * dx + GRAD[h, 1] * dy
    u = xf * xf * xf * (xf * (xf * 6 - 15) + 10); v = yf * yf * yf * (yf * (yf * 6 - 15) + 10)
    n00 = g(xi, yi, xf, yf); n10 = g(xi + 1, yi, xf - 1, yf)
    n01 = g(xi, yi + 1, xf, yf - 1); n11 = g(xi + 1, yi + 1, xf - 1, yf - 1)
    return (n00 * (1 - u) + n10 * u) * (1 - v) + (n01 * (1 - u) + n11 * u) * v  # ~[-0.7, 0.7]

def fbm(x, y, oct=5, lac=2.0, gain=0.5):
    s, a, f, norm = 0.0, 1.0, 1.0, 0.0
    for i in range(oct):
        s = s + a * perlin(x * f + i * 17.3, y * f - i * 9.1)
        norm += a; a *= gain; f *= lac
    return s / norm * 1.6

def ridged(x, y, oct=6):
    s, a, f, w, norm = 0.0, 1.0, 1.0, 1.0, 0.0
    for i in range(oct):
        n = 1.0 - np.abs(perlin(x * f + i * 31.7, y * f + i * 7.9) * 1.5)
        n = n * n * w
        w = np.clip(n * 1.5, 0, 1)
        s = s + n * a; norm += a; a *= 0.5; f *= 2.03
    return s / norm

def eroded(x, y, oct=8):
    """Ruido 'erosionado': cada octava se atenua donde la pendiente acumulada es alta, asi los
    detalles finos se concentran en crestas y fondos de valle y las laderas quedan lisas
    (aspecto de relieve esculpido por el agua, con valles ramificados)."""
    e = 1e-3
    s = np.zeros_like(x); dsx = np.zeros_like(x); dsy = np.zeros_like(x)
    amp, f, norm = 1.0, 1.0, 0.0
    c, sn = math.cos(0.6), math.sin(0.6)
    px, py = x.copy(), y.copy()
    for i in range(oct):
        n0 = perlin(px * f, py * f)
        nx = (perlin(px * f + e, py * f) - n0) / e
        ny = (perlin(px * f, py * f + e) - n0) / e
        dsx += nx; dsy += ny
        s += amp * n0 / (1.0 + dsx * dsx + dsy * dsy)
        norm += amp; amp *= 0.5; f *= 2.0
        px, py = c * px - sn * py + 1.7, sn * px + c * py - 3.1
    return s / norm

def thermal(h, iters=12, talus=1.1, k=0.25):
    """Erosion termica: el material se desliza donde la pendiente supera el talud (suaviza
    acantilados imposibles y deja derrubios al pie de las laderas)."""
    for _ in range(iters):
        acc = np.zeros_like(h)
        for dy, dx in ((0, 1), (1, 0), (0, -1), (-1, 0)):
            nb = np.roll(np.roll(h, dy, 0), dx, 1)
            diff = h - nb - talus * TEX
            mv = np.where(diff > 0, diff * k * 0.25, 0.0)
            acc -= mv
            acc += np.roll(np.roll(mv, -dy, 0), -dx, 1)
        h = h + acc
    return h

def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)

def seg_dist(px, pz, a, b):
    ax, az = a; bx, bz = b
    dx, dz = bx - ax, bz - az
    L2 = dx * dx + dz * dz + 1e-9
    t = np.clip(((px - ax) * dx + (pz - az) * dz) / L2, 0, 1)
    return np.hypot(px - (ax + t * dx), pz - (az + t * dz))

def polyline_dist(px, pz, pts):
    w = [to_world(a, b) for a, b in pts]
    d = np.full(px.shape, 1e9)
    for i in range(len(w) - 1):
        d = np.minimum(d, seg_dist(px, pz, w[i], w[i + 1]))
    return d

# ----------------------------------------------------------------------------------------
def main():
    print('Mapa %dx%d, %.1f m/texel' % (N, N, TEX))
    c = (np.arange(N) + 0.5) * TEX
    X, Z = np.meshgrid(MINX + c, MINZ + c)          # [fila=z, col=x]
    LON = LON0 + X / M_LON
    LAT = LAT0 - Z / M_LAT

    # --- tierra y distancia a la costa (con costa fractal)
    land_polys = ISLANDS + [p for p, _ in RYUKYU]
    land_ss = raster(land_polys)
    d_in = ndi.distance_transform_edt(land_ss) * TEX / SS
    d_out = ndi.distance_transform_edt(~land_ss) * TEX / SS
    sdf = downsample(np.where(land_ss, d_in, -d_out))
    sdf += fbm(X / 700.0, Z / 700.0, 5) * 80.0 + fbm(X / 110.0, Z / 110.0, 3) * 12.0
    land = sdf > 0
    print('  tierra: %.1f km2' % (land.sum() * TEX * TEX / 1e6))

    warpX = X + fbm(X / 5000.0 + 3.1, Z / 5000.0, 3) * 500.0
    warpZ = Z + fbm(X / 5000.0, Z / 5000.0 - 7.7, 3) * 500.0

    # --- envolvente de montanas
    # Las cordilleras solo definen DONDE hay montana y cuanta altura maxima: una mascara ancha,
    # muy deformada y suave. La forma real la pone el ruido erosionado (crestas y valles).
    mwX = X + fbm(X / 3600.0 + 1.3, Z / 3600.0 + 8.2, 4) * 1400.0
    mwZ = Z + fbm(X / 3600.0 - 5.6, Z / 3600.0 + 2.4, 4) * 1400.0
    env = np.zeros((N, N))
    for pts, real_h, w in RANGES:
        d = polyline_dist(mwX, mwZ, pts)
        wm = w * M_LON * 3.2
        prof = np.exp(-1.6 * (d / wm) ** 2)
        env = np.maximum(env, prof * real_h * VS * 1.25)
    nb = north_boost(LAT)
    env *= nb
    # Alpes: deformacion pequena (los valles entre cordilleras se conservan) y perfil de cresta
    awX = X + fbm(X / 1500.0 + 4.1, Z / 1500.0 - 2.2, 3) * 160.0
    awZ = Z + fbm(X / 1500.0 - 6.3, Z / 1500.0 + 1.9, 3) * 160.0
    env_alps = np.zeros((N, N))
    for pts, real_h, w in ALPS:
        d = polyline_dist(awX, awZ, pts)
        # perfil apuntado: cresta afilada y faldas concavas que se tienden hacia los valles (no una mesa)
        wm = w * M_LON * 3.4
        prof = np.exp(-2.4 * (d / wm) ** 1.1)
        # picos y collados a lo largo de la cresta
        prof *= 0.86 + 0.14 * fbm(X / 700.0 + real_h, Z / 700.0, 3)
        env_alps = np.maximum(env_alps, prof * real_h * VS * ALPS_K)
    # supresion en llanuras
    plain = np.zeros((N, N))
    floor_w = np.zeros((N, N))   # peso y cota del fondo de las cuencas con cota real
    floor_v = np.zeros((N, N))
    for entry in PLAINS:
        poly, k = entry[0], entry[1]
        m0 = ndi.gaussian_filter(raster([poly], 1).astype(np.float32), 16)
        plain = np.maximum(plain, m0 * k)
        if len(entry) > 2:
            # borde propio mas corto: las cuencas son pequenas y el desenfoque de la llanura no llega a 1
            fw = np.clip(ndi.gaussian_filter(raster([poly], 1).astype(np.float32), 6) * 1.5, 0, 1)
            take = fw > floor_w
            floor_v = np.where(take, entry[2] * VS, floor_v)
            floor_w = np.maximum(floor_w, fw)
    rid = ridged(warpX / 1900.0, warpZ / 1900.0, 6)
    rid2 = ridged(warpX / 5200.0 + 11.0, warpZ / 5200.0, 4)
    rough_hills = fbm(warpX / 1200.0, warpZ / 1200.0, 5)
    ero = np.clip(eroded(warpX / 3400.0, warpZ / 3400.0, 8) * 1.9 + 0.5, 0, 1)   # 0..1
    relief = np.clip(0.55 * ero + 0.6 * rid ** 1.4 - 0.1, 0, 1) ** 1.35
    mountains = env * relief * (1 - plain)
    # Alpes: la cresta se mantiene alta (aristas y circos), los valles los abre el ruido afilado
    rid_a = ridged(awX / 900.0 + 3.0, awZ / 900.0 - 5.0, 6)
    relief_a = np.clip(0.42 + 0.55 * rid_a ** 1.3 + 0.25 * ero - 0.12, 0, 1.05)
    alps_m = env_alps * relief_a * (1 - plain)
    # en los Alpes la roca aguanta mas pendiente (erosion termica y paredes de los valles de los rios)
    alps_mask = np.clip(env_alps / 260.0, 0, 1)
    # Japon es montanoso en un 75%: tierras altas generales en el interior (sierras y valles)
    inland0 = np.clip(sdf, 0, None)
    highland = smoothstep(300, 2600, inland0) * (1 - plain) * 105.0 * (0.25 + 0.75 * rid2) * (0.6 + 0.6 * rid) * (nb * 1.35 - 0.35)
    mountains = np.maximum(mountains, highland) + np.minimum(mountains, highland) * 0.35

    # --- volcanes (conos concavos con crater)
    volc = np.zeros((N, N))
    for lon, lat, h, r, crater in VOLCANOES:
        vx, vz = to_world(lon, lat)
        R = r * M_LON
        d = np.hypot(X - vx, Z - vz) / R
        h = h * VH * float(north_boost(lat)) ** 0.5
        cone = np.clip(1 - d, 0, 1) ** 1.6 * h
        cone *= 1 + 0.06 * fbm(X / 200.0, Z / 200.0, 3) * (d < 1)
        if crater > 0:
            cone -= h * 0.25 * smoothstep(crater * 1.6, 0.0, d)
        volc = np.maximum(volc, cone)
    ax_, az_ = to_world(ASO[0], ASO[1]); R = ASO[2] * M_LON
    d = np.hypot(X - ax_, Z - az_) / R
    rim = np.exp(-((d - 1.0) / 0.25) ** 2) * ASO[3] * VH * 0.6 + smoothstep(1.6, 0.9, d) * 60.0
    floor = smoothstep(0.95, 0.6, d)
    volc = np.maximum(volc, rim)
    mountains = mountains * (1 - floor * 0.9)

    # --- relieve base de tierra
    inland = np.clip(sdf, 0, None)
    cliffiness = np.zeros((N, N))
    for lon, lat, r in CLIFFS:
        cx, cz = to_world(lon, lat)
        cliffiness = np.maximum(cliffiness, smoothstep(r * M_LON, r * M_LON * 0.4, np.hypot(X - cx, Z - cz)))
    lowland = 1.5 + 16.0 * (1 - np.exp(-inland / 320.0)) + cliffiness * 30.0 * smoothstep(0, 40, inland)
    # el norte se levanta entero: mesetas y colinas mas altas tierra adentro
    lowland += 60.0 * (nb - 1.0) / 0.55 * smoothstep(150, 1500, inland) * (1 - plain * 0.7)
    hills = (rough_hills * 0.5 + 0.5) * 34.0 * smoothstep(60, 700, inland) * (1 - plain * 0.85)
    # las montanas no llegan de golpe al mar (salvo en las costas acantiladas)
    mount_coast = np.maximum(smoothstep(0, 900, inland), cliffiness * smoothstep(0, 120, inland))
    # los Alpes llegan mas cerca del mar (Shirouma y Tsurugi caen sobre la bahia de Toyama)
    mtn = np.maximum(mountains * mount_coast, alps_m * smoothstep(0, 350, inland)) + np.minimum(mountains * mount_coast, alps_m) * 0.25
    h_land = lowland + hills + mtn + volc * smoothstep(-40, 60, sdf + volc * 0.3)
    coast_blend = smoothstep(0, 60 + 300 * (1 - cliffiness), inland)
    h_land = 1.2 + (h_land - 1.2) * (0.15 + 0.85 * coast_blend)
    # fondo marino
    depth = np.clip(-sdf, 0, None)
    h_sea = -(1.5 + np.minimum(depth * 0.06, 60.0) + fbm(X / 900.0, Z / 900.0, 3) * 4 * smoothstep(80, 500, depth))
    height = np.where(land, h_land, np.minimum(h_sea, 0.6))
    height = np.where(land, thermal(height, iters=10, talus=0.8 + 0.4 * alps_mask), height)
    # fondo de las cuencas a su cota real, con un leve ondulado (abanicos aluviales). Despues de la
    # erosion termica, que si no las rellena con lo que cae de las montanas de alrededor
    height = np.where(land, height + floor_w * (floor_v + rough_hills * 5.0 - height) * 0.92, height)
    # islas volcanicas que salen del mar (Sakurajima ya es isla)

    # --- lagos
    lake_id = np.zeros((N, N), np.int32)
    lake_table = []
    water_level = np.where(land, -1000.0, 0.0)
    for i, (poly, dep, caldera) in enumerate(LAKES):
        m_ss = raster([poly], 1)
        if m_ss.sum() < 2:
            continue
        din = ndi.distance_transform_edt(m_ss) * TEX
        dout = ndi.distance_transform_edt(~m_ss) * TEX
        inside = din > 0
        ring = (dout > 0) & (dout < 60)
        if ring.sum() == 0 or inside.sum() == 0:
            continue
        lvl = float(np.percentile(height[ring], 25))
        if caldera:
            height += np.exp(-((dout - 70) / 50.0) ** 2) * 35.0 * (dout > 0)
        lvl = max(lvl, 2.0)
        height = np.where(inside, lvl - 0.8 - np.minimum(din * 0.25, dep), height)
        shore = (dout > 0) & (dout < 45)
        t = smoothstep(0, 45, dout)
        height = np.where(shore, np.maximum(lvl + 0.4 + t * (height - lvl - 0.4), np.minimum(height, lvl + 0.4)), height)
        lake_id[inside] = len(lake_table) + 1
        water_level = np.where(inside, lvl, water_level)
        ys, xs = np.nonzero(inside)
        lake_table.append((MINX + xs.min() * TEX - 30, MINZ + ys.min() * TEX - 30,
                           MINX + (xs.max() + 1) * TEX + 30, MINZ + (ys.max() + 1) * TEX + 30, lvl))
    print('  lagos: %d' % len(lake_table))

    # --- rios reales (tools/japan_rivers.py): tallan su valle y ponen su agua en la franja del cauce
    import japan_rivers
    river_level, river_edge, rivers = japan_rivers.carve(sys.modules[__name__], height, land, lake_id,
                                                         [l[4] for l in lake_table], 0.42 + 0.5 * alps_mask)
    river_mask = np.isfinite(river_level)
    water_level = np.where(river_mask, river_level, water_level)
    print('  rios: %d, %.1f km de cauce' % (len(rivers), sum(len(r['x']) for _, r in rivers) * japan_rivers.STEP / 1000.0))

    # --- biomas
    elev = height
    real = elev / VS                                   # altura "real" aproximada
    biome = np.full((N, N), B['TEMPERATE'], np.uint8)
    on_hokkaido = raster([HOKKAIDO, ISLANDS[16], ISLANDS[17], ISLANDS[18]], 1)
    ry = raster([p for p, _ in RYUKYU], 1)
    jit = fbm(X / 600.0, Z / 600.0, 3) * 120.0      # fronteras organicas por altura
    hh = real + jit
    # Mosaico de vegetacion por region (latitud) y altura, como el Japon real: praderas y
    # satoyama en los llanos; bosque mixto caducifolio en las colinas con plantaciones de sugi y
    # hinoki en manchas; hayedo en la montana; coniferas subalpinas y piso alpino arriba. En el
    # sur, laurisilva perennifolia (shii, kashi, alcanforero) que se vuelve subtropical hacia las
    # islas; en el norte, praderas y bosque mixto con coniferas boreales.
    pm = fbm(X / 1400.0 + 11.0, Z / 1400.0 - 6.0, 3)   # praderas / satoyama
    pc = fbm(X / 1000.0 - 8.0, Z / 1000.0 + 3.0, 3)    # plantaciones de coniferas
    pl = fbm(X / 1700.0 + 2.0, Z / 1700.0 + 9.0, 3)    # laurisilva en el centro
    hok = on_hokkaido
    toh = (LAT > 37.6) & ~hok
    cen = (LAT > 34.8) & (LAT <= 37.6) & ~hok
    sou = (LAT <= 34.8) & ~ry
    # Hokkaido
    biome[hok] = B['MIXED']
    biome[hok & (hh < 180) & (pm > -0.25)] = B['MEADOW']
    biome[hok & (hh >= 180) & (hh < 760) & (pc > 0.25)] = B['BOREAL']
    biome[hok & (hh >= 760)] = B['BOREAL']
    biome[hok & (hh > 1250)] = B['ALPINE']
    # Tohoku
    biome[toh & (hh < 170)] = np.where(pm[toh & (hh < 170)] > -0.1, B['MEADOW'], B['TEMPERATE'])
    biome[toh & (hh >= 170) & (hh < 420)] = B['MIXED']
    biome[toh & (hh >= 140) & (hh < 900) & (pc > 0.35)] = B['CEDAR']   # sugi de Akita
    biome[toh & (hh >= 420) & (hh < 1300) & (pc <= 0.35)] = B['BEECH']
    biome[toh & (hh >= 1300)] = B['BOREAL']                            # coniferas subalpinas
    biome[toh & (hh > 1650)] = B['ALPINE']
    # Centro de Honshu
    biome[cen & (hh < 160)] = np.where(pm[cen & (hh < 160)] > -0.05, B['MEADOW'], B['TEMPERATE'])
    lau_c = cen & (LAT < 36.0) & (hh < 450) & (pl > 0.05)
    biome[cen & (hh >= 160) & (hh < 750)] = B['MIXED']
    biome[lau_c & (hh >= 60)] = B['LAUREL']
    biome[cen & (hh >= 130) & (hh < 1500) & (pc > 0.3)] = B['CEDAR']   # sugi y hinoki (Kiso)
    biome[cen & (hh >= 750) & (hh < 1600) & (pc <= 0.3)] = B['BEECH']
    biome[cen & (hh >= 1600)] = B['BOREAL']                            # shirabiso, kometsuga
    biome[cen & (hh > 2250)] = B['ALPINE']                             # Alpes japoneses
    # Sur (Kinki sur, Shikoku, Kyushu): laurisilva; subtropical en las costas mas meridionales
    biome[sou] = B['LAUREL']
    biome[sou & (hh < 110) & (pm > 0.05)] = B['MEADOW']
    biome[sou & (hh < 110) & (pm <= 0.05) & (pm > -0.2)] = B['TEMPERATE']
    biome[sou & (hh < 220) & (LAT < 32.2) & (pm <= 0.15)] = B['SUBTROPICAL']
    biome[sou & (hh >= 750)] = B['MIXED']
    biome[sou & (hh >= 750) & (hh < 1500) & (pc > 0.5)] = B['CEDAR']
    biome[sou & (hh >= 1100) & (pc <= 0.5)] = B['BEECH']
    biome[sou & (hh >= 1550)] = B['MEADOW']                            # praderas de altura (Aso, Kuju)
    # praderas de altura y llanos abiertos del interior (Kirigamine, Hiruzen, Tokachi...): manchas
    # grandes en terreno suave fuera de los pisos alpino y subtropical
    gzy, gzx = np.gradient(height, TEX)
    gentle = np.hypot(gzx, gzy) < 0.22
    pm2 = fbm(X / 900.0 - 17.0, Z / 900.0 + 5.0, 3)
    open_ = gentle & (pm2 > 0.3) & (hh < 1600) & ~ry & np.isin(biome, [B['MIXED'], B['BEECH'], B['BOREAL'], B['LAUREL'], B['TEMPERATE']])
    biome[open_] = B['MEADOW']
    biome[ry] = B['SUBTROPICAL']
    # bambu y cerezos dispersos en el satoyama
    patch = fbm(X / 1200.0 + 5.0, Z / 1200.0, 3)
    low_temp = (biome == B['TEMPERATE'])
    biome[low_temp & (patch > 0.4)] = B['BAMBOO']
    biome[low_temp & (patch < -0.45)] = B['BLOSSOM']
    patch2 = fbm(X / 1500.0 - 3.0, Z / 1500.0 + 2.0, 3)
    biome[(biome == B['BEECH']) & (patch2 > 0.35)] = B['AUTUMN']
    biome[(biome == B['MIXED']) & (patch2 > 0.5)] = B['AUTUMN']
    # pinar costero en las costas templadas
    coast_band = (sdf > 0) & (sdf < 80 + jit * 0.3) & (LAT > 32.5) & (LAT < 41.3) & ~ry & (cliffiness < 0.5)
    biome[coast_band & (patch2 > 0.15)] = B['COASTAL_PINE']
    # manglares de Iriomote y costas de Okinawa
    ix, iz = to_world(123.82 + IRI_DX, 24.33 + IRI_DY)
    mang = ry & (sdf < 100) & (np.hypot(X - ix, Z - iz) < 0.25 * M_LON)
    biome[mang] = B['MANGROVE']
    # especiales con fronteras deformadas
    prio = np.zeros((N, N), np.int8)
    wx = X + fbm(X / 400.0, Z / 400.0 + 4, 3) * 180.0
    wz = Z + fbm(X / 400.0 - 4, Z / 400.0, 3) * 180.0
    for lon, lat, rx, ryy, name, p in SPECIAL:
        # a escala 1:80 las zonas reales quedarian de ~100 m: se agrandan para que se recorran
        rx, ryy = rx * 1.5, ryy * 1.5
        cx, cz = to_world(lon, lat)
        m = ((wx - cx) / (rx * M_LON)) ** 2 + ((wz - cz) / (ryy * M_LAT)) ** 2 < 1.0
        m &= land & (prio < p)
        if name == 'RIME':
            m &= real > 900
        biome[m] = B[name]
        prio[m] = p
    # Edo en 1868 (game/EdoCity.cpp): suelo de tierra apisonada en la ciudad baja y el castillo.
    # Poligono en metros de juego relativos al centro del castillo (mismo origen que el C++).
    ox, oz = EDO_ORIGIN
    def edo_mask(polys):
        img = Image.new('L', (N, N), 0)
        for poly in polys:
            ImageDraw.Draw(img).polygon([((ox + x - MINX) / TEX, (oz + z - MINZ) / TEX) for x, z in poly], fill=255)
        return np.asarray(img) > 127
    city = (edo_mask(EDO_POLYS) | (edo_mask([EDO_HIGH]) & ~edo_mask([EDO_HIGH_HOLE]))) & land
    biome[city] = B['CITY']
    biome[edo_mask([EDO_SEA]) & land] = B['OCEAN']
    biome[~land] = B['OCEAN']
    biome[lake_id > 0] = B['OCEAN']

    # --- mapa de color (valores de pantalla)
    pal = np.zeros((256, 3), np.float32)
    for k, v in GROUND.items():
        pal[k] = v
    pal[B['OCEAN']] = (0.75, 0.72, 0.55)
    col = pal[biome]
    # mezcla suave entre biomas (desenfoque de los colores, conservando el id)
    col = np.stack([ndi.gaussian_filter(col[..., i], 1.2) for i in range(3)], -1)
    var = fbm(X / 160.0, Z / 160.0, 3)
    col *= (1.0 + var[..., None] * 0.10)
    # franjas de las colinas de flores (lavanda, amapola, manzanilla)
    fl = biome == B['FLOWERS']
    stripes = np.floor((X * 0.6 + Z * 0.8 + fbm(X / 400.0, Z / 400.0, 2) * 100.0) / 38.0) % 5
    fcols = np.array([(0.62, 0.50, 0.80), (0.95, 0.55, 0.45), (0.98, 0.92, 0.62), (0.70, 0.50, 0.85), (0.55, 0.72, 0.40)])
    col[fl] = fcols[stripes[fl].astype(int)]
    # infiernos de Beppu: tierra roja y charcas cian
    hl = biome == B['HELLS']
    pools = fbm(X / 40.0, Z / 40.0, 2) > 0.35
    col[hl & pools] = (0.35, 0.80, 0.85)
    # azufre en zonas volcanicas
    vl = biome == B['VOLCANIC']
    col[vl & (fbm(X / 60.0 + 9, Z / 60.0, 2) > 0.3)] = (0.86, 0.80, 0.38)
    # playas
    subtrop = ry
    beach = land & (height < 3.2) & (sdf < 60) & (cliffiness < 0.6)
    sand = np.where(subtrop[..., None], np.array([0.97, 0.95, 0.86]), np.array([0.86, 0.78, 0.60]))
    volc_beach = beach & (np.hypot(X - to_world(130.66, 31.59)[0], Z - to_world(130.66, 31.59)[1]) < 2400)
    sand[volc_beach] = (0.30, 0.28, 0.30)
    t = smoothstep(3.2, 1.6, height)[..., None] * beach[..., None]
    col = col * (1 - t) + sand * t
    # fondo marino (se ve a traves del agua poco profunda)
    ry_near = ndi.gaussian_filter(ry.astype(np.float32), 25) > 0.02
    sea_col = np.where(ry_near[..., None], np.array([0.95, 0.93, 0.82]), np.array([0.60, 0.60, 0.50]))
    col = np.where(land[..., None], col, sea_col)
    # lecho de grava de los rios (kawara): se ve bajo el agua y en las orillas, y marca los rios de lejos
    gravel = np.array([0.62, 0.60, 0.54]) * (1.0 + var[..., None] * 0.12)
    tg = (smoothstep(16.0, -4.0, river_edge) * 0.85 * land)[..., None]
    col = col * (1 - tg) + gravel * tg
    col = np.clip(col, 0, 1)

    # rugosidad (amplitud del detalle del motor)
    rough = np.clip(np.maximum(env, env_alps) / 300.0 + volc / 500.0, 0, 1) * (1 - plain * 0.8)
    rough[~land] = 0.2

    # --- escribir
    hmin, hmax = -100.0, 1700.0
    hq = np.clip((height - hmin) / (hmax - hmin), 0, 1)
    h16 = (hq * 65535 + 0.5).astype('<u2')
    wl = np.clip((water_level - hmin) / (hmax - hmin), 0, 1)
    w16 = (wl * 65535 + 0.5).astype('<u2')
    # bit bajo del nivel del agua: 1 = rio (el motor lo distingue de lagos y mar); ~2,7 cm de precision
    # bit 0: franja del rio (nivel valido para interpolar); bit 1: cauce
    river_core = river_mask & (river_edge < 16.0)
    w16 = (w16 & 0xFFFC) | river_mask.astype('<u2') | (river_core.astype('<u2') << 1)
    w16 = w16.astype('<u2')
    rgba = np.zeros((N, N, 4), np.uint8)
    rgba[..., :3] = (col * 255 + 0.5).astype(np.uint8)
    rgba[..., 3] = biome
    r8 = (rough * 255 + 0.5).astype(np.uint8)
    out = os.path.join(ROOT, 'assets', 'world', 'japan.hzmap')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, 'wb') as f:
        f.write(b'HZMAP001')
        f.write(struct.pack('<I5f', N, MINX, MINZ, SIZE, hmin, hmax))
        f.write(struct.pack('<4f', LON0, LAT0, M_LON, M_LAT))
        f.write(struct.pack('<I', len(lake_table)))
        for l in lake_table:
            f.write(struct.pack('<5f', *l))
        f.write(h16.tobytes()); f.write(w16.tobytes()); f.write(rgba.tobytes()); f.write(r8.tobytes())
    print('  escrito %s (%.1f MB), altura %.0f..%.0f m' % (out, os.path.getsize(out) / 1e6, height.min(), height.max()))
    japan_rivers.write(os.path.join(ROOT, 'assets', 'world', 'japan_rivers.bin'), rivers)

    # --- vista previa: color + sombreado de relieve + agua
    gy, gx = np.gradient(height, TEX)
    shade = np.clip(0.75 + (-gx * 0.7 - gy * 0.7) * 1.4, 0.35, 1.25)
    prev = col * shade[..., None]
    deepc = np.array([0.20, 0.36, 0.55]); shal = np.array([0.35, 0.72, 0.78])
    wt = smoothstep(0, 40, depth)[..., None]
    water = shal * (1 - wt) + deepc * wt
    prev = np.where(land[..., None], prev, water)
    prev = np.where((lake_id > 0)[..., None], np.array([0.30, 0.55, 0.75]), prev)
    prev = np.where((river_mask & (river_edge < 0))[..., None], np.array([0.30, 0.55, 0.75]), prev)
    img = Image.fromarray((np.clip(prev, 0, 1) * 255).astype(np.uint8))
    dr = ImageDraw.Draw(img)
    for _, r in rivers:  # los rios son mas finos que un texel: se dibujan encima
        pts = [((x - MINX) / TEX, (z - MINZ) / TEX) for x, z in zip(r['x'][::4], r['z'][::4])]
        dr.line(pts, fill=(60, 120, 200), width=max(2, int(r['w'][-1] / 8)))
    p = os.path.join(ROOT, 'docs', 'mapa_japon_preview.png')
    img.resize((1024, 1024), Image.LANCZOS).save(p)
    cx, cz = to_px(138.2, 36.0)
    img.crop((int(cx) - 450, int(cz) - 330, int(cx) + 450, int(cz) + 330)).save(os.path.join(ROOT, 'docs', 'mapa_japon_detalle.png'))
    print('  vista previa: %s' % p)

if __name__ == '__main__':
    main()
