# -*- coding: utf-8 -*-
"""
Prepara las fotos de origen de las texturas (assets/source_photos/) a partir de dos colecciones
libres, en el espiritu de los CD de texturas fotograficas que usaban los juegos de los 90-2000:

  * Pixar One Twenty Eight (1993, liberada en 2018): CC BY 4.0. Credito: "Pixar One Twenty Eight"
    por Pixar Animation Studios (Dylan Sisson, actualizada por Leif Pedersen).
    https://renderman.pixar.com/pixar-one-twenty-eight
  * ambientCG (https://ambientcg.com): CC0 1.0 (dominio publico).

Uso:  python tools/prepare_source_photos.py <carpeta_pixar128_src> <carpeta_ambientcg_src>
      (las carpetas con los .tif de Pixar por categoria y los *_Color.jpg / *_Opacity.jpg de ambientCG)

Las texturas repetibles se reducen a 256 px sin romper la repeticion (se reduce un mosaico 3x3 y
se recorta el centro). Las hojas sueltas de los LeafSet se recortan por su opacidad y se guardan
como sprites RGBA para las tarjetas de follaje. bake_textures.py las baja luego a 128 px y 8 bits.
"""
import os, sys
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'assets', 'source_photos')
N = 256

# nombre de salida -> (coleccion, ruta relativa)
TILES = {
    'grass_a': ('pixar', 'ground/Lawn_grass_pxr128.tif'),
    'grass_b': ('amb', 'Grass004_1K-JPG_Color.jpg'),
    'drygrass': ('amb', 'Ground037_1K-JPG_Color.jpg'),
    'dirt': ('pixar', 'ground/Brown_dirt_pxr128.tif'),
    'gravel': ('pixar', 'ground/Dirt_and_gravel_pxr128.tif'),
    'sand': ('pixar', 'ground/Beach_sand_pxr128.tif'),
    'rock': ('amb', 'Rock030_1K-JPG_Color.jpg'),
    'strata': ('pixar', 'wall/Shale_rock_pxr128.tif'),
    'limestone': ('pixar', 'wall/Stucco_pxr128.tif'),
    'snow': ('amb', 'Snow015_1K-JPG_Color.jpg'),
    'basalt': ('amb', 'Rock035_1K-JPG_Color.jpg'),
    'forestfloor': ('amb', 'ScatteredLeaves009_1K-JPG_Color.jpg'),
    'moss': ('amb', 'Moss002_1K-JPG_Color.jpg'),
    'mud': ('amb', 'Ground054_1K-JPG_Color.jpg'),
    'bark': ('amb', 'Bark001_1K-JPG_Color.jpg'),
    'leaves': ('pixar', 'ground/Ivy_pxr128.tif'),
    'needles': ('pixar', 'ground/Peetmoss_pxr128.tif'),
    'brick': ('pixar', 'brick/Standard_red_pxr128.tif'),
    'ashred': ('pixar', 'ground/Red_gravel_pxr128.tif'),
    'wood': ('pixar', 'wood/Rough_cut_redwood_pxr128.tif'),
    # arquitectura de Edo (solo se toma el grano: el dibujo de tejas, piedras y tablas es procedural)
    'ishigaki': ('pixar', 'wall/Belgium_block_pxr128.tif'),
    'granite': ('pixar', 'stone/Gray_granite_pxr128.tif'),
    'boards': ('pixar', 'siding/Weathered_vertical_pxr128.tif'),
    'shingle': ('pixar', 'roof/Gray_shingle_pxr128.tif'),
    'street': ('pixar', 'ground/Fine_gravel_pxr128.tif'),
}
LEAFSETS = {'leaf_round': 'LeafSet009', 'leaf_serrated': 'LeafSet026'}


def tile_resize(im, n):
    """reduce una textura repetible sin costura: mosaico 3x3, reduccion y recorte del centro"""
    w, h = im.size
    big = Image.new('RGB', (w * 3, h * 3))
    for i in range(3):
        for j in range(3):
            big.paste(im, (i * w, j * h))
    big = big.resize((n * 3, n * 3), Image.LANCZOS)
    return big.crop((n, n, 2 * n, 2 * n))


