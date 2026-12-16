"""Compresion BC3 (DXT5) en numpy: color BC1 de 4 tonos + alpha BC4 de 8 niveles.

El mismo formato que usaban las consolas y PC de la epoca (S3TC): bloques de 4x4 texeles en 16
bytes, 1 byte por texel (RGBA8 ocupa 4). El color se ajusta por componentes principales y se
afina con minimos cuadrados; los indices se eligen por distancia en RGB.
"""
import numpy as np


def _blocks(img):
    """(h, w, c) -> (nb, 16, c); los mips de menos de 4 px se rellenan repitiendo el borde"""
    h, w, c = img.shape
    H, W = max(4, (h + 3) // 4 * 4), max(4, (w + 3) // 4 * 4)
    if (H, W) != (h, w):
        img = np.pad(img, ((0, H - h), (0, W - w), (0, 0)), mode='edge')
    b = img.reshape(H // 4, 4, W // 4, 4, c).transpose(0, 2, 1, 3, 4)
    return b.reshape(-1, 16, c), (H // 4, W // 4)


def _to565(c):
    c = np.clip(np.rint(c), 0, 255)
    r = np.rint(c[..., 0] * 31 / 255).astype(np.uint32)
    g = np.rint(c[..., 1] * 63 / 255).astype(np.uint32)
    b = np.rint(c[..., 2] * 31 / 255).astype(np.uint32)
    return (r << 11) | (g << 5) | b


def _from565(v):
    r = (v >> 11) & 31; g = (v >> 5) & 63; b = v & 31
    return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)], -1).astype(np.float32)


def _palette(c0, c1):
    e0, e1 = _from565(c0), _from565(c1)
    return np.stack([e0, e1, (2 * e0 + e1) / 3, (e0 + 2 * e1) / 3], 1)  # (nb, 4, 3)


