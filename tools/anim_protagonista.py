# Animaciones propias del protagonista sin arma desenvainada: reposo, andar, trote, carrera, salto
# (preparacion, aire, aterrizaje) y frenazo. Se escriben con curvas, no con poses copiadas: el mismo
# codigo las hornea sobre cualquier esqueleto humanoide en T (el propio HZH de tools/hz_anim_lib.py y,
# solo en local, el placeholder privado de Ico). Todo lo de este archivo es original y se distribuye.
#
#   python tools/anim_protagonista.py            -> assets/anim/protagonista.hzanim (esqueleto HZH)
#   tools/privado_ico_derivar.py las hornea tambien sobre Ico (privado/, no se distribuye)
#
# Identidad corporal (BODY, comun a todas): un chico de 19 anos corriente, no un guerrero. Cabeza un poco
# adelantada, hombros algo caidos y hacia delante, brazos que cuelgan separados del cuerpo (hombros mas
# anchos que la cintura), manos sueltas a medio cerrar. Pequenas asimetrias: el brazo derecho bracea mas,
# el pie izquierdo sale mas abierto y de pie carga el peso sobre la pierna derecha. Nada marcial.
#
# Principios: anticipacion (salto), seguimiento y accion superpuesta (brazos, cabeza y hombros llegan
# tarde respecto a la cadera), peso (la pierna apoyada se dobla y el cuerpo baja al cargar), pies que
# no patinan (IK con el pie clavado), aceleracion y frenado progresivos (curvas monotonas con algo de
# sobrepaso). Convenios de angulos (grados): ver build().
import os
import sys
import numpy as np
from hz_anim_lib import qmul, qinv, qnorm, qrot, qaxis, qbetween, qslerp, hzh_rig, save_hzanim

X, Y, Z = np.eye(3)
FPS = 60.0


# --------------------------------------------------------------------------- curvas
def R(axis, deg):
    deg = np.asarray(deg, float)
    return qaxis(np.broadcast_to(axis, deg.shape + (3,)), np.radians(deg))


def mul(*qs):
    out = qs[0]
    for q in qs[1:]:
        out = qmul(out, q)
    return qnorm(out)


def lerp(a, b, f):
    return a + (b - a) * f


def periodic(keys, t):
    """curva periodica (fase en [0,1)) por puntos (fase, valor): Hermite con tangentes de Catmull-Rom"""
    ks = sorted(keys)
    ph = np.array([k[0] for k in ks], float)
    v = np.array([k[1] for k in ks], float)
    PH = np.concatenate([ph[-2:] - 1, ph, ph[:2] + 1])
    V = np.concatenate([v[-2:], v, v[:2]])
    t = np.mod(np.asarray(t, float), 1.0)
    i = np.searchsorted(PH, t, 'right') - 1
    t0, t1, t2, t3 = PH[i - 1], PH[i], PH[i + 1], PH[i + 2]
    p0, p1, p2, p3 = V[i - 1], V[i], V[i + 1], V[i + 2]
    h = t2 - t1
    u = (t - t1) / h
    m1 = (p2 - p0) / (t2 - t0) * h
    m2 = (p3 - p1) / (t3 - t1) * h
    u2, u3 = u * u, u * u * u
    return (2 * u3 - 3 * u2 + 1) * p1 + (u3 - 2 * u2 + u) * m1 + (-2 * u3 + 3 * u2) * p2 + (u3 - u2) * m2


def curve(keys, t, period=None):
    """curva por puntos (t, valor) monotona entre puntos (sin rebotes que no esten en los puntos: un
    sobrepaso se escribe como un punto mas). Con 'period' es periodica; si no, constante fuera."""
    ks = sorted(keys)
    T = np.array([k[0] for k in ks], float)
    V = np.array([k[1] for k in ks], float)
    t = np.asarray(t, float)
    if len(T) == 1:
        return np.full_like(t, V[0])
    if period:
        keep = T < T[0] + period - 1e-9
        T, V = T[keep], V[keep]
        T = np.concatenate([T[-2:] - period, T, T[:2] + period])
        V = np.concatenate([V[-2:], V, V[:2]])
        t = np.mod(t - T[2], period) + T[2]
    else:
        t = np.clip(t, T[0], T[-1])
    h = np.diff(T)
    d = np.diff(V) / h
    m = np.zeros_like(V)
    for k in range(1, len(V) - 1):
        if d[k - 1] * d[k] > 0:
            w1, w2 = 2 * h[k] + h[k - 1], h[k] + 2 * h[k - 1]
            m[k] = (w1 + w2) / (w1 / d[k - 1] + w2 / d[k])
    i = np.clip(np.searchsorted(T, t, 'right') - 1, 0, len(T) - 2)
    u = (t - T[i]) / h[i]
    u2, u3 = u * u, u * u * u
    return ((2 * u3 - 3 * u2 + 1) * V[i] + (u3 - 2 * u2 + u) * h[i] * m[i] + (-2 * u3 + 3 * u2) * V[i + 1] +
            (u3 - u2) * h[i] * m[i + 1])


def wobble(t, period, terms):
    """ruido suave y periodico: suma de senos con un numero entero de vueltas por periodo"""
    out = np.zeros_like(np.asarray(t, float))
    for amp, k, ph in terms:
        out += amp * np.sin(2 * np.pi * (k * t / period + ph))
    return out


def impact(t, contacts, dur, tau=0.07):
    """respuesta al apoyo (0..1): sube en 'tau' s tras cada contacto y se amortigua (fase periodica)"""
    out = np.zeros_like(t)
    for c in contacts:
        s = np.mod(t - c, 1.0) * dur / tau
        out += s * np.exp(1.0 - s)
    return out


