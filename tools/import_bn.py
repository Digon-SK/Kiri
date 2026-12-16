"""Importa de los pinos del mod "Beautiful Nature" (del usuario) lo que usan los arboles del juego.

    python tools/import_bn.py "C:/ruta/Beautiful Nature/gta3"

Escribe:
  assets/models/bn_trunks.txt     perfil del fuste de cada pino: anillos (altura, centro, radio)
                                  normalizados por la altura del fuste
  assets/textures/bn/<tex>.png    las tarjetas de aguja del mod (bnpine_needles, bnpine_rwneedles)
Despues hay que volver a hornear las texturas (tools/bake_textures.py): cada PNG pasa a ser una
capa de tarjeta BN_<NOMBRE>.

Los arboles de bosque (game/ForestTree.h) reconstruyen cada fuste con ese perfil en una malla de
anillos regulares, para poder soldarle ramas 3D, y le ponen el follaje de su especie. Del mod solo
se usan su geometria de fuste y sus texturas propias; las texturas con nombre de textura original
del juego (Gen_Log...) no se importan.

Ejes: RenderWare es Z arriba; el juego Y arriba -> (x, y, z)_rw = (x, -z, y)_juego.
"""
import os, sys
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from rwfile import read_dff, read_txd  # noqa: E402

OUT_TEX = os.path.join(ROOT, 'assets', 'textures', 'bn')
OUT_MDL = os.path.join(ROOT, 'assets', 'models')
TRUNKS = ['sm_fir_scabby', 'sm_fir_scabt', 'veg_largefurs03', 'veg_largefurs06']
TEXTURES = ['bnpine_needles', 'bnpine_rwneedles']
TXDS = ['gta_tree_pine.txd']
BARK = {'gen_log', 'bpinud2'}


def trunk_profile(g):
    """anillos del fuste: los vertices de corteza agrupados por altura (huecos > 0,8 m)"""
    names = [m['tex'].lower() for m in g['mats']]
    mis = [i for i, n in enumerate(names) if n in BARK]
    vs = np.unique(g['tris'][np.isin(g['tmat'], mis)])
    Q = g['pos'][vs].astype(np.float64)
    Q = Q[np.argsort(Q[:, 2])]
    groups = [[Q[0]]]
    for p in Q[1:]:
        if p[2] - groups[-1][-1][2] < 0.8: groups[-1].append(p)
        else: groups.append([p])
    rings = []
    for gr in groups:
        gr = np.array(gr)
        c = gr[:, :2].mean(0)
        r = float(np.median(np.hypot(*(gr[:, :2] - c).T)))
        rings.append((float(gr[:, 2].mean()), c, r))
    rings = [x for x in rings if x[0] > -0.5] or rings  # lo enterrado (pies hundidos) no cuenta
    z0, top = rings[0][0], rings[-1][0]
    base = rings[0][1]
    L = max(top - min(z0, 0.0), 1e-3)
    out = []
    for z, c, r in rings:
        d = (c - base) / L
        # Z arriba -> Y arriba: (x, y) del plano del suelo de RW -> (x, -z) del juego
        out.append((max(z - min(z0, 0.0), 0.0) / L, d[0], -d[1], r / L))
    out[0] = (0.0,) + out[0][1:]
    return out


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else os.environ.get('HZ_BN_DIR', '')
    if not src:
        sys.exit('uso: python tools/import_bn.py <carpeta gta3 del mod Beautiful Nature> (o HZ_BN_DIR)')
    os.makedirs(OUT_TEX, exist_ok=True)
    os.makedirs(OUT_MDL, exist_ok=True)
    for f in os.listdir(OUT_TEX):  # solo las texturas que se usan
        if f.lower().endswith('.png') and f[:-4].lower() not in TEXTURES: os.remove(os.path.join(OUT_TEX, f))
    txd = {}
    for t in TXDS:
        for k, v in read_txd(os.path.join(src, t), want=set(TEXTURES)).items():
            txd[k.lower()] = v
    for n in TEXTURES:
        img = txd[n][3]
        Image.fromarray(img, 'RGBA').save(os.path.join(OUT_TEX, n + '.png'))
        print('  textura %-18s %dx%d' % (n, img.shape[1], img.shape[0]))
    lines = ['# perfil de fuste de los pinos de Beautiful Nature (tools/import_bn.py)',
             '# nombre anillos / t centro_x centro_z radio (fracciones de la altura del fuste; t = 0 en el suelo)']
    for name in TRUNKS:
        prof = trunk_profile(read_dff(os.path.join(src, name + '.dff'))[0]['geoms'][0])
        lines.append('%s %d' % (name, len(prof)))
        for t, cx, cz, r in prof:
            lines.append('%.5f %.5f %.5f %.5f' % (t, cx, cz, r))
        print('  fuste %-16s %d anillos, radio base %.3f, punta %.3f (fracciones de la altura)' % (name, len(prof), prof[0][3], prof[-1][3]))
    with open(os.path.join(OUT_MDL, 'bn_trunks.txt'), 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')
    for f in os.listdir(OUT_MDL):
        if f.endswith('.hzm'): os.remove(os.path.join(OUT_MDL, f))


if __name__ == '__main__':
    main()