def _encode_color(px):
    """px (nb, 16, 3) float 0..255 -> (c0, c1, indices (nb,16))"""
    mean = px.mean(1, keepdims=True)
    d = px - mean
    cov = np.einsum('bki,bkj->bij', d, d)
    axis = np.ones((px.shape[0], 3), np.float32) / np.sqrt(3)
    for _ in range(8):  # eje principal por iteracion de potencias
        axis = np.einsum('bij,bj->bi', cov, axis)
        n = np.linalg.norm(axis, axis=1, keepdims=True)
        axis = np.where(n > 1e-6, axis / np.maximum(n, 1e-6), np.ones_like(axis) / np.sqrt(3))
    t = np.einsum('bki,bi->bk', d, axis)
    e0 = mean[:, 0] + axis * t.max(1, keepdims=True)
    e1 = mean[:, 0] + axis * t.min(1, keepdims=True)
    c0, c1 = _to565(e0), _to565(e1)
    w = np.array([1.0, 0.0, 2 / 3, 1 / 3], np.float32)  # peso de c0 en cada tono de la paleta
    for it in range(3):
        pal = _palette(c0, c1)
        idx = np.argmin(((px[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(-1), 2)
        if it == 2:
            break
        # minimos cuadrados de los extremos con los indices fijos
        a = w[idx]; b = 1 - a
        aa, bb, ab = (a * a).sum(1), (b * b).sum(1), (a * b).sum(1)
        ax, bx = np.einsum('bk,bkc->bc', a, px), np.einsum('bk,bkc->bc', b, px)
        det = aa * bb - ab * ab
        ok = np.abs(det) > 1e-6
        detS = np.where(ok, det, 1.0)[:, None]
        n0 = (bb[:, None] * ax - ab[:, None] * bx) / detS
        n1 = (aa[:, None] * bx - ab[:, None] * ax) / detS
        c0 = np.where(ok, _to565(n0), c0); c1 = np.where(ok, _to565(n1), c1)
    # modo de 4 tonos: c0 > c1 (en BC3 el color siempre es de 4 tonos, pero se mantiene el orden)
    swap = c0 < c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)
    idx = np.where(swap[:, None], np.array([1, 0, 3, 2])[idx], idx)
    idx = np.where((c0 == c1)[:, None], 0, idx)
    return c0, c1, idx


def _encode_alpha(a):
    """a (nb, 16) float 0..255 -> (a0, a1, indices (nb,16)) en modo de 8 niveles"""
    a0 = np.clip(np.rint(a.max(1)), 0, 255).astype(np.int32)
    a1 = np.clip(np.rint(a.min(1)), 0, 255).astype(np.int32)
    same = a0 == a1
    a0 = np.where(same & (a0 < 255), a0 + 1, a0)  # a0 > a1 siempre (modo de 8 niveles)
    a1 = np.where(same & (a0 == a1), a1 - 1, a1)
    k = np.arange(8)
    w0 = np.array([7, 0, 6, 5, 4, 3, 2, 1], np.float32) / 7.0
    lv = a0[:, None] * w0[None] + a1[:, None] * (1 - w0[None])  # (nb, 8)
    idx = np.argmin(np.abs(a[:, :, None] - lv[:, None, :]), 2)
    del k
    return a0, a1, idx


def encode_bc3(img):
    """img (h, w, 4) uint8 -> bytes (bloques por filas)"""
    px, _ = _blocks(img.astype(np.float32))
    c0, c1, ci = _encode_color(px[..., :3])
    a0, a1, ai = _encode_alpha(px[..., 3])
    nb = px.shape[0]
    out = np.zeros((nb, 16), np.uint8)
    out[:, 0] = a0; out[:, 1] = a1
    bits = np.zeros(nb, np.uint64)
    for i in range(16):
        bits |= ai[:, i].astype(np.uint64) << np.uint64(3 * i)
    for j in range(6):
        out[:, 2 + j] = ((bits >> np.uint64(8 * j)) & np.uint64(255)).astype(np.uint8)
    out[:, 8] = c0 & 255; out[:, 9] = c0 >> 8; out[:, 10] = c1 & 255; out[:, 11] = c1 >> 8
    cb = np.zeros(nb, np.uint32)
    for i in range(16):
        cb |= ci[:, i].astype(np.uint32) << np.uint32(2 * i)
    for j in range(4):
        out[:, 12 + j] = (cb >> np.uint32(8 * j)) & 255
    return out.tobytes()


def decode_bc3(data, h, w):
    """bytes -> (h, w, 4) uint8 (para revisar el resultado)"""
    bh, bw = max(1, (h + 3) // 4), max(1, (w + 3) // 4)
    b = np.frombuffer(data, np.uint8).reshape(bh * bw, 16)
    a0 = b[:, 0].astype(np.float32); a1 = b[:, 1].astype(np.float32)
    bits = np.zeros(len(b), np.uint64)
    for j in range(6):
        bits |= b[:, 2 + j].astype(np.uint64) << np.uint64(8 * j)
    ai = np.stack([(bits >> np.uint64(3 * i)) & np.uint64(7) for i in range(16)], 1).astype(np.int64)
    w0 = np.array([7, 0, 6, 5, 4, 3, 2, 1], np.float32) / 7.0
    lv8 = a0[:, None] * w0 + a1[:, None] * (1 - w0)
    w6 = np.array([5, 0, 4, 3, 2, 1], np.float32) / 5.0
    lv6 = np.concatenate([a0[:, None] * w6 + a1[:, None] * (1 - w6), np.zeros((len(b), 1)), np.full((len(b), 1), 255.0)], 1)
    lv = np.where((a0 > a1)[:, None], lv8, lv6)
    alpha = np.take_along_axis(lv, ai, 1)
    c0 = b[:, 8].astype(np.uint32) | (b[:, 9].astype(np.uint32) << 8)
    c1 = b[:, 10].astype(np.uint32) | (b[:, 11].astype(np.uint32) << 8)
    cb = np.zeros(len(b), np.uint32)
    for j in range(4):
        cb |= b[:, 12 + j].astype(np.uint32) << np.uint32(8 * j)
    ci = np.stack([(cb >> np.uint32(2 * i)) & 3 for i in range(16)], 1).astype(np.int64)
    pal = _palette(c0, c1)
    col = np.take_along_axis(pal, ci[:, :, None].repeat(3, 2), 1)
    px = np.concatenate([col, alpha[..., None]], -1)
    img = px.reshape(bh, bw, 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(bh * 4, bw * 4, 4)
    return np.clip(np.rint(img[:h, :w]), 0, 255).astype(np.uint8)