def smooth01(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def step_arc(t, t0, t1, a, b, lift):
    """pie que se recoloca de a a b entre t0 y t1 (s) levantandose 'lift' m; devuelve posicion y peso
    de apoyo (0 en el aire)"""
    u = np.clip((t - t0) / (t1 - t0), 0.0, 1.0)
    s = smooth01(u)
    pos = np.asarray(a, float)[None] * (1 - s)[:, None] + np.asarray(b, float)[None] * s[:, None]
    pos[:, 1] += lift * np.sin(np.pi * u)
    return pos


# --------------------------------------------------------------------------- identidad corporal
BODY = dict(
    neck_fwd=5.0,      # cabeza adelantada
    lean=1.5,          # tronco algo vencido
    chest_bend=2.5,    # espalda un poco redonda
    protract=3.0,      # hombros hacia delante
    clav_drop=1.5,     # hombros caidos (relajados)
    arm_abd=9.0,       # brazos separados del cuerpo
    inrot=10.0,        # palmas hacia los muslos, un poco atras
    elbow=14.0, wrist=6.0, curl=20.0, thumb=14.0,
    toeout={'L': 9.0, 'R': 5.0},
    arm_asym=0.12,     # el brazo derecho bracea un 12 % mas
)
SG = {'L': 1.0, 'R': -1.0}   # signo de los giros en Y y Z (simetria respecto al plano X = 0)


# --------------------------------------------------------------------------- esqueleto
class Roles:
    """que hueso hace cada papel en un esqueleto humanoide en T (HZH o Ico)"""

    def __init__(self, rig):
        self.rig = rig
        n = rig.names
        if 'Hips_Root' in rig.names:  # Ico (placeholder privado): dos raices, dos huesos de tronco
            self.pelvis = 'Hips_Root'
            self.spine = [('Torso_Root', 0.45), ('Spine', 1.0)]
            self.eyes = ['Eye.L', 'Eye.R']
            fing = ('Ring', 'Index', 'Pinky', 'Middle')
            self.fingers = {s: [x for x in n if x.endswith('.' + s) and x.split('.')[0][:-1] in fing and
                                not x.startswith('Pinky0')] for s in 'LR'}
            self.thumbs = {s: [x for x in n if x.startswith('Thumb') and x.endswith('.' + s)] for s in 'LR'}
            self.finger_mult = 1.0   # dos falanges por dedo
        else:                         # HZH
            self.pelvis = 'Pelvis'
            self.spine = [('Spine1', 0.3), ('Spine2', 0.65), ('Chest', 1.0)]
            self.eyes = ['Eyes']
            self.fingers = {s: ['Fingers.' + s] for s in 'LR'}
            self.thumbs = {s: ['Thumb.' + s] for s in 'LR'}
            self.finger_mult = 1.8   # un hueso por todos los dedos
        self.chest = self.spine[-1][0]
        self.curl = {}
        for s in 'LR':
            for x in self.fingers[s]:
                self.curl[x] = ('curl.' + s, SG[s] * self.finger_mult)
            for x in self.thumbs[s]:
                self.curl[x] = ('thumb.' + s, SG[s])
        H, Q = rig.restH, rig.restQ
        self.restLq = [Q[i] if p < 0 else qnorm(qmul(qinv(Q[p]), Q[i])) for i, p in enumerate(rig.parent)]
        self.restLp = [H[i] if p < 0 else qrot(qinv(Q[p]), H[i] - H[p]) for i, p in enumerate(rig.parent)]
        B = rig.bone
        # escala del esqueleto respecto al HZH (pierna de cadera a tobillo: 0,835 m)
        self.k = (H[B('Thigh.L'), 1] - H[B('Foot.L'), 1]) / 0.835
        self.ankle = {s: H[B('Foot.' + s)].copy() for s in 'LR'}
        self.ball = {s: np.array([H[B('Toe.' + s), 0], 0.0, H[B('Toe.' + s), 2]]) for s in 'LR'}


class Ch(dict):
    """canales de una animacion: arrays (F,) que valen 0 si no se escriben"""

    def __init__(self, F):
        super().__init__()
        self.F = F

    def __missing__(self, k):
        v = np.zeros(self.F)
        self[k] = v
        return v


def build(rr, c):
    """canales -> pose local (q (F, B, 4), p (F, B, 3)). Cada hueso se pone como giro en el espacio del
    personaje respecto a su reposo en T (giro de mundo = R * reposo), asi no dependen de los ejes de cada
    esqueleto. Angulos en grados:
      pel_yaw/roll/tilt: pelvis (giro a la izquierda +, lado derecho arriba +, anteversion +); pel_x/y/z: m
      lean: tronco hacia delante (todo); chest_bend: extra en el pecho; tr_yaw/tr_roll: pecho (absoluto)
      head_yaw/pitch/roll: cabeza (izquierda +, abajo +); neck_fwd: cuello adelantado; eye_yaw/pitch
      por lado (.L/.R): clav_prot (hombro adelante), clav_drop (hombro abajo), sh_flex (brazo adelante),
      sh_abd (brazo separado, 90 = en cruz), sh_inrot, sh_cross (cruza por delante), elbow, wrist,
      curl, thumb; hip (muslo adelante), knee, ankle (punta arriba +), toe, add (aduccion), leg_yaw (punta
      hacia fuera)"""
    rig = rr.rig
    F = c.F
    W = {}
    W[rr.pelvis] = mul(R(Y, c['pel_yaw']), R(Z, c['pel_roll']), R(X, -c['pel_tilt']))
    for b, f in rr.spine:
        W[b] = mul(R(Y, lerp(c['pel_yaw'], c['tr_yaw'], f)), R(Z, lerp(0.5 * c['pel_roll'], c['tr_roll'], f)),
                   R(X, -(c['lean'] + f * c['chest_bend'])))
    chest = W[rr.chest]
    nk = 0.5 * (c['lean'] + c['chest_bend']) + 0.5 * c['head_pitch'] + c['neck_fwd']
    W['Neck'] = mul(R(Y, 0.5 * (c['tr_yaw'] + c['head_yaw'])), R(Z, 0.5 * (c['tr_roll'] + c['head_roll'])), R(X, -nk))
    W['Head'] = mul(R(Y, c['head_yaw']), R(Z, c['head_roll']), R(X, -c['head_pitch']))
    for e in rr.eyes:
        W[e] = mul(W['Head'], R(Y, c['eye_yaw']), R(X, -c['eye_pitch']))
    for s in 'LR':
        sg = SG[s]
        cl = mul(chest, R(Y, -sg * c['clav_prot.' + s]), R(Z, sg * c['clav_drop.' + s]))
        W['Clavicle.' + s] = cl
        up = mul(cl, R(Y, -sg * c['sh_cross.' + s]), R(X, c['sh_flex.' + s]), R(Z, sg * (90.0 - c['sh_abd.' + s])),
                 R(X, -c['sh_inrot.' + s]))
        W['UpperArm.' + s] = up
        W['Forearm.' + s] = mul(up, R(Y, -sg * c['elbow.' + s]))
        W['Hand.' + s] = mul(W['Forearm.' + s], R(Z, sg * c['wrist.' + s]))
        th = mul(R(Y, 0.5 * c['pel_yaw'] + sg * c['leg_yaw.' + s]), R(X, c['hip.' + s]), R(Z, sg * c['add.' + s]))
        sh = mul(th, R(X, -c['knee.' + s]))
        ft = mul(sh, R(X, c['ankle.' + s]))
        W['Thigh.' + s], W['Shin.' + s], W['Foot.' + s] = th, sh, ft
        W['Toe.' + s] = mul(ft, R(X, c['toe.' + s]))

    nb = len(rig.names)
    wq = np.zeros((F, nb, 4))
    q = np.zeros((F, nb, 4))
    for i, par in enumerate(rig.parent):
        n = rig.names[i]
        if n in W:
            wq[:, i] = qmul(W[n], rig.restQ[i][None])
        elif par < 0:
            wq[:, i] = rig.restQ[i]
        else:
            lq = np.broadcast_to(rr.restLq[i], (F, 4))
            if n in rr.curl:
                ch, k = rr.curl[n]
                lq = qnorm(qmul(qinv(rig.restQ[par])[None], qmul(R(Z, k * c[ch]), rig.restQ[i][None])))
            wq[:, i] = qmul(wq[:, par], lq)
        q[:, i] = wq[:, i] if par < 0 else qnorm(qmul(qinv(wq[:, par]), wq[:, i]))
    p = np.broadcast_to(np.array(rr.restLp), (F, nb, 3)).copy()
    off = np.stack([c['pel_x'], c['pel_y'], c['pel_z']], 1)
    for r in rig.roots:
        p[:, r] = rig.restH[r] + off
    return q, p


def body_defaults(c, rest=True):
    """postura de la identidad corporal (se suma a lo que escriba cada animacion)"""
    c['neck_fwd'] += BODY['neck_fwd']
    c['lean'] += BODY['lean']
    c['chest_bend'] += BODY['chest_bend']
    for s in 'LR':
        c['clav_prot.' + s] += BODY['protract']
        c['clav_drop.' + s] += BODY['clav_drop']
        c['sh_abd.' + s] += BODY['arm_abd']
        c['sh_inrot.' + s] += BODY['inrot']
        if rest:
            c['elbow.' + s] += BODY['elbow']
            c['wrist.' + s] += BODY['wrist']
            c['curl.' + s] += BODY['curl']
            c['thumb.' + s] += BODY['thumb']
        c['leg_yaw.' + s] += BODY['toeout'][s]


# --------------------------------------------------------------------------- piernas: IK y apoyos
def ik_leg(rr, q, p, s, A, footW, wgt=None):
    """muslo y espinilla para que el tobillo llegue a A (F, 3) y el pie quede con giro de mundo footW
    (F, 4); con 'wgt' (F,) se mezcla con lo que ya habia. La rodilla apunta hacia donde apuntaba."""
    rig = rr.rig
    B = rig.bone
    th, sh, ft = B('Thigh.' + s), B('Shin.' + s), B('Foot.' + s)
    hp = rig.parent[th]
    wq, wh = rig.fk(q, p)
    if wgt is not None:
        w = np.clip(wgt, 0.0, 1.0)
        A = wh[:, ft] * (1 - w)[:, None] + A * w[:, None]
        footW = qslerp(wq[:, ft], footW, w)
    l1 = np.linalg.norm(rig.restH[sh] - rig.restH[th])
    l2 = np.linalg.norm(rig.restH[ft] - rig.restH[sh])
    H, K0 = wh[:, th], wh[:, sh]
    d = A - H
    dist = np.clip(np.linalg.norm(d, axis=-1), abs(l1 - l2) + 1e-3, (l1 + l2) * 0.9995)
    u = d / np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-9)
    # la rodilla apunta hacia donde apuntaba y nunca hacia atras: se tira de ella hacia la punta del pie
    rel = qmul(footW, qinv(rig.restQ[ft])[None])
    fwd = qrot(rel, (rr.ball[s] - rr.ankle[s])[None])
    fwd[:, 1] = 0.0
    fwd /= np.maximum(np.linalg.norm(fwd, axis=-1, keepdims=True), 1e-9)
    pole = K0 - H
    pole = pole - np.sum(pole * u, -1, keepdims=True) * u
    pl = np.linalg.norm(pole, axis=-1, keepdims=True)
    pole = pole / np.maximum(pl, 1e-9) * np.clip(pl / 0.04, 0.0, 1.0) + 0.5 * fwd
    pole = pole - np.sum(pole * u, -1, keepdims=True) * u
    pole /= np.maximum(np.linalg.norm(pole, axis=-1, keepdims=True), 1e-9)
    cc = (l1 ** 2 - l2 ** 2 + dist ** 2) / (2 * dist)
    h = np.sqrt(np.maximum(l1 ** 2 - cc ** 2, 0.0))
    K = H + cc[:, None] * u + h[:, None] * pole
    A2 = H + dist[:, None] * u
    Q1 = qbetween(K0 - H, K - H)
    thW = qnorm(qmul(Q1, wq[:, th]))
    shin_dir = qrot(Q1, wh[:, ft] - K0)
    Q2 = qbetween(shin_dir, A2 - K)
    shW = qnorm(qmul(Q2, qmul(Q1, wq[:, sh])))
    q[:, th] = qnorm(qmul(qinv(wq[:, hp]), thW))
    q[:, sh] = qnorm(qmul(qinv(thW), shW))
    q[:, ft] = qnorm(qmul(qinv(shW), footW))


