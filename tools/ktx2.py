"""Lectura y escritura minima de KTX2 (https://registry.khronos.org/KTX/specs/2.0/ktxspec.v2.html)
para las texturas del juego: arrays 2D o texturas 2D, sin supercompresion, en los formatos que usa
el motor (angelical/engine/render/TextureFile.cpp lo lee con libktx).

  write(path, fmt, width, height, levels, array=True)
      levels[m][l] = bytes de la capa l del mip m (mip 0 = el mayor)
  read(path) -> (fmt, width, height, levels, array)
"""
import struct

IDENTIFIER = b'\xabKTX 20\xbb\r\n\x1a\n'

# VkFormat
R8G8B8A8_UNORM = 37
R8G8B8A8_SRGB = 43
BC3_UNORM = 137
BC3_SRGB = 138

_FORMATS = {  # formato -> (bytes por bloque, lado del bloque, sRGB)
    R8G8B8A8_UNORM: (4, 1, False), R8G8B8A8_SRGB: (4, 1, True),
    BC3_UNORM: (16, 4, False), BC3_SRGB: (16, 4, True),
}


def level_size(fmt, width, height):
    """Bytes de una capa de un mip (width x height texeles)."""
    bb, side, _ = _FORMATS[fmt]
    return ((width + side - 1) // side) * ((height + side - 1) // side) * bb


def _dfd(fmt):
    """Descriptor de formato de datos (bloque basico de Khronos Data Format 1.3)."""
    bb, side, srgb = _FORMATS[fmt]
    transfer = 2 if srgb else 1          # KHR_DF_TRANSFER_SRGB / LINEAR
    alpha_q = 0x80 if srgb else 0        # el alfa de una textura sRGB es lineal
    if side == 1:  # RGBA8: modelo RGBSDA, una muestra de 8 bits por canal
        model, dims = 1, (0, 0, 0, 0)
        samples = [(i * 8, 8, ch, 0, 255) for i, ch in enumerate((0, 1, 2, 15 | alpha_q))]
    else:          # BC3: modelo BC3, bloque de 4x4 = alfa (64 bits) + color (64 bits)
        model, dims = 130, (3, 3, 0, 0)
        samples = [(0, 64, 15 | alpha_q, 0, 0xFFFFFFFF), (64, 64, 0, 0, 0xFFFFFFFF)]
    block = struct.pack('<IHHBBBB4B8B', 0, 2, 24 + 16 * len(samples), model, 1, transfer, 0, *dims, bb, 0, 0, 0, 0, 0, 0, 0)
    for off, bits, ch, lo, hi in samples:
        block += struct.pack('<HBB4BII', off, bits - 1, ch, 0, 0, 0, 0, lo, hi)
    return struct.pack('<I', 4 + len(block)) + block


def _kv(key, value):
    entry = key.encode() + b'\0' + value.encode() + b'\0'
    data = struct.pack('<I', len(entry)) + entry
    return data + b'\0' * (-len(data) % 4)


def write(path, fmt, width, height, levels, array=True):
    if fmt not in _FORMATS:
        raise ValueError('formato no admitido: %r' % fmt)
    nlayers = len(levels[0])
    for m, lv in enumerate(levels):
        want = level_size(fmt, max(1, width >> m), max(1, height >> m))
        if len(lv) != nlayers or any(len(b) != want for b in lv):
            raise ValueError('mip %d: se esperaban %d capas de %d bytes' % (m, nlayers, want))
    nlev = len(levels)
    dfd = _dfd(fmt)
    kvd = _kv('KTXwriter', 'Kiri tools/ktx2.py')
    dfd_off = 80 + 24 * nlev
    kvd_off = dfd_off + len(dfd)
    align = 16 if _FORMATS[fmt][1] == 4 else 4  # mcm(tamano de bloque, 4)
    pos = kvd_off + len(kvd)
    # los mips se guardan del menor al mayor, cada uno alineado
    offsets = [0] * nlev
    for m in reversed(range(nlev)):
        pos += -pos % align
        offsets[m] = pos
        pos += sum(len(b) for b in levels[m])
    out = bytearray(IDENTIFIER)
    out += struct.pack('<9I', fmt, 1, width, height, 0, nlayers if array else 0, 1, nlev, 0)
    out += struct.pack('<IIIIQQ', dfd_off, len(dfd), kvd_off, len(kvd), 0, 0)
    for m in range(nlev):
        size = sum(len(b) for b in levels[m])
        out += struct.pack('<QQQ', offsets[m], size, size)
    out += dfd + kvd
    for m in reversed(range(nlev)):
        out += b'\0' * (offsets[m] - len(out))
        for b in levels[m]:
            out += b
    with open(path, 'wb') as f:
        f.write(out)


def read(path):
    with open(path, 'rb') as f:
        data = f.read()
    if data[:12] != IDENTIFIER:
        raise ValueError('%s: no es un KTX2' % path)
    fmt, _, width, height, depth, layers, faces, nlev, sc = struct.unpack_from('<9I', data, 12)
    if fmt not in _FORMATS or depth or faces != 1 or sc:
        raise ValueError('%s: solo texturas 2D sin supercompresion en RGBA8/BC3' % path)
    array = layers > 0
    layers = max(layers, 1)
    levels = []
    for m in range(max(nlev, 1)):
        off, size, _ = struct.unpack_from('<QQQ', data, 80 + 24 * m)
        per = level_size(fmt, max(1, width >> m), max(1, height >> m))
        assert size == per * layers, path
        levels.append([data[off + i * per:off + (i + 1) * per] for i in range(layers)])
    return fmt, width, height, levels, array
