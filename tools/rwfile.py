"""Lector minimo de DFF/TXD de RenderWare 3.x (GTA San Andreas, PC): geometria, prelight, UV y
materiales de los DFF; texturas D3D8/D3D9 (DXT1, DXT5, 8888, 888, 1555) de los TXD. Lo usa
tools/import_bn.py."""
import struct, sys, os
import numpy as np


def chunks(b, off, end):
    while off + 12 <= end:
        t, s, v = struct.unpack_from('<III', b, off)
        yield t, off + 12, off + 12 + s, v
        off += 12 + s


def find(b, off, end, t):
    for tt, a, e, v in chunks(b, off, end):
        if tt == t: return a, e, v
    return None


def read_dff(path):
    b = open(path, 'rb').read()
    out = []
    for t, a, e, v in chunks(b, 0, len(b)):
        if t != 0x10: continue
        frames = []
        fl = find(b, a, e, 0x0E)
        if fl:
            st = find(b, fl[0], fl[1], 0x01)
            n = struct.unpack_from('<I', b, st[0])[0]
            for i in range(n):
                o = st[0] + 4 + i * 56
                rot = np.array(struct.unpack_from('<9f', b, o)).reshape(3, 3)
                pos = np.array(struct.unpack_from('<3f', b, o + 36))
                parent = struct.unpack_from('<i', b, o + 48)[0]
                frames.append((rot, pos, parent))
        gl = find(b, a, e, 0x1A)
        geoms = []
        for gt, ga, ge, gv in chunks(b, find(b, gl[0], gl[1], 0x01)[1], gl[1]):
            if gt != 0x0F: continue
            st = find(b, ga, ge, 0x01)
            o = st[0]
            flags, ntri, nv, nmt = struct.unpack_from('<IIII', b, o); o += 16
            if gv < 0x34000: o += 12  # luz ambiente/difusa/especular antigua
            native = flags & 0x01000000
            g = dict(flags=flags, ntri=ntri, nv=nv)
            if not native:
                if flags & 0x08:
                    g['prelit'] = np.frombuffer(b, np.uint8, nv * 4, o).reshape(nv, 4); o += nv * 4
                ntex = (flags >> 16) & 0xFF
                if ntex == 0: ntex = 2 if flags & 0x80 else (1 if flags & 0x04 else 0)
                uvs = []
                for _ in range(ntex):
                    uvs.append(np.frombuffer(b, np.float32, nv * 2, o).reshape(nv, 2)); o += nv * 8
                g['uv'] = uvs
                tri = np.frombuffer(b, np.uint16, ntri * 4, o).reshape(ntri, 4); o += ntri * 8
                g['tris'] = tri[:, [1, 0, 3]].astype(np.int64)
                g['tmat'] = tri[:, 2].astype(np.int64)
            for _ in range(nmt):
                o += 16
                hv, hn = struct.unpack_from('<II', b, o); o += 8
                if hv:
                    g['pos'] = np.frombuffer(b, np.float32, nv * 3, o).reshape(nv, 3); o += nv * 12
                if hn:
                    g['nrm'] = np.frombuffer(b, np.float32, nv * 3, o).reshape(nv, 3); o += nv * 12
                break
            ml = find(b, st[1], ge, 0x08)
            mats = []
            if ml:
                for mt, ma, me, mv in chunks(b, find(b, ml[0], ml[1], 0x01)[1], ml[1]):
                    if mt != 0x07: continue
                    ms = find(b, ma, me, 0x01)
                    col = struct.unpack_from('<4B', b, ms[0] + 4)
                    textured = struct.unpack_from('<I', b, ms[0] + 12)[0]
                    name = ''
                    tx = find(b, ms[1], me, 0x06)
                    if tx:
                        strs = [x for x in chunks(b, tx[0], tx[1]) if x[0] == 0x02]
                        if strs: name = b[strs[0][1]:strs[0][2]].split(b'\0')[0].decode('latin1')
                    mats.append(dict(color=col, tex=name))
            g['mats'] = mats
            geoms.append(g)
        out.append(dict(frames=frames, geoms=geoms))
    return out