def plant(rr, q, p, s, ball_pos, yaw, pitch, wgt=None):
    """pie apoyado: la planta (bajo los dedos) en ball_pos (F, 3), punta girada 'yaw' grados hacia fuera
    y el pie con 'pitch' grados (negativo = talon levantado, de puntillas). Los dedos quedan en el suelo."""
    rig = rr.rig
    B = rig.bone
    sg = SG[s]
    F = q.shape[0]
    D = mul(R(Y, sg * np.broadcast_to(yaw, (F,))), R(X, np.broadcast_to(pitch, (F,))))
    a, b = rr.ankle[s], rr.ball[s]
    A = np.asarray(ball_pos, float) + qrot(D, (a - b)[None])
    ft, toe = B('Foot.' + s), B('Toe.' + s)
    footW = qmul(D, rig.restQ[ft][None])
    ik_leg(rr, q, p, s, A, footW, wgt)
    # dedos planos en el suelo
    wq, _ = rig.fk(q, p)
    toeW = qmul(R(Y, sg * np.broadcast_to(yaw, (F,))), rig.restQ[toe][None])
    lt = qnorm(qmul(qinv(wq[:, ft]), toeW))
    w = np.ones(F) if wgt is None else np.clip(wgt, 0.0, 1.0)
    q[:, toe] = qslerp(q[:, toe], lt, w)


def stance_ball(rr, s, dx=0.0, dz=0.0):
    """posicion de la planta en el suelo para una postura de pie (desplazamientos en m del HZH)"""
    b = rr.ball[s].copy()
    b[0] += dx * rr.k
    b[2] += dz * rr.k
    return b


def sole_points(rr, wq, wh, s):
    """talon y planta (bajo los dedos) del pie 's' en el mundo: (F, 3) cada uno"""
    rig = rr.rig
    fb = rig.bone('Foot.' + s)
    a = rig.restH[fb]
    heel = np.array([a[0], 0.0, a[2] + 0.035 * rr.k])
    rel = qmul(wq[:, fb], qinv(rig.restQ[fb])[None])
    return qrot(rel, (heel - a)[None]) + wh[:, fb], qrot(rel, (rr.ball[s] - a)[None]) + wh[:, fb]


def contact(rr, wq, wh, s):
    """punto de la suela que toca el suelo (el mas bajo: talon al llegar, planta al despegar) y su
    indice (0 talon, 1 planta). Al rodar el pie sobre el, ese punto no se mueve."""
    h, b = sole_points(rr, wq, wh, s)
    i = (b[:, 1] < h[:, 1]).astype(int)
    return np.where(i[:, None] == 1, b, h), i, (h, b)


# --------------------------------------------------------------------------- ciclos de marcha
def gait_channels(rr, g, t, dur, hip_k, abd_extra):
    F = len(t)
    c = Ch(F)
    body_defaults(c, rest=False)
    mid = g['mid_stance']
    yaw = -g['pelvis_yaw'] * np.cos(2 * np.pi * t)
    obl = -g['pelvis_drop'] * np.sin(2 * np.pi * (t + 0.25 - mid))
    c['pel_yaw'] += yaw
    c['pel_roll'] += obl
    c['pel_tilt'] += g['pelvis_tilt'] + g.get('tilt_osc', 1.5) * np.cos(4 * np.pi * (t - mid))
    c['pel_x'] += -g['sway'] * rr.k * np.cos(2 * np.pi * (t - mid))
    for s, off in (('L', 0.0), ('R', 0.5)):
        ph = t - off
        hip = periodic(g['hip'], ph)
        c['hip.' + s] += g['hip_pivot'] + hip_k * (hip - g['hip_pivot'])
        c['knee.' + s] += periodic(g['knee'], ph)
        c['ankle.' + s] += periodic(g['ankle'], ph)
        c['toe.' + s] += g['toe'] * np.exp(-((np.mod(ph - g['stance'] + 0.06, 1.0) - 0.06) / 0.05) ** 2)
        c['add.' + s] += g['adduct']
    I = impact(t, (0.0, 0.5), dur)
    I_late = impact(t - 0.035 / dur, (0.0, 0.5), dur)
    I_head = impact(t - 0.06 / dur, (0.0, 0.5), dur, 0.09)
    chest = g['chest_yaw'] * np.cos(2 * np.pi * t)
    c['lean'] += g['lean'] + g['lean_osc'] * np.cos(4 * np.pi * (t - mid - 0.1)) + g['dip'] * I
    c['chest_bend'] += 0.6 * g['dip'] * I
    c['tr_yaw'] += chest
    c['tr_roll'] += -0.4 * obl
    c['head_yaw'] += 0.25 * chest
    c['head_pitch'] += g['head_down'] + g['nod'] * I_head
    asym = BODY['arm_asym']
    for s, aoff in (('L', 0.5), ('R', 0.0)):
        amp = g['arm_amp'] * (1.0 + (0.5 if s == 'R' else -0.5) * asym)
        cc = np.cos(2 * np.pi * (t - aoff - g['arm_lag']))
        c['sh_flex.' + s] += g['arm_mean'] + amp * cc
        c['elbow.' + s] += g['elbow'] + g['elbow_amp'] * cc - g['elbow_impact'] * I_late
        c['sh_abd.' + s] += g['abduct'] - BODY['arm_abd'] + (0.0 if abd_extra is None else abd_extra[s])
        c['sh_inrot.' + s] += g['inrot'] - BODY['inrot']
        c['sh_cross.' + s] += g.get('cross', 0.0) * np.maximum(cc, 0.0)
        c['clav_prot.' + s] += g['protract'] * cc
        c['clav_drop.' + s] += g['shrug_impact'] * I_late + g.get('clav_lift', 0.0)
        c['wrist.' + s] += g['wrist']
        c['curl.' + s] += g['curl']
        c['thumb.' + s] += g.get('thumb', 0.8 * g['curl'])
    return c


