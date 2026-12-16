# Animacion propia del protagonista: esqueleto humanoide propio (HZH), matematicas de pose (numpy) y
# archivo .hzanim. Lo usa tools/anim_protagonista.py. Todo es original y se distribuye.
#
# Cuaterniones como arrays (..., 4) en orden x, y, z, w. Espacio del personaje: Y arriba, delante = -Z,
# derecha = +X (el lado izquierdo del personaje queda en -X). Pose de reposo: en T, de pie, mirando a -Z.
import struct
import numpy as np


# --------------------------------------------------------------------------- cuaterniones
def qmul(a, b):
    ax, ay, az, aw = np.moveaxis(a, -1, 0)
    bx, by, bz, bw = np.moveaxis(b, -1, 0)
    return np.stack([aw * bx + ax * bw + ay * bz - az * by,
                     aw * by - ax * bz + ay * bw + az * bx,
                     aw * bz + ax * by - ay * bx + az * bw,
                     aw * bw - ax * bx - ay * by - az * bz], -1)


def qinv(q):
    return q * np.array([-1, -1, -1, 1], np.float64)


def qnorm(q):
    return q / np.linalg.norm(q, axis=-1, keepdims=True)


def qrot(q, v):
    u, w = q[..., :3], q[..., 3:4]
    t = 2.0 * np.cross(u, v)
    return v + w * t + np.cross(u, t)


def qaxis(axis, ang):
    axis = np.asarray(axis, np.float64)
    axis = axis / np.linalg.norm(axis, axis=-1, keepdims=True)
    ang = np.asarray(ang, np.float64)[..., None]
    return np.concatenate([axis * np.sin(ang / 2), np.cos(ang / 2)], -1)


def qbetween(a, b):
    """giro minimo que lleva la direccion a a la direccion b"""
    a = a / np.linalg.norm(a, axis=-1, keepdims=True)
    b = b / np.linalg.norm(b, axis=-1, keepdims=True)
    c = np.cross(a, b)
    w = 1.0 + np.sum(a * b, -1, keepdims=True)
    return qnorm(np.concatenate([c, w], -1))


def qlog(q):
    q = np.where(q[..., 3:4] < 0, -q, q)
    s = np.linalg.norm(q[..., :3], axis=-1, keepdims=True)
    ang = 2.0 * np.arctan2(s, q[..., 3:4])
    return np.where(s > 1e-9, q[..., :3] / np.maximum(s, 1e-12) * ang, 2.0 * q[..., :3])


def qexp(v):
    ang = np.linalg.norm(v, axis=-1, keepdims=True)
    ax = np.where(ang > 1e-9, v / np.maximum(ang, 1e-12), 0.0)
    return np.concatenate([ax * np.sin(ang / 2), np.cos(ang / 2)], -1)


def qslerp(a, b, t):
    t = np.asarray(t, np.float64)
    if t.ndim:
        t = t[..., None]
    b = np.where(np.sum(a * b, -1, keepdims=True) < 0, -b, b)
    return qnorm(qmul(a, qexp(qlog(qmul(qinv(a), b)) * t)))


# --------------------------------------------------------------------------- esqueleto propio
# HZH: humanoide de 27 huesos para el protagonista (hombre joven de 1,72 m, hombros mas anchos que la
# cintura). Cabezas de hueso en reposo (m, espacio del personaje, suelo en y = 0). Todos los huesos
# tienen el giro de reposo identidad: su direccion la marca el hijo.
_S = {'L': -1.0, 'R': 1.0}


