# -*- coding: utf-8 -*-
"""
Hornea las nubes del cielo: assets/textures/clouds.hzsky a partir de una foto panoramica del cielo
(assets/source_photos/sky_day.jpg: hemisferio superior equirectangular de DaySkyHDRI057B de
ambientCG, CC0, version TONEMAPPED).

Que se hace con la foto:
  * Se quita el sol (disco y halo): el juego dibuja el suyo, que se mueve con la hora.
  * Se calcula una mascara de nubes (alfa): el azul del cielo tiene B >> R y las nubes no. Con ella
    el shader repinta el cielo a otras horas (degradado de atardecer/noche) conservando las nubes.
  * Mipmaps en caja (la niebla lee mips altos: el color medio del horizonte en cada rumbo).

No se guarda el color de la foto: el cielo no busca realismo (cielos de N64/PS2). El cielo es solo
un degradado pintado en el shader; las nubes son objetos aparte (sprites en una capa a 1500 m que
deriva con el viento). Este script recorta las 8 nubes mas grandes y limpias de la foto y las pone
en un atlas de 2 x 4 celdas de 256 x 128. Canales: r = densidad (alfa, blanda), g = luz (0 panza
azulada, 1 blanco), b = 0, a = 1. Cada celda tiene el borde transparente (sin sangrado en los mips).
Formato: "HZSKY001", u32 ancho, u32 alto, u32 mips; despues los mips RGBA8 (lineales) seguidos.

Uso:  python tools/bake_sky.py   (escribe assets/textures/clouds.hzsky y docs/cielo_preview.png)
"""
import os, struct
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'assets', 'source_photos', 'sky_day.jpg')
OUT = os.path.join(ROOT, 'assets', 'textures', 'clouds.hzsky')
PREVIEW = os.path.join(ROOT, 'docs', 'cielo_preview.png')
CELLS, COLS = 8, 2              # atlas de 2 x 4 celdas de 256 x 128
CW, CH = 256, 128
AW, AH = CW * COLS, CH * (CELLS // COLS)


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def main():
    src = np.asarray(Image.open(SRC).convert('RGB'), dtype=np.float32) / 255.0
    sw = src.shape[1]
    sh = sw // 4  # filas del hemisferio superior (equirectangular 2:1 completo = sw/2 de alto)
    img = src[:sh].copy()
    ys, xs = np.mgrid[0:sh, 0:sw].astype(np.float32)
    az = (xs + 0.5) / sw * 2.0 * np.pi
    el = np.pi * 0.5 - (ys + 0.5) / sh * (np.pi * 0.5)
    dirs = np.stack([np.cos(el) * np.sin(az), np.sin(el), -np.cos(el) * np.cos(az)], -1)
    lum = img @ np.array([0.2126, 0.7152, 0.0722], np.float32)
    blue = img[..., 2] - img[..., 0]

    # --- sol: centroide de los texeles saturados
    hot = lum > np.percentile(lum, 99.97)
    sdir = dirs[hot].mean(0)
    sdir /= np.linalg.norm(sdir)
    theta = np.degrees(np.arccos(np.clip(dirs @ sdir, -1.0, 1.0)))
    print('sol en elevacion %.1f grados' % np.degrees(np.arcsin(sdir[1])))

    # perfil radial del halo sobre el cielo azul (mediana por anillo, sin nubes)
    skyish = blue > np.percentile(blue, 60)
    bins = np.arange(0.0, 45.0, 0.5)
    prof = np.zeros(len(bins))
    for i, b in enumerate(bins):
        m = (theta >= b) & (theta < b + 0.5) & skyish
        prof[i] = np.median(lum[m]) if m.sum() > 20 else np.nan
    base = np.nanmedian(prof[(bins >= 32.0)])
    valid = ~np.isnan(prof)
    prof = np.interp(bins, bins[valid], prof[valid])
    excess = np.maximum(prof - base, 0.0)
    excess = np.convolve(np.pad(excess, 3, mode='edge'), np.ones(7) / 7.0, mode='valid')
    ex = np.interp(theta, bins + 0.25, excess, right=0.0)
    img = np.clip(img - ex[..., None] * np.array([1.0, 0.97, 0.9], np.float32), 0.0, 1.0)
    # disco: color medio del anillo de 3-4 grados
    ring = (theta > 3.0) & (theta < 4.0)
    img[theta < 3.0] = np.median(img[ring], axis=0)

    # --- mascara de nubes: azul relativo al cielo despejado de la misma fila y de la misma distancia
    # al sol (cerca del sol el cielo despejado es blanquecino y no debe contar como nube)
    blue = img[..., 2] - img[..., 0]
    rowRef = np.percentile(blue, 92, axis=1, keepdims=True)
    tb = np.arange(0.0, 90.0, 2.0)
    tRef = np.array([np.percentile(blue[(theta >= b) & (theta < b + 2.0)], 92) if ((theta >= b) & (theta < b + 2.0)).sum() > 50 else np.nan
                     for b in tb])
    ok = ~np.isnan(tRef)
    tRef = np.interp(theta, tb[ok] + 1.0, tRef[ok])
    ref = np.maximum(np.minimum(rowRef, tRef), 0.03)
    cover = 1.0 - np.clip(blue / ref, 0.0, 1.0)
    cover = smoothstep(0.22, 0.75, cover)
    cover *= smoothstep(0.0, 2.5, np.degrees(el))  # la bruma del horizonte no es nube

    # el cielo despejado cercano al sol toma el color tipico de su fila (sin halo); las nubes se quedan
    clearRow = np.array([np.median(img[r][cover[r] < 0.1], axis=0) if (cover[r] < 0.1).sum() > 30 else img[r].mean(0)
                         for r in range(sh)])
    w = (smoothstep(35.0, 6.0, theta) * (1.0 - cover))[..., None]
    img = img * (1.0 - w) + clearRow[:, None, :] * w

    # --- capa de nubes (va aparte del cielo y se mueve sola): nubes blandas, semitransparentes y
    # alargadas, como las de los cielos de N64/PS2; el color del cielo no sale de la foto
    from PIL import ImageFilter

    def blurxy(a, sx, sy):
        # el panorama da la vuelta: se desenfoca con una copia a cada lado y se recorta (sin costura)
        n = a.shape[1]
        a = np.concatenate([a, a, a], 1)
        m = Image.fromarray((np.clip(a, 0, 1) * 255.0 + 0.5).astype(np.uint8), 'L')
        w0, h0 = m.size
        # desenfoque anisotropo: se estira en horizontal, se desenfoca y se devuelve a su tamano
        k = sx / sy
        m = m.resize((int(w0 / k), h0), Image.LANCZOS).filter(ImageFilter.GaussianBlur(sy)).resize((w0, h0), Image.LANCZOS)
        return (np.asarray(m, np.float32) / 255.0)[:, n:2 * n]

    # Nubes sueltas: cada nube de la foto se recorta (componente conexa de la mascara) y va a una
    # celda del atlas. El juego las dibuja como objetos aparte que derivan con el viento.
    from scipy import ndimage
    soft = blurxy(cover, 5.0, 2.5)                   # algo alargadas, bordes blandos
    dens = smoothstep(0.22, 0.85, soft)
    lumC = blurxy(lum * cover + np.median(lum[cover > 0.5]) * (1.0 - cover), 6.0, 3.0)
    lo, hi = np.percentile(lumC[cover > 0.5], [10, 92])
    shade = smoothstep(lo, hi, lumC)                 # 0 panza azulada, 1 blanco
    dens *= 0.5 + 0.5 * shade                        # las partes en sombra transparentan mas

    elev = np.degrees(el)
    lab, n = ndimage.label(dens > 0.12)
    cands = []
    for i, sl in enumerate(ndimage.find_objects(lab), 1):
        ys_, xs_ = sl
        hgt, wid = ys_.stop - ys_.start, xs_.stop - xs_.start
        area = float((lab[sl] == i).sum())
        cy = 0.5 * (ys_.start + ys_.stop)
        if xs_.start == 0 or xs_.stop == sw or area < 900 or elev[int(cy), 0] > 55.0 or hgt < 12:
            continue  # cortadas por la costura, migas o deformadas cerca del cenit
        asp = wid / float(hgt)
        if asp < 1.2 or asp > 7.0:
            continue
        cands.append((area * dens[sl][lab[sl] == i].mean(), i, sl))
    cands.sort(reverse=True)
    picked = cands[:CELLS]
    if len(picked) < CELLS:
        raise SystemExit('solo %d nubes aprovechables' % len(picked))
    atlas = [np.zeros((AH, AW), np.float32) for _ in range(3)]
    for k, (_, i, sl) in enumerate(picked):
        ys_, xs_ = sl
        my, mx = int((ys_.stop - ys_.start) * 0.25) + 4, int((xs_.stop - xs_.start) * 0.15) + 4
        y0, y1 = max(0, ys_.start - my), min(sh, ys_.stop + my)
        x0, x1 = max(0, xs_.start - mx), min(sw, xs_.stop + mx)
        own = ndimage.binary_dilation(lab[y0:y1, x0:x1] == i, iterations=6).astype(np.float32)
        own = ndimage.gaussian_filter(own, 3.0)       # solo esta nube, con su borde blando
        d = dens[y0:y1, x0:x1] * own
        g = shade[y0:y1, x0:x1]
        hh, ww = d.shape
        win = smoothstep(0.0, 0.12, np.minimum(np.arange(ww) + 0.5, ww - np.arange(ww) - 0.5) / ww)[None, :] * \
              smoothstep(0.0, 0.18, np.minimum(np.arange(hh) + 0.5, hh - np.arange(hh) - 0.5) / hh)[:, None]
        d = d * win / max(d.max(), 1e-3)              # celdas de borde transparente: sin sangrado en los mips
        cx, cy = (k % COLS) * CW, (k // COLS) * CH
        for c, a in enumerate([d, g]):
            im = Image.fromarray((np.clip(a, 0, 1) * 255.0 + 0.5).astype(np.uint8), 'L').resize((CW, CH), Image.LANCZOS)
            # mismo grado de blandura en todas (las nubes grandes de la foto traen mas detalle)
            atlas[c][cy:cy + CH, cx:cx + CW] = ndimage.gaussian_filter(np.asarray(im, np.float32) / 255.0, (2.0, 3.5))
        print('  nube %d: %dx%d texeles en la foto, elevacion %.0f grados' % (k, x1 - x0, y1 - y0, elev[(y0 + y1) // 2, 0]))

    chans = [Image.fromarray((np.clip(a, 0, 1) * 255.0 + 0.5).astype(np.uint8), 'L') for a in atlas] + [Image.new('L', (AW, AH), 255)]
    mips = [chans]
    w, h = AW, AH
    while w > 8 and h > 8:
        w, h = w // 2, h // 2
        mips.append([c.resize((w, h), Image.BOX) for c in mips[-1]])
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, 'wb') as f:
        f.write(b'HZSKY001')
        f.write(struct.pack('<3I', AW, AH, len(mips)))
        for m in mips:
            f.write(np.asarray(Image.merge('RGBA', m), np.uint8).tobytes())

    pv = Image.new('RGB', (AW * 2, AH), (40, 80, 200))
    pv.paste(chans[0].convert('RGB'), (0, 0))
    sky = np.zeros((AH, AW, 3), np.float32) + np.array([0.30, 0.48, 0.90], np.float32)
    cl = (0.75 + 0.25 * atlas[1])[..., None] * np.array([1.0, 1.0, 1.0], np.float32)
    sky = sky * (1.0 - atlas[0][..., None]) + cl * atlas[0][..., None]
    pv.paste(Image.fromarray((sky * 255.0).astype(np.uint8)), (AW, 0))
    pv.save(PREVIEW)
    print('escrito %s (%d nubes, %d mips, %.1f KB)' % (OUT, CELLS, len(mips), os.path.getsize(OUT) / 1024.0))


if __name__ == '__main__':
    main()