def gait_cycle(rr, g, dur, hip_k=1.0, abd_extra=None, speed=None):
    """un ciclo de 'dur' s; fase 0 = apoyo del talon izquierdo, 0,5 = del derecho. Devuelve q, p locales
    (N+1 fotogramas, el ultimo = el primero, en el sitio) y la velocidad del pie apoyado (m/s)"""
    rig = rr.rig
    N = int(round(dur * FPS))
    t = np.arange(N + 1) / N
    c = gait_channels(rr, g, t, dur, hip_k, abd_extra)
    q, p = build(rr, c)
    pel = rig.bone(rr.pelvis)
    wq, wh = rig.fk(q, p)
    st = g['stance']
    phs = {s: np.mod(t - (0.0 if s == 'L' else 0.5), 1.0) for s in 'LR'}
    on = {s: phs[s] < st for s in 'LR'}

    # altura de la pelvis: la pone el pie apoyado (el peso dobla la rodilla); con los dos apoyados, el
    # que pide menos (el otro se dobla por IK); en el vuelo, parabola de caida libre
    y = np.full(N + 1, np.inf)
    for s in 'LR':
        P = contact(rr, wq, wh, s)[0]
        y = np.where(on[s], np.minimum(y, p[:, pel, 1] - P[:, 1]), y)
    yy = y[:N].copy()
    known = np.isfinite(yy)
    idx = np.where(known)[0]
    for f in range(N):
        if known[f]:
            continue
        a = idx[idx < f].max() if (idx < f).any() else idx.max() - N
        b = idx[idx > f].min() if (idx > f).any() else idx.min() + N
        ya, yb = yy[a % N], yy[b % N]
        ta, tb, tf = a / N * dur, b / N * dur, f / N * dur
        yy[f] = ya + (yb - ya) * (tf - ta) / (tb - ta) + 0.5 * 9.81 * (tf - ta) * (tb - tf) * g['flight']
    ys = np.convolve(np.concatenate([yy[-1:], yy, yy[:1]]), np.ones(3) / 3, 'valid')
    p[:, pel, 1] = np.append(ys, ys[0])
    for r in rig.roots:
        if r != pel:
            p[:, r, 1] = p[:, pel, 1] + (rig.restH[r] - rig.restH[pel])[1]
    wq, wh = rig.fk(q, p)

    # el pie apoyado rueda sobre el punto que toca el suelo sin resbalar: lo que retrocede ese punto
    # (material) es el avance del cuerpo. 'order': fotogramas del apoyo por fase.
    dt = dur / N
    vnat = []
    lock = {}
    for s in 'LR':
        P, ci, (hl, bl) = contact(rr, wq, wh, s)
        order = np.argsort(phs[s][:N])
        order = order[phs[s][order] < st]
        mat = np.where(ci[:, None] == 1, bl, hl)  # mismo punto material, fotograma a fotograma
        dz = np.zeros(N + 1)
        acc = 0.0
        v = []
        for j in range(1, len(order)):
            f, f0 = order[j], order[j - 1]
            pt_now = bl[f] if ci[f] else hl[f]
            pt_prev = bl[f0] if ci[f] else hl[f0]
            step = pt_now[2] - pt_prev[2]
            v.append(step / dt)
            acc += step
            dz[f] = acc
        vnat.append(np.mean(v))
        lock[s] = (order, dz, P)
    vnat = float(np.mean(vnat))
    if speed is None:
        return q, p, vnat

    # pie clavado: el punto de contacto retrocede justo a 'speed' y queda en el suelo; la correccion se
    # apaga en 0,1 de fase fuera del apoyo
    targets = {}
    for s in 'LR':
        order, dz, P = lock[s]
        ph = phs[s]
        cz_on = np.zeros(N + 1)
        for j, f in enumerate(order):
            cz_on[f] = speed * j * dt - dz[f]
        cz_on[order] -= cz_on[order].mean()  # la menor correccion posible respecto a las curvas
        cz_on[N] = cz_on[0]
        cy_on = -P[:, 1]
        fade_len = 0.10

        def fade(d):
            x = np.clip(1.0 - d / fade_len, 0.0, 1.0)
            return x * x * (3 - 2 * x)

        d_after, d_before = ph - st, 1.0 - ph
        i_to, i_td = order[-1], order[0]
        corr = []
        for con in (cz_on, cy_on):
            e_to, e_td = con[i_to], con[i_td]
            corr.append(np.where(on[s], con, np.where(d_after < d_before, e_to * fade(d_after), e_td * fade(d_before))))
        ft = rig.bone('Foot.' + s)
        A = wh[:, ft].copy()
        A[:, 2] += corr[0]
        A[:, 1] += corr[1]
        targets[s] = (A, wq[:, ft].copy())

    # si una pierna apoyada no llega (zancada larga en el doble apoyo), la pelvis baja lo justo: es
    # el punto mas bajo del paso
    drop = np.zeros(N + 1)
    for s in 'LR':
        th, sh, ft = (rig.bone(n + s) for n in ('Thigh.', 'Shin.', 'Foot.'))
        lmax = (np.linalg.norm(rig.restH[sh] - rig.restH[th]) + np.linalg.norm(rig.restH[ft] - rig.restH[sh])) * 0.988
        A = targets[s][0]
        H = wh[:, th]
        hz = np.linalg.norm((A - H)[:, [0, 2]], axis=-1)
        need = (H[:, 1] - A[:, 1]) - np.sqrt(np.maximum(lmax ** 2 - hz ** 2, 0.0))
        drop = np.maximum(drop, np.where(on[s], need, 0.0))
    if drop.max() > 0:
        dd = drop[:N]
        dd = np.maximum.reduce([np.roll(dd, r) for r in range(-2, 3)])
        dd = np.convolve(np.concatenate([dd[-3:], dd, dd[:3]]), np.ones(7) / 7, 'valid')
        drop = np.append(dd, dd[0])
        for r in rig.roots:
            p[:, r, 1] -= drop
    for s in 'LR':
        ik_leg(rr, q, p, s, *targets[s])
    return q, p, float(speed)


def make_gait(rr, g, dur, speed, name, penetration=None, log=print):
    """ajusta la amplitud de la cadera para que, con ciclo 'dur', la zancada natural vaya a 'speed', clava
    el pie apoyado a esa velocidad y, si se da 'penetration' (malla de verdad), aparta los brazos lo justo
    para que no atraviesen el cuerpo"""
    k = 1.0
    for _ in range(8):
        v = gait_cycle(rr, g, dur, k)[2]
        if abs(v - speed) < 0.01 * speed:
            break
        k *= (speed / max(v, 0.1)) ** 0.9
    n = int(round(dur * FPS))
    abd = {'L': np.zeros(n + 1), 'R': np.zeros(n + 1)}
    q, p, v = gait_cycle(rr, g, dur, k, abd, speed)
    pen = None
    if penetration is not None:
        for _ in range(12):
            wq, wh = rr.rig.fk(q, p)
            pen = penetration(wq, wh)
            if pen.max() < 0.002:
                break
            for j, s in enumerate('LR'):
                need = np.degrees(pen[:-1, j] / 0.35) * 1.3
                need = np.maximum.reduce([np.roll(need, r) for r in range(-3, 4)])
                need = np.convolve(np.concatenate([need[-4:], need, need[:4]]), np.ones(9) / 9, 'valid')
                abd[s] = abd[s] + np.append(need, need[0])
            q, p, v = gait_cycle(rr, g, dur, k, abd, speed)
        wq, wh = rr.rig.fk(q, p)
        pen = penetration(wq, wh)
    pel = rr.rig.bone(rr.pelvis)
    log(f'  {name}: ciclo {dur:.2f} s ({120 / dur:.0f} pasos/min), {v:.2f} m/s, cadera x{k:.2f}, '
        f'bote {100 * (p[:, pel, 1].max() - p[:, pel, 1].min()):.1f} cm'
        + ('' if pen is None else f', brazos apartados +{max(abd["L"].max(), abd["R"].max()):.1f} grados, '
                                  f'atraviesan {pen.max() * 100:.1f} cm'))
    return q, p, v