def leaf_sprites(color_path, opacity_path, prefix):
    col = Image.open(color_path).convert('RGB')
    op = np.asarray(Image.open(opacity_path).convert('L')).astype(np.float32) / 255.0
    from scipy.ndimage import label, find_objects
    lab, n = label(op > 0.5)
    sl = find_objects(lab)
    sizes = [((s[0].stop - s[0].start) * (s[1].stop - s[1].start), i) for i, s in enumerate(sl)]
    keep = [i for sz, i in sorted(sizes, reverse=True)[:8] if sz > 400]
    out = []
    for k, i in enumerate(keep):
        ys, xs = sl[i]
        pad = 4
        y0, y1 = max(0, ys.start - pad), min(op.shape[0], ys.stop + pad)
        x0, x1 = max(0, xs.start - pad), min(op.shape[1], xs.stop + pad)
        rgb = np.asarray(col)[y0:y1, x0:x1]
        a = ((lab[y0:y1, x0:x1] == i + 1) * op[y0:y1, x0:x1] * 255).astype(np.uint8)
        im = Image.fromarray(np.dstack([rgb, a]), 'RGBA')
        # eje de la hoja vertical (la mas larga), reducida a 64 px de largo
        if im.width > im.height:
            im = im.rotate(90, expand=True)
        s = 64 / im.height
        im = im.resize((max(4, int(im.width * s)), 64), Image.LANCZOS)
        name = '%s_%d.png' % (prefix, k)
        im.save(os.path.join(OUT, name))
        out.append(name)
    return out


def main():
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)
    pix, amb = sys.argv[1], sys.argv[2]
    os.makedirs(OUT, exist_ok=True)
    for name, (coll, rel) in TILES.items():
        src = os.path.join(pix if coll == 'pixar' else amb, rel)
        im = Image.open(src).convert('RGB')
        tile_resize(im, N).save(os.path.join(OUT, name + '.png'))
        print('  %-12s <- %s' % (name, rel))
    for prefix, setname in LEAFSETS.items():
        names = leaf_sprites(os.path.join(amb, setname + '_1K-JPG_Color.jpg'), os.path.join(amb, setname + '_1K-JPG_Opacity.jpg'), prefix)
        print('  %-12s <- %s (%d hojas)' % (prefix, setname, len(names)))
    with open(os.path.join(OUT, 'CREDITS.md'), 'w', encoding='utf-8') as f:
        f.write('# Fotos de origen de las texturas\n\n'
                'Reducidas a 256 px con `tools/prepare_source_photos.py`; `tools/bake_textures.py` las baja a 128 px, '
                'les cambia el color a la paleta de cada capa y las cuantiza a 256 colores.\n\n'
                '- **Pixar One Twenty Eight** (1993, liberada en 2018) por Pixar Animation Studios, autor Dylan Sisson, '
                'actualizada por Leif Pedersen. Licencia [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). '
                'https://renderman.pixar.com/pixar-one-twenty-eight - usadas: Lawn_grass, Brown_dirt, Dirt_and_gravel, '
                'Beach_sand, Shale_rock, Stucco, Ivy, Peetmoss, Standard_red, Red_gravel, Rough_cut_redwood (modificadas).\n'
                '- **ambientCG** (https://ambientcg.com), licencia CC0 1.0 (dominio publico): Grass004, Ground037, Rock030, '
                'Snow015, Rock035, ScatteredLeaves009, Moss002, Ground054, Bark001, LeafSet009, LeafSet026; y DaySkyHDRI057B '
                '(sky_day.jpg, hemisferio superior de la version TONEMAPPED: de ella solo se toma la forma de las nubes, '
                'ver tools/bake_sky.py).\n')
    print('listo: %s' % OUT)


if __name__ == '__main__':
    main()