def _hzh_bones():
    b = [('Pelvis', None, (0.0, 0.975, 0.0)),
         ('Spine1', 'Pelvis', (0.0, 1.035, 0.005)),
         ('Spine2', 'Spine1', (0.0, 1.150, 0.010)),
         ('Chest', 'Spine2', (0.0, 1.265, 0.005)),
         ('Neck', 'Chest', (0.0, 1.455, 0.010)),
         ('Head', 'Neck', (0.0, 1.545, 0.000)),
         ('Eyes', 'Head', (0.0, 1.625, -0.075))]
    for s in 'LR':
        x = _S[s]
        b += [('Clavicle.' + s, 'Chest', (0.030 * x, 1.425, -0.010)),
              ('UpperArm.' + s, 'Clavicle.' + s, (0.190 * x, 1.435, 0.010)),
              ('Forearm.' + s, 'UpperArm.' + s, (0.480 * x, 1.435, 0.010)),
              ('Hand.' + s, 'Forearm.' + s, (0.735 * x, 1.435, 0.010)),
              ('Fingers.' + s, 'Hand.' + s, (0.825 * x, 1.430, -0.005)),
              ('Thumb.' + s, 'Hand.' + s, (0.760 * x, 1.425, -0.035))]
    for s in 'LR':
        x = _S[s]
        b += [('Thigh.' + s, 'Pelvis', (0.092 * x, 0.915, 0.000)),
              ('Shin.' + s, 'Thigh.' + s, (0.095 * x, 0.495, 0.000)),
              ('Foot.' + s, 'Shin.' + s, (0.098 * x, 0.080, 0.020)),
              ('Toe.' + s, 'Foot.' + s, (0.110 * x, 0.020, -0.120))]
    return b


class Rig:
    """esqueleto con la misma interfaz que usa el generador: nombres, padres, reposo (giro y cabeza en el
    espacio del personaje), raices y cinematica directa"""

    def __init__(self, names, parent, restQ, restH):
        self.names, self.parent = list(names), list(parent)
        self.restQ, self.restH = np.asarray(restQ, np.float64), np.asarray(restH, np.float64)
        self.index = {n: i for i, n in enumerate(self.names)}
        self.roots = [i for i, p in enumerate(self.parent) if p < 0]

    def bone(self, name):
        return self.index[name]

    def has(self, name):
        return name in self.index

    def fk(self, q, p):
        """local (F, B, 4/3) -> mundo del personaje: giro (F, B, 4) y cabeza (F, B, 3)"""
        wq, wh = np.zeros_like(q), np.zeros_like(p)
        for i, par in enumerate(self.parent):  # padres delante
            if par < 0:
                wq[:, i], wh[:, i] = q[:, i], p[:, i]
            else:
                wq[:, i] = qnorm(qmul(wq[:, par], q[:, i]))
                wh[:, i] = wh[:, par] + qrot(wq[:, par], p[:, i])
        return wq, wh


def hzh_rig():
    bones = _hzh_bones()
    names = [n for n, _, _ in bones]
    parent = [-1 if p is None else names.index(p) for _, p, _ in bones]
    restH = np.array([h for _, _, h in bones], np.float64)
    restQ = np.tile([0.0, 0.0, 0.0, 1.0], (len(bones), 1))
    return Rig(names, parent, restQ, restH)


# --------------------------------------------------------------------------- archivo .hzanim
# HZANIM01 | u32 huesos | por hueso: nombre[32], i32 padre, cabeza[3], giro xyzw[4] (reposo, espacio
# del personaje) | u32 clips | por clip: nombre[32], u32 fotogramas, f32 fps, u32 banderas (1 = bucle,
# el ultimo fotograma repite el primero), f32 velocidad (m/s, plano) | por fotograma y hueso: giro
# local xyzw[4] + posicion local[3] (raices: en el espacio del personaje, con el avance incluido).
def _name32(s):
    b = s.encode('utf-8')[:31]
    return b + b'\0' * (32 - len(b))


def save_hzanim(path, rig, clips):
    """clips: lista de (nombre, fps, q (F, B, 4), p (F, B, 3), bucle, velocidad)"""
    out = bytearray(b'HZANIM01')
    out += struct.pack('<I', len(rig.names))
    for i, n in enumerate(rig.names):
        out += _name32(n) + struct.pack('<i', rig.parent[i])
        out += struct.pack('<3f', *rig.restH[i]) + struct.pack('<4f', *rig.restQ[i])
    out += struct.pack('<I', len(clips))
    for name, fps, q, p, loop, speed in clips:
        out += _name32(name) + struct.pack('<IfIf', q.shape[0], fps, 1 if loop else 0, speed)
        out += np.concatenate([q, p], -1).astype('<f4').tobytes()
    with open(path, 'wb') as f:
        f.write(out)