# Andar relajado (1,7 m/s, ~124 pasos/min): doble apoyo, el talon toca con la rodilla casi recta, la
# rodilla cede ~17 grados al cargar y la cadera sube sobre la pierna apoyada (pendulo invertido); balanceo
# lateral hacia el pie que apoya, brazos sueltos que se retrasan respecto a las piernas.
WALK = dict(
    stance=0.60, mid_stance=0.28, flight=0.0,
    hip=[(0.00, 24), (0.12, 19), (0.30, 3), (0.50, -17), (0.60, -12), (0.75, 14), (0.87, 28), (0.95, 26)],
    hip_pivot=2.0,
    knee=[(0.00, 4), (0.13, 17), (0.36, 8), (0.50, 13), (0.62, 40), (0.73, 62), (0.86, 28), (0.96, 5)],
    ankle=[(0.00, 0), (0.07, -6), (0.38, 8), (0.52, 6), (0.62, -24), (0.73, -4), (0.88, 3)],
    toe=22.0, adduct=1.0,
    pelvis_yaw=4.5, pelvis_drop=4.0, pelvis_tilt=4.0, tilt_osc=0.8, sway=0.022,
    lean=1.0, lean_osc=0.5, dip=1.0, chest_yaw=5.0, head_down=3.0, nod=0.8,
    arm_mean=-2.0, arm_amp=15.0, arm_lag=0.05, elbow=16.0, elbow_amp=8.0, elbow_impact=1.0,
    abduct=9.0, inrot=12.0, protract=3.0, shrug_impact=0.8, wrist=6.0, curl=20.0, thumb=14.0, cross=3.0,
)

# Trote (4,2 m/s, ~169 pasos/min): apoyo ~30 %, la rodilla cede ~45 grados al cargar el peso, el tronco
# se inclina mas que andando, la cabeza y los hombros acusan cada apoyo con un poco de retraso. Sin
# tecnica de atleta: codos que no se quedan fijos, brazos algo sueltos que cruzan un poco por delante y
# manos medio abiertas.
JOG = dict(
    stance=0.30, mid_stance=0.12, flight=1.0,
    hip=[(0.00, 30), (0.10, 17), (0.20, 0), (0.30, -24), (0.38, -18), (0.50, 4), (0.62, 26), (0.76, 38),
         (0.88, 35), (0.95, 32)],
    hip_pivot=6.0,
    knee=[(0.00, 12), (0.12, 44), (0.24, 22), (0.30, 14), (0.42, 55), (0.58, 92), (0.70, 80), (0.84, 40),
          (0.94, 15)],
    ankle=[(0.00, 8), (0.12, 18), (0.24, 4), (0.30, -28), (0.42, -14), (0.60, 0), (0.82, 10), (0.94, 9)],
    toe=28.0, adduct=2.5,
    pelvis_yaw=7.0, pelvis_drop=5.0, pelvis_tilt=6.0, sway=0.012,
    lean=7.0, lean_osc=1.2, dip=2.8, chest_yaw=8.0, head_down=4.0, nod=2.5,
    arm_mean=-4.0, arm_amp=26.0, arm_lag=0.04, elbow=84.0, elbow_amp=12.0, elbow_impact=6.0,
    abduct=11.0, inrot=4.0, protract=4.5, shrug_impact=3.0, wrist=8.0, curl=24.0, thumb=16.0, cross=7.0,
)

# Carrera (5,9 m/s, ~176 pasos/min, zancadas de 2 m): esfuerzo de verdad pero sin la carrera de velocista de los juegos de
# accion. Zancada mas larga y mas vuelo (mas bote), tronco mas inclinado, la rodilla sube hasta ~58
# grados y el talon a ~118, brazos que bracean mas fuerte, hombros algo tensos (subidos) y la cabeza
# un poco adelantada.
RUN = dict(
    stance=0.23, mid_stance=0.09, flight=1.0,
    hip=[(0.00, 32), (0.08, 18), (0.18, -4), (0.26, -27), (0.34, -19), (0.46, 8), (0.56, 36), (0.68, 56),
         (0.80, 54), (0.91, 40)],
    hip_pivot=9.0,
    knee=[(0.00, 15), (0.09, 46), (0.19, 23), (0.26, 14), (0.36, 62), (0.48, 110), (0.56, 118), (0.68, 94),
          (0.82, 52), (0.93, 22)],
    ankle=[(0.00, 2), (0.09, 16), (0.19, 3), (0.26, -32), (0.36, -20), (0.56, -5), (0.76, 6), (0.91, 3)],
    toe=32.0, adduct=3.0,
    pelvis_yaw=8.5, pelvis_drop=4.5, pelvis_tilt=8.0, sway=0.009,
    lean=11.5, lean_osc=1.5, dip=2.4, chest_yaw=10.0, head_down=5.0, nod=2.2,
    arm_mean=-5.0, arm_amp=42.0, arm_lag=0.03, elbow=82.0, elbow_amp=16.0, elbow_impact=5.0,
    abduct=9.0, inrot=3.0, protract=6.5, shrug_impact=2.4, wrist=5.0, curl=34.0, thumb=26.0, cross=6.0,
    clav_lift=-2.0,
)