def read_txd(path, want=None):
    """Devuelve {nombre: (w, h, formato, rgba ndarray o None)} (D3D8/D3D9 DXT1/3/5 y 8888)."""
    b = open(path, 'rb').read()
    res = {}
    for t, a, e, v in chunks(b, 0, len(b)):
        if t != 0x16: continue
        for nt, na, ne, nv in chunks(b, find(b, a, e, 0x01)[1], e):
            if nt != 0x15: continue
            st = find(b, na, ne, 0x01)
            o = st[0]
            platform = struct.unpack_from('<I', b, o)[0]
            name = b[o + 8:o + 40].split(b'\0')[0].decode('latin1')
            alpha = b[o + 40:o + 72].split(b'\0')[0].decode('latin1')
            rf, d3d, w, h, depth, mips, rtype, comp = struct.unpack_from('<I4sHHBBBB', b, o + 72)
            fourcc = d3d.decode('latin1', 'replace')
            img = None
            fourcc0 = fourcc
            d3dn = struct.unpack_from('<I', d3d)[0]
            if platform == 9 and not fourcc.startswith('DXT'):
                fourcc = {21: 'BGRA', 22: 'BGRX', 25: '1555', 23: '565'}.get(d3dn, '?%d' % d3dn)
            if want is None or name.lower() in want:
                size = struct.unpack_from('<I', b, o + 88)[0]
                data = b[o + 92:o + 92 + size]
                d3dn = struct.unpack_from('<I', d3d)[0]
                if platform == 8 and comp in (1, 3, 5): fourcc = 'DXT%d' % comp
                elif platform == 9 and not fourcc.startswith('DXT'):
                    fourcc = {21: 'BGRA', 22: 'BGRX', 25: '1555', 23: '565'}.get(d3dn, '?%d' % d3dn)
                img = decode(data, w, h, fourcc, rf)
            res[name] = (w, h, fourcc, img)
    return res


def decode(data, w, h, fourcc, rf):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    if fourcc == 'DXT5':
        import bcn
        return bcn.decode_bc3(data, h, w) if w == h else None
    if fourcc == 'DXT3':
        return None
    if fourcc == 'DXT1':
        bw, bh = max(1, (w + 3) // 4), max(1, (h + 3) // 4)
        bl = np.frombuffer(data, np.uint8, bw * bh * 8).reshape(-1, 8)
        c0 = bl[:, 0].astype(np.uint32) | bl[:, 1].astype(np.uint32) << 8
        c1 = bl[:, 2].astype(np.uint32) | bl[:, 3].astype(np.uint32) << 8
        def ex(c):
            r, g, bb = (c >> 11) & 31, (c >> 5) & 63, c & 31
            return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (bb << 3) | (bb >> 2)], -1).astype(np.float32)
        e0, e1 = ex(c0), ex(c1)
        four = (c0 > c1)[:, None]
        p2 = np.where(four, (2 * e0 + e1) / 3, (e0 + e1) / 2)
        p3 = np.where(four, (e0 + 2 * e1) / 3, 0)
        pal = np.stack([e0, e1, p2, p3], 1)
        alpha = np.stack([np.full(len(bl), 255.), np.full(len(bl), 255.), np.full(len(bl), 255.), np.where(four[:, 0], 255., 0.)], 1)
        bits = bl[:, 4].astype(np.uint32) | bl[:, 5].astype(np.uint32) << 8 | bl[:, 6].astype(np.uint32) << 16 | bl[:, 7].astype(np.uint32) << 24
        idx = np.stack([(bits >> (2 * i)) & 3 for i in range(16)], 1).astype(np.int64)
        col = np.take_along_axis(pal, idx[:, :, None].repeat(3, 2), 1)
        a = np.take_along_axis(alpha, idx, 1)
        px = np.concatenate([col, a[..., None]], -1).reshape(bh, bw, 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(bh * 4, bw * 4, 4)
        return px[:h, :w].astype(np.uint8)
    if fourcc == '1555':
        v = np.frombuffer(data, np.uint16, w * h).reshape(h, w).astype(np.uint32)
        r, g, bb, a = (v >> 10) & 31, (v >> 5) & 31, v & 31, v >> 15
        return np.stack([r << 3 | r >> 2, g << 3 | g >> 2, bb << 3 | bb >> 2, a * 255], -1).astype(np.uint8)
    if fourcc in ('BGRA', 'BGRX') or (rf & 0xF00) in (0x500, 0x600):  # 8888 / 888 (BGRA)
        px = np.frombuffer(data, np.uint8, w * h * 4).reshape(h, w, 4)[..., [2, 1, 0, 3]]
        return px.copy()
    return None


if __name__ == '__main__':
    for p in sys.argv[1:]:
        for c in read_dff(p):
            for g in c['geoms']:
                print(os.path.basename(p), 'v', g['nv'], 't', g['ntri'], 'flags', hex(g['flags']),
                      'prelit' if 'prelit' in g else '', [m['tex'] for m in g['mats']])