# --------------------------------------------------------------------------- reposo
def idle(rr, T=12.0):
    """de pie, vivo, sin posar (bucle de T s): respiracion (15 por minuto), el peso casi siempre sobre la
    pierna derecha con un cambio a la izquierda y vuelta, la rodilla libre cede y la cadera cae de ese lado,
    el pie libre se recoloca, dos miradas (a la izquierda y abajo a la derecha: los ojos van primero, la
    cabeza llega con un pequeno sobrepaso y el tronco la sigue un poco), un encogimiento de hombro, los
    dedos que se mueven y un vaiven minimo del cuerpo sobre los tobillos."""
    N = int(round(T * FPS))
    t = np.arange(N + 1) / FPS
    c = Ch(N + 1)
    body_defaults(c)
    k = rr.k

    # apoyo: +1 derecha, -1 izquierda (con sobrepaso al cambiar)
    w = curve([(0.0, 0.85), (4.9, 0.85), (5.55, -0.82), (5.8, -0.72), (9.2, -0.72), (9.85, 0.92), (10.2, 0.85),
               (12.0, 0.85)], t, T)
    wa = np.abs(w)
    c['pel_x'] += 0.034 * k * w
    c['pel_y'] += -0.010 * k - 0.010 * k * wa
    c['pel_roll'] += 3.6 * w
    c['tr_roll'] += -1.8 * w
    c['pel_yaw'] += -2.0 * w
    # vaiven sobre los tobillos
    sway = wobble(t, T, [(1.0, 2, 0.1), (0.45, 5, 0.6), (0.25, 9, 0.3)])
    c['pel_z'] += 0.004 * k * sway
    c['lean'] += 0.5 * sway

    # respiracion: inspira en 1,6 s, espira en 2,4 s
    br = curve([(0.0, 0.0), (1.6, 1.0), (4.0, 0.0)], np.mod(t, 4.0), 4.0)
    c['chest_bend'] += -1.6 * br
    c['head_pitch'] += -0.5 * br
    for s in 'LR':
        c['clav_drop.' + s] += -2.0 * br
        c['sh_abd.' + s] += 1.2 * br
    c['pel_y'] += 0.002 * k * br

    # miradas: ojos primero, cabeza despues (sobrepaso), tronco un poco y mas tarde
    eye_y = curve([(0, 0), (2.55, 0), (2.70, 15), (3.15, 4), (4.35, 3), (4.50, -6), (4.95, 0), (8.2, 0), (8.35, -9),
                   (8.8, -2), (9.3, -2), (9.45, 4), (9.9, 0), (12.0, 0)], t, T)
    eye_p = curve([(0, 0), (8.2, 0), (8.35, 9), (8.8, 3), (9.3, 3), (9.45, -1), (9.9, 0), (12, 0)], t, T)
    head_y = curve([(0, 0), (2.65, 0), (3.25, 29), (3.45, 26.5), (4.40, 26), (5.05, -1.5), (5.3, 0), (8.25, 0),
                    (8.85, -15), (9.35, -14), (9.95, 0.8), (10.2, 0), (12, 0)], t, T)
    head_p = curve([(0, 0), (8.25, 0), (8.85, 12), (9.35, 11), (9.95, -0.5), (10.2, 0), (12, 0)], t, T)
    micro = wobble(t, T, [(0.7, 3, 0.2), (0.4, 7, 0.7), (0.25, 13, 0.1)])
    c['eye_yaw'] += eye_y
    c['eye_pitch'] += eye_p
    c['head_yaw'] += head_y + micro
    c['head_pitch'] += head_p + 0.6 * wobble(t, T, [(1.0, 4, 0.5), (0.5, 11, 0.2)])
    c['head_roll'] += -0.8 * w + 0.5 * micro
    late = curve([(0, 0), (2.9, 0), (3.6, 6), (4.6, 6), (5.4, 0), (8.5, 0), (9.1, -3), (9.6, -3), (10.3, 0), (12, 0)], t, T)
    c['tr_yaw'] += late

    # brazos colgando: siguen al cuerpo con retraso (vaiven pasivo); encogimiento del hombro izquierdo
    for s in 'LR':
        c['sh_flex.' + s] += 2.0 + 1.5 * np.roll(sway, int(0.25 * FPS)) + (0.8 if s == 'R' else 0.0)
        c['elbow.' + s] += 2.0 if s == 'R' else 0.0
    shrug = curve([(0, 0), (6.6, 0), (6.95, -4.5), (7.25, -4.0), (7.7, 0.6), (7.9, 0), (12, 0)], t, T)
    c['clav_drop.L'] += shrug
    c['clav_prot.L'] += -0.5 * shrug
    # dedos: la mano derecha se cierra y se abre
    c['curl.R'] += curve([(0, 0), (3.4, 0), (3.6, 14), (3.95, 12), (4.3, 0), (12, 0)], t, T)
    c['thumb.R'] += curve([(0, 0), (3.45, 0), (3.65, 10), (4.35, 0), (12, 0)], t, T)
    c['curl.L'] += curve([(0, 0), (10.6, 0), (10.8, -8), (11.3, 0), (12, 0)], t, T)

    # piernas: rodillas un poco flojas (la que no apoya, mas)
    for s in 'LR':
        c['knee.' + s] += 6.0
        c['hip.' + s] += 2.0
        c['leg_yaw.' + s] -= 12.0   # solo orienta la rodilla (el pie va clavado): la libre cae hacia dentro
    q, p = build(rr, c)

    # pies: el libre se recoloca (el izquierdo dos veces, el derecho una ida y vuelta mientras descansa)
    L0, L1 = stance_ball(rr, 'L', -0.028, -0.035), stance_ball(rr, 'L', -0.040, -0.005)
    R0, R1 = stance_ball(rr, 'R', 0.014, 0.025), stance_ball(rr, 'R', 0.030, -0.010)
    PL = step_arc(t, 1.4, 1.85, L0, L1, 0.025 * k) * (t < 6)[:, None] + step_arc(t, 10.55, 11.0, L1, L0, 0.02 * k) * (t >= 6)[:, None]
    PR = step_arc(t, 6.4, 6.85, R0, R1, 0.02 * k) * (t < 8)[:, None] + step_arc(t, 8.55, 9.0, R1, R0, 0.018 * k) * (t >= 8)[:, None]
    yawL = curve([(0, 10), (1.4, 10), (1.85, 13), (10.55, 13), (11.0, 10), (12, 10)], t, T)
    yawR = curve([(0, 6), (6.4, 6), (6.85, 3), (8.55, 3), (9.0, 6), (12, 6)], t, T)
    # el pie que no carga se apoya algo de puntillas
    pitL = -5.0 * np.clip(w, 0, 1)
    pitR = -4.0 * np.clip(-w, 0, 1)
    plant(rr, q, p, 'L', PL, yawL, pitL)
    plant(rr, q, p, 'R', PR, yawR, pitR)
    return q, p


# --------------------------------------------------------------------------- salto
def standing_feet(rr, q, p, t, wgt=None, pitch=None):
    F = len(t)
    for s, (dx, dz, yw) in (('L', (-0.022, -0.02, 9.0)), ('R', (0.018, 0.015, 6.0))):
        P = np.broadcast_to(stance_ball(rr, s, dx, dz), (F, 3))
        plant(rr, q, p, s, P, yw, 0.0 if pitch is None else pitch[s], wgt)


def keyed(t, spec):
    """dict canal -> lista de puntos (t, valor) -> dict canal -> array"""
    return {ch: curve(keys, t) for ch, keys in spec.items()}


def apply_keys(c, vals, both=()):
    for ch, v in vals.items():
        if ch in both:
            c[ch + '.L'] += v
            c[ch + '.R'] += v
        else:
            c[ch] += v


ARM_BOTH = ('sh_flex', 'sh_abd', 'elbow', 'clav_drop', 'clav_prot', 'curl', 'wrist', 'hip', 'knee', 'ankle')


def jump_prep(rr, dur=0.18):
    """anticipacion del salto parado (hasta el despegue): el centro de gravedad baja y va adelante,
    rodillas y cadera se doblan, los brazos van atras; luego todo se extiende de golpe, los brazos suben
    por delante y los talones se levantan. El ultimo fotograma es el despegue."""
    N = int(round(dur * FPS))
    t = np.arange(N + 1) / FPS
    u = t / dur
    c = Ch(N + 1)
    body_defaults(c)
    k = rr.k
    v = keyed(u, {
        'pel_y': [(0, -0.015 * k), (0.55, -0.13 * k), (0.72, -0.10 * k), (1.0, 0.03 * k)],
        'pel_z': [(0, 0), (0.55, -0.03 * k), (1.0, -0.04 * k)],
        'lean': [(0, 0), (0.55, 24), (0.8, 16), (1.0, 6)],
        'head_pitch': [(0, 0), (0.55, -4), (1.0, -2)],
        'sh_flex': [(0, 0), (0.5, -38), (0.62, -36), (1.0, 62)],
        'sh_abd': [(0, 0), (0.55, 4), (1.0, 10)],
        'elbow': [(0, 0), (0.5, 12), (1.0, 26)],
        'curl': [(0, 0), (0.5, 8), (1.0, 4)],
        'hip': [(0, 2), (0.55, 30), (1.0, 4)],
        'knee': [(0, 6), (0.55, 60), (1.0, 4)],
    })
    apply_keys(c, v, ARM_BOTH)
    q, p = build(rr, c)
    pitch = curve([(0, 0), (0.7, 0), (1.0, -32)], u)
    standing_feet(rr, q, p, t, pitch={'L': pitch, 'R': pitch})
    return q, p


def jump_air(rr, running, dur=0.5):
    """fase aerea (el motor la recorre segun la velocidad vertical: 0 despegue, 0,5 cima, 1 llegando al
    suelo): las piernas se recogen y luego se estiran para recibir el suelo, los brazos buscan el
    equilibrio con pequenos ajustes que no van a la vez (el izquierdo se retrasa)"""
    N = int(round(dur * FPS))
    t = np.arange(N + 1) / FPS
    u = t / dur
    c = Ch(N + 1)
    body_defaults(c)
    if not running:
        v = keyed(u, {
            'lean': [(0, 6), (0.5, 8), (1.0, 11)],
            'head_pitch': [(0, -2), (0.5, 8), (1.0, 10)],
            'hip': [(0, 4), (0.3, 34), (0.55, 30), (0.85, 20), (1.0, 18)],
            'knee': [(0, 4), (0.3, 56), (0.55, 50), (0.85, 24), (1.0, 20)],
            'ankle': [(0, -30), (0.3, -12), (0.6, -2), (1.0, -6)],
            'elbow': [(0, 26), (0.3, 34), (0.6, 24), (1.0, 22)],
        })
        apply_keys(c, v, ARM_BOTH)
        for s, d in (('L', 0.07), ('R', 0.0)):
            c['sh_flex.' + s] += curve([(0, 62), (0.3 + d, 52), (0.6 + d, 30), (1.0, 22)], u)
            c['sh_abd.' + s] += curve([(0, 10), (0.3 + d, 24), (0.62 + d, 42), (0.8 + d, 36), (1.0, 40)], u)
        c['hip.L'] += 4.0
        c['knee.L'] += 6.0
    else:
        # salto corriendo: impulso con la izquierda, la derecha sube delante y es la que recibe el suelo
        v = keyed(u, {
            'lean': [(0, 12), (0.5, 9), (1.0, 10)],
            'head_pitch': [(0, 2), (0.5, 7), (1.0, 9)],
            'hip.L': [(0, -20), (0.45, -2), (0.75, -4), (1.0, -6)],
            'knee.L': [(0, 18), (0.45, 72), (0.75, 66), (1.0, 58)],
            'ankle.L': [(0, -32), (0.4, -10), (1.0, -8)],
            'hip.R': [(0, 54), (0.45, 50), (0.8, 40), (1.0, 34)],
            'knee.R': [(0, 86), (0.45, 64), (0.8, 26), (1.0, 14)],
            'ankle.R': [(0, -6), (0.5, 0), (1.0, 4)],
            'sh_flex.L': [(0, 46), (0.5, 34), (1.0, 26)],
            'sh_flex.R': [(0, -36), (0.5, -20), (1.0, -22)],
            'elbow.L': [(0, 80), (0.5, 60), (1.0, 50)],
            'elbow.R': [(0, 70), (0.5, 52), (1.0, 48)],
            'sh_abd.L': [(0, 10), (0.55, 26), (1.0, 22)],
            'sh_abd.R': [(0, 10), (0.45, 22), (1.0, 24)],
            'tr_yaw': [(0, 8), (0.5, 3), (1.0, -2)],
        })
        apply_keys(c, v)
        for s in 'LR':
            c['curl.' + s] += 12.0
    q, p = build(rr, c)
    return q, p


def landing(rr, heavy=False, dur=None):
    """aterrizaje parado: los talones bajan tras la punta, rodillas, cadera y tronco absorben el golpe
    (lo mas hondo a los 0,1 s), el cuerpo se recupera con un pequeno sobrepaso hacia atras y los brazos
    terminan el movimiento despues (seguimiento). Con 'heavy' (caida alta) la flexion es mucho mayor y
    tarda en levantarse, con un traspie de equilibrio."""
    dur = dur or (1.3 if heavy else 0.75)
    N = int(round(dur * FPS))
    t = np.arange(N + 1) / FPS
    c = Ch(N + 1)
    body_defaults(c)
    k = rr.k
    if not heavy:
        v = keyed(t, {
            'pel_y': [(0, -0.02 * k), (0.10, -0.175 * k), (0.22, -0.10 * k), (0.40, -0.006 * k), (0.52, -0.018 * k),
                      (0.75, -0.02 * k)],
            'pel_z': [(0, 0), (0.12, -0.025 * k), (0.4, 0.004 * k), (0.75, 0)],
            'lean': [(0, 11), (0.11, 27), (0.24, 17), (0.42, -1.5), (0.56, 1.5), (0.75, 0)],
            'head_pitch': [(0, 10), (0.14, 14), (0.3, 6), (0.48, -2), (0.75, 0)],
            'sh_flex': [(0, 22), (0.12, 30), (0.3, 18), (0.46, -7), (0.62, 2), (0.75, 0)],
            'sh_abd': [(0, 40), (0.14, 26), (0.34, 8), (0.55, 0)],
            'elbow': [(0, 22), (0.14, 30), (0.4, 6), (0.75, 0)],
            'curl': [(0, 12), (0.2, 14), (0.75, 0)],
            'hip': [(0, 18), (0.10, 40), (0.4, 2), (0.75, 0)],
            'knee': [(0, 20), (0.10, 62), (0.4, 6), (0.75, 0)],
        })
        pitch = curve([(0, -18), (0.06, 0)], t)
        shift = curve([(0, 0), (0.75, 0)], t)
    else:
        v = keyed(t, {
            'pel_y': [(0, -0.03 * k), (0.14, -0.34 * k), (0.42, -0.31 * k), (0.85, -0.04 * k), (1.05, -0.012 * k),
                      (1.3, -0.02 * k)],
            'pel_z': [(0, 0), (0.15, -0.05 * k), (0.5, -0.04 * k), (1.0, 0.004 * k), (1.3, 0)],
            'lean': [(0, 14), (0.15, 40), (0.45, 34), (0.9, 4), (1.05, -2), (1.3, 0)],
            'head_pitch': [(0, 12), (0.18, 20), (0.5, 12), (0.95, -1), (1.3, 0)],
            'sh_flex': [(0, 30), (0.16, 48), (0.5, 36), (0.95, -6), (1.15, 1), (1.3, 0)],
            'sh_abd': [(0, 45), (0.16, 22), (0.6, 14), (1.0, 0)],
            'elbow': [(0, 25), (0.2, 34), (0.9, 8), (1.3, 0)],
            'curl': [(0, 14), (0.4, 20), (1.3, 0)],
            'hip': [(0, 20), (0.14, 70), (0.5, 60), (0.95, 4), (1.3, 0)],
            'knee': [(0, 25), (0.14, 105), (0.5, 96), (0.95, 8), (1.3, 0)],
        })
        pitch = curve([(0, -20), (0.08, 0)], t)
        shift = curve([(0, 0), (0.55, 0), (0.75, 0.03 * k), (0.95, -0.01 * k), (1.15, 0)], t)
        c['pel_x'] += shift
        c['pel_roll'] += shift / max(k, 1e-3) * 90.0
        c['tr_roll'] += -shift / max(k, 1e-3) * 60.0
    apply_keys(c, v, ARM_BOTH)
    # los brazos no van a la vez: el izquierdo llega un poco mas tarde
    q, p = build(rr, c)
    standing_feet(rr, q, p, t, pitch={'L': pitch, 'R': pitch})
    return q, p


def landing_run(rr, dur=0.45):
    """aterrizaje del salto corriendo: recibe el suelo con la derecha delante, la rodilla absorbe y el
    cuerpo baja; la izquierda ya viene hacia delante para la zancada siguiente (el motor vuelve a la
    carrera en cuanto se sigue corriendo)"""
    N = int(round(dur * FPS))
    t = np.arange(N + 1) / FPS
    c = Ch(N + 1)
    body_defaults(c)
    k = rr.k
    v = keyed(t, {
        'pel_y': [(0, -0.03 * k), (0.11, -0.10 * k), (0.30, -0.04 * k), (0.45, -0.03 * k)],
        'lean': [(0, 10), (0.12, 18), (0.3, 11), (0.45, 9)],
        'head_pitch': [(0, 9), (0.15, 12), (0.45, 5)],
        'hip.L': [(0, -6), (0.2, 10), (0.45, 34)],
        'knee.L': [(0, 58), (0.2, 92), (0.45, 50)],
        'ankle.L': [(0, -8), (0.3, 2), (0.45, 8)],
        'hip.R': [(0, 30), (0.2, 6), (0.45, -20)],
        'knee.R': [(0, 14), (0.2, 30), (0.45, 30)],
        'sh_flex.L': [(0, 26), (0.15, 30), (0.45, -26)],
        'sh_flex.R': [(0, -22), (0.15, -26), (0.45, 30)],
        'elbow.L': [(0, 50), (0.2, 74), (0.45, 84)],
        'elbow.R': [(0, 48), (0.2, 70), (0.45, 84)],
        'sh_abd.L': [(0, 22), (0.3, 4)],
        'sh_abd.R': [(0, 24), (0.3, 4)],
        'curl.L': [(0, 12), (0.45, 22)],
        'curl.R': [(0, 12), (0.45, 22)],
    })
    apply_keys(c, v)
    q, p = build(rr, c)
    # pie derecho clavado delante; con el cuerpo avanzando se queda atras (el motor mueve la raiz)
    P = np.broadcast_to(stance_ball(rr, 'R', 0.01, -0.12), (N + 1, 3)).copy()
    pitch = curve([(0, -8), (0.06, 0), (0.30, 0), (0.45, -30)], t)
    plant(rr, q, p, 'R', P, 5.0, pitch, curve([(0, 1), (0.36, 1), (0.45, 0)], t))
    return q, p


def fall_loop(rr, T=1.2):
    """caida sin haber saltado (borde, pendiente): brazos abiertos que buscan equilibrio dando vueltas
    lentas, piernas que pedalean un poco, la mirada abajo"""
    N = int(round(T * FPS))
    t = np.arange(N + 1) / FPS
    c = Ch(N + 1)
    body_defaults(c)
    ph = 2 * np.pi * t / T
    c['lean'] += 6.0 + 2.0 * np.sin(ph)
    c['head_pitch'] += 14.0
    for s, o in (('L', 0.0), ('R', 0.35 * np.pi)):
        c['sh_abd.' + s] += 52.0 + 14.0 * np.sin(ph + o)
        c['sh_flex.' + s] += 18.0 + 16.0 * np.cos(ph + o)
        c['elbow.' + s] += 16.0 + 8.0 * np.sin(ph + o + 1.0)
        c['curl.' + s] += -6.0
    for s, o in (('L', 0.0), ('R', np.pi)):
        c['hip.' + s] += 22.0 + 12.0 * np.sin(ph + o)
        c['knee.' + s] += 36.0 + 16.0 * np.sin(ph + o + 0.8)
        c['ankle.' + s] += -6.0
    return build(rr, c)


def stop(rr, dur=0.9):
    """frenazo desde el trote o la carrera: el cuerpo se va hacia atras al clavar el pie de delante (la
    rodilla cede), el de atras se adelanta y se junta, los brazos siguen hacia delante por inercia y el
    tronco se pasa un poco hacia delante antes de quedarse quieto"""
    N = int(round(dur * FPS))
    t = np.arange(N + 1) / FPS
    c = Ch(N + 1)
    body_defaults(c)
    k = rr.k
    v = keyed(t, {
        'pel_y': [(0, -0.04 * k), (0.12, -0.075 * k), (0.4, -0.03 * k), (0.62, -0.012 * k), (0.9, -0.02 * k)],
        'pel_z': [(0, -0.02 * k), (0.15, 0.03 * k), (0.42, 0.0), (0.9, 0)],
        'lean': [(0, 6), (0.14, -5), (0.42, 7), (0.62, -0.5), (0.9, 0)],
        'head_pitch': [(0, 4), (0.18, -3), (0.48, 6), (0.7, 0)],
        'sh_flex.L': [(0, -18), (0.2, 14), (0.42, 20), (0.66, -3), (0.9, 0)],
        'sh_flex.R': [(0, 24), (0.22, 26), (0.46, 12), (0.7, -2), (0.9, 0)],
        'elbow.L': [(0, 70), (0.3, 50), (0.7, 2), (0.9, 0)],
        'elbow.R': [(0, 70), (0.3, 54), (0.7, 3), (0.9, 0)],
        'sh_abd.L': [(0, 4), (0.3, 6), (0.9, 0)],
        'sh_abd.R': [(0, 4), (0.3, 6), (0.9, 0)],
        'curl.L': [(0, 20), (0.6, 4), (0.9, 0)],
        'curl.R': [(0, 20), (0.6, 4), (0.9, 0)],
        'tr_yaw': [(0, -5), (0.3, 3), (0.6, 0)],
    })
    apply_keys(c, v)
    for s in 'LR':
        c['hip.' + s] += 4.0
        c['knee.' + s] += 10.0
    q, p = build(rr, c)
    # izquierdo delante clavado; el derecho, atras de puntillas, se adelanta y se junta
    F = N + 1
    PL = np.broadcast_to(stance_ball(rr, 'L', -0.022, -0.02), (F, 3))
    plant(rr, q, p, 'L', PL, 9.0, curve([(0, -6), (0.05, 0)], t))
    PR = step_arc(t, 0.14, 0.44, stance_ball(rr, 'R', 0.01, 0.40), stance_ball(rr, 'R', 0.018, 0.015), 0.07 * k)
    pitR = curve([(0, -28), (0.14, -34), (0.3, -10), (0.44, 0)], t)
    plant(rr, q, p, 'R', PR, curve([(0, 2), (0.44, 6)], t), pitR)
    return q, p


# --------------------------------------------------------------------------- todas
# nombre, generador, bucle, velocidad (m/s), notas para el motor
def all_clips(rr, penetration=None, log=print):
    """[(nombre, q, p, bucle, velocidad)] en el sitio (sin avance)"""
    out = []

    def add(name, qp, loop, speed=0.0):
        q, p = qp[0], qp[1]
        out.append((name, q, p, loop, speed))

    add('idle', idle(rr), True)
    log(f'  idle: {out[-1][1].shape[0] / FPS:.1f} s')
    for g, dur, speed, name in ((WALK, 0.97, 1.7, 'andar'), (JOG, 0.71, 4.2, 'trote'), (RUN, 0.68, 5.9, 'carrera')):
        q, p, v = make_gait(rr, g, dur, speed, name, penetration, log)
        add(name, (q, p), True, v)
    add('salto_prep', jump_prep(rr), False)
    add('salto_aire', jump_air(rr, False), False)
    add('salto_caer', landing(rr), False)
    add('saltoc_aire', jump_air(rr, True), False)
    add('saltoc_caer', landing_run(rr), False)
    add('caer_fuerte', landing(rr, heavy=True), False)
    add('caida', fall_loop(rr), True)
    add('parar', stop(rr), False)
    return out


def with_advance(rig, q, p, speed):
    """anade a las raices el avance lineal (speed m/s hacia -Z)"""
    p = p.copy()
    t = np.arange(q.shape[0]) / FPS
    for r in rig.roots:
        p[:, r, 2] -= t * speed
    return p


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    rig = hzh_rig()
    rr = Roles(rig)
    print('esqueleto propio HZH:', len(rig.names), 'huesos')
    clips = []
    for name, q, p, loop, speed in all_clips(rr):
        clips.append((name, FPS, q, with_advance(rig, q, p, speed), loop, speed))
    out = os.path.join(root, 'assets', 'anim', 'protagonista.hzanim')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    save_hzanim(out, rig, clips)
    print('escrito', out, len(clips), 'clips')


if __name__ == '__main__':
    main()
