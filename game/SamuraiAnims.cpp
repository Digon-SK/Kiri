#include "SamuraiAnims.h"
#include "Samurai.h"

namespace game {

namespace {
// Descripcion compacta de una pose (radianes / metros). Convenciones en HumanSkeleton.h.
struct P {
    // raiz
    float drop = 0.0f;        // bajar la pelvis (m)
    float pelvisZ = 0.0f;     // adelantar la pelvis (m, + = delante)
    float pitch = 0.0f;       // + = cadera hacia atras
    float yaw = 0.0f;         // giro de cadera (+ = izquierda)
    float roll = 0.0f;
    // tronco
    float torsoF = 0.0f, torsoT = 0.0f, torsoS = 0.0f;
    float headF = 0.0f, headT = 0.0f;
    // brazos: flexion, abduccion (+ = hacia la derecha), giro; antebrazo: flexion
    float urF = 0.0f, urA = 0.0f, urT = 0.0f, frF = 0.0f;
    float ulF = 0.0f, ulA = 0.0f, ulT = 0.0f, flF = 0.0f;
    // piernas por posicion del tobillo respecto a la cadera: adelante (m), elevacion (m), abduccion
    float lFwd = 0.0f, lLift = 0.0f, lAbd = 0.0f;
    float rFwd = 0.0f, rLift = 0.0f, rAbd = 0.0f;
    float lToe = 0.0f, rToe = 0.0f;   // punta del pie extra
};

constexpr float kThigh = 0.42f, kShin = 0.41f, kLegRest = 0.83f;

// IK de dos segmentos en el plano sagital: tobillo a 'fwd' por delante y 'down' por debajo de la cadera
void legIK(float fwd, float down, float& thighFlex, float& kneeBend, float& shinAbs) {
    float D = std::sqrt(fwd * fwd + down * down);
    D = glm::clamp(D, 0.2f, kThigh + kShin - 0.002f);
    float cosKnee = (kThigh * kThigh + kShin * kShin - D * D) / (2.0f * kThigh * kShin);
    kneeBend = kPi - std::acos(glm::clamp(cosKnee, -1.0f, 1.0f));
    float cosA = (kThigh * kThigh + D * D - kShin * kShin) / (2.0f * kThigh * D);
    thighFlex = std::atan2(fwd, down) + std::acos(glm::clamp(cosA, -1.0f, 1.0f));
    shinAbs = thighFlex - kneeBend;
}

HumanPose make(const P& p) {
    HumanPose h;
    h.pelvisOffset = vec3(0.0f, -p.drop, -p.pelvisZ);
    h.pelvisRotation = glm::angleAxis(p.yaw, vec3(0, 1, 0)) * glm::angleAxis(p.pitch, vec3(1, 0, 0)) *
                       glm::angleAxis(p.roll, vec3(0, 0, 1));
    auto& j = h.joints;
    j[u32(HumanBone::Torso)] = jointEuler(p.torsoF, p.torsoS, p.torsoT);
    j[u32(HumanBone::Head)] = jointEuler(p.headF, 0.0f, p.headT);
    j[u32(HumanBone::UpperArmR)] = jointEuler(p.urF, p.urA, p.urT);
    j[u32(HumanBone::ForeArmR)] = jointX(p.frF);
    j[u32(HumanBone::UpperArmL)] = jointEuler(p.ulF, p.ulA, p.ulT);
    j[u32(HumanBone::ForeArmL)] = jointX(p.flF);
    // Piernas: la cadera esta a kLegRest del tobillo en reposo; bajar la pelvis acerca el tobillo
    auto leg = [&](HumanBone thigh, HumanBone shin, HumanBone foot, float fwd, float lift, float abd, float toe) {
        float down = kLegRest - p.drop - lift;
        float tf, kb, sa;
        legIK(fwd, down, tf, kb, sa);
        j[u32(thigh)] = jointEuler(tf - p.pitch, abd);
        j[u32(shin)] = jointX(-kb);
        j[u32(foot)] = jointX(-sa + toe);  // pie plano respecto al suelo
    };
    leg(HumanBone::ThighL, HumanBone::ShinL, HumanBone::FootL, p.lFwd - p.pelvisZ, p.lLift, p.lAbd, p.lToe);
    leg(HumanBone::ThighR, HumanBone::ShinR, HumanBone::FootR, p.rFwd - p.pelvisZ, p.rLift, p.rAbd, p.rToe);
    return h;
}

// Ciclo de locomocion generado: apoyo/vuelo con IK, rebote de cadera, giro de hombros, brazos
// Estilo: el de un chico ligero, no el de un guerrero pesado. Al correr el tronco se vuelca hacia
// delante y la cabeza va por delante del cuerpo; los brazos, doblados y sueltos, se abren y bombean
// cruzando un poco por delante; el cuerpo se mece de lado a lado y rebota en cada zancada.
struct CycleDesc {
    float duration, speed, stance;  // stance = fraccion del ciclo con el pie en el suelo
    float lift, bob, drop, lean, armSwing, forearm, twist;
    float armOut = 0.08f;   // brazos abiertos (las mangas no rozan el cuerpo)
    float headComp = 0.6f;  // cuanto compensa la cabeza la inclinacion (menos = la cabeza va delante)
    float pump = 0.0f;      // el codo se cierra al ir el brazo adelante
    float sway = 0.0f;      // balanceo lateral de la cadera
};
AnimClip makeCycle(const char* name, const CycleDesc& c) {
    AnimClip clip;
    clip.name = name;
    clip.duration = c.duration;
    clip.loop = true;
    clip.ease = AnimClip::Ease::Linear;
    clip.rootSpeed = c.speed;
    // amplitud del paso: lo que avanza el cuerpo durante el apoyo (con limite de alcance de la pierna)
    const float A = std::min(0.5f * c.speed * c.duration * c.stance, 0.42f);
    const int N = 16;
    for (int k = 0; k < N; ++k) {
        float t = float(k) / float(N);
        auto foot = [&](float ph, float& fwd, float& lift) {
            ph -= std::floor(ph);
            if (ph < c.stance) {  // apoyo: el pie retrocede de +A a -A respecto a la cadera
                float u = ph / c.stance;
                fwd = glm::mix(A, -A, u);
                lift = 0.0f;
            } else {  // vuelo: vuelve adelante levantandose
                float u = (ph - c.stance) / (1.0f - c.stance);
                fwd = glm::mix(-A, A, u * u * (3.0f - 2.0f * u));
                lift = c.lift * std::sin(u * kPi);
            }
        };
        P p;
        foot(t, p.lFwd, p.lLift);
        foot(t + 0.5f, p.rFwd, p.rLift);
        float s = std::sin(t * 2.0f * kPi);
        p.drop = c.drop + c.bob * (0.5f + 0.5f * std::cos(t * 4.0f * kPi));  // mas bajo al apoyar
        p.torsoF = -c.lean;
        p.yaw = c.twist * s;
        p.torsoT = -c.twist * 1.6f * s;  // los hombros contrarrestan la cadera
        p.headF = c.lean * c.headComp;
        p.roll = c.sway * s;
        p.torsoS = -c.sway * 0.8f * s;
        p.urF = c.armSwing * s + 0.05f;
        p.ulF = -c.armSwing * s + 0.05f;
        p.urA = c.armOut * (1.0f - 0.55f * std::max(s, 0.0f));
        p.ulA = -c.armOut * (1.0f - 0.55f * std::max(-s, 0.0f));
        p.frF = c.forearm + c.pump * std::max(s, 0.0f);
        p.flF = c.forearm + c.pump * std::max(-s, 0.0f);
        p.lAbd = -0.03f;
        p.rAbd = 0.03f;
        clip.key(t * c.duration, make(p));
    }
    return clip;
}

AnimClip loopOf(const char* name, std::initializer_list<std::pair<float, P>> keys, float duration) {
    AnimClip c;
    c.name = name;
    c.duration = duration;
    c.loop = true;
    for (auto& k : keys) c.key(k.first, make(k.second));
    return c;
}
AnimClip clipOf(const char* name, std::initializer_list<std::pair<float, P>> keys) {
    AnimClip c;
    c.name = name;
    c.loop = false;
    for (auto& k : keys) c.key(k.first, make(k.second));
    c.duration = c.keys.empty() ? 0.0f : c.keys.back().time;
    return c;
}

// De pie, relajado: peso repartido, brazos sueltos colgando dentro de las mangas
P relaxed() {
    P p;
    p.drop = 0.015f;
    p.lFwd = 0.03f;
    p.rFwd = -0.02f;
    p.lAbd = -0.04f;
    p.rAbd = 0.04f;
    p.urF = 0.06f; p.urA = 0.10f; p.frF = 0.18f;
    p.ulF = 0.06f; p.ulA = -0.10f; p.flF = 0.18f;
    p.headF = -0.05f;
    return p;
}

// Posturas base del kenjutsu
P readyBody() {  // chudan no kamae: pie izquierdo atras, rodillas flexionadas, katana al centro
    P p;
    p.drop = 0.07f;
    p.lFwd = -0.12f;
    p.rFwd = 0.16f;
    p.lAbd = -0.06f;
    p.rAbd = 0.04f;
    p.yaw = 0.12f;
    p.torsoT = -0.12f;
    p.urF = 0.70f; p.urA = 0.10f; p.frF = 0.45f;
    p.ulF = 0.80f; p.ulA = 0.55f; p.flF = 0.55f;
    return p;
}
P withArms(P p, float tF, float tT, float urF, float urA, float frF, float ulF, float ulA, float flF) {
    p.torsoF = tF; p.torsoT = tT;
    p.urF = urF; p.urA = urA; p.frF = frF;
    p.ulF = ulF; p.ulA = ulA; p.flF = flF;
    return p;
}

SamuraiAnims build() {
    SamuraiAnims a;
    a.upper = maskUpperBody();
    a.full = maskFullBody();
    a.attackMask = maskFullBody();
    for (HumanBone b : {HumanBone::ThighL, HumanBone::ShinL, HumanBone::FootL, HumanBone::ThighR, HumanBone::ShinR,
                        HumanBone::FootR, HumanBone::Pelvis})
        a.attackMask[u32(b)] = 0.75f;  // las piernas acompanan el golpe sin anular del todo el paso

    // --- Locomocion (velocidades = las del control de SA ajustado: 1.7 / 4.2 / 5.9 m/s)
    //                         dur   vel   apoyo lift  bob     drop  lean  brazos antebr giro   abrir cabeza codo  vaiven
    a.walk = makeCycle("walk", {1.00f, 1.7f, 0.60f, 0.09f, 0.022f, 0.02f, 0.05f, 0.42f, 0.22f, 0.12f, 0.12f, 0.5f, 0.15f, 0.03f});
    a.run = makeCycle("run", {0.64f, 4.2f, 0.36f, 0.26f, 0.065f, 0.07f, 0.30f, 0.80f, 1.05f, 0.18f, 0.28f, 0.45f, 0.35f, 0.06f});
    a.sprint = makeCycle("sprint", {0.54f, 5.9f, 0.32f, 0.32f, 0.07f, 0.09f, 0.42f, 1.05f, 1.30f, 0.22f, 0.32f, 0.5f, 0.40f, 0.05f});
    {
        // Relajado: respira, carga el peso en una pierna, mira a un lado y a otro
        P b = relaxed();
        P l = b;  // peso a la derecha, mira a la izquierda
        l.roll = 0.05f;
        l.torsoS = -0.05f;
        l.lFwd = 0.07f;
        l.lLift = 0.02f;
        l.lAbd = -0.08f;
        l.rAbd = 0.01f;
        l.headT = 0.38f;
        l.torsoT = 0.06f;
        l.drop = 0.024f;
        P d = b;  // mira al suelo, toma aire
        d.headF = -0.16f;
        d.drop = 0.010f;
        d.urF = 0.03f; d.ulF = 0.03f;
        P r = b;  // mira a la derecha
        r.headT = -0.42f;
        r.torsoT = -0.08f;
        r.roll = -0.03f;
        r.rFwd = 0.04f;
        r.lFwd = -0.01f;
        r.drop = 0.022f;
        a.idle = loopOf("idle", {{0.0f, b}, {1.7f, l}, {2.6f, l}, {3.6f, d}, {5.0f, r}, {5.9f, r}}, 7.2f);
        P i0 = readyBody(), i1 = readyBody();
        i1.drop += 0.012f;
        i1.torsoF = -0.03f;
        i1.headF = 0.04f;
        a.idleReady = loopOf("idleReady", {{0.0f, i0}, {1.6f, i1}}, 3.2f);
    }

    // --- Postura con katana (tren superior) y guardia
    {
        P s = readyBody();
        a.stance = loopOf("stance", {{0.0f, s}}, 1.0f);
        P g = withArms(readyBody(), 0.05f, 0.0f, 1.00f, -0.55f, 0.90f, 1.00f, 0.75f, 0.80f);
        g.drop = 0.12f;
        g.headF = 0.08f;
        a.guard = loopOf("guard", {{0.0f, g}}, 1.0f);
        P gh = g;
        gh.torsoF = 0.22f;
        gh.urF = 1.25f;
        gh.ulF = 1.25f;
        gh.headF = 0.2f;
        a.blockHit = clipOf("blockHit", {{0.0f, g}, {0.08f, gh}, {0.3f, g}});
    }

    // --- Ataques: claves en 0, fin del amago, fin del golpe y fin de la recuperacion
    // El golpe no se para en seco: el cuerpo sigue girando tras el corte (seguimiento) y vuelve
    auto attack = [&](const char* name, AttackKind k, const P& wind, const P& strike, const P& follow) {
        const AttackDef& d = attackDef(k);
        P r = readyBody();
        AnimClip c = clipOf(name, {{0.0f, r}, {d.windup, wind}, {d.windup + d.strike, strike},
                                   {d.windup + d.strike + d.recover * 0.4f, follow}, {d.windup + d.strike + d.recover, r}});
        // estocada: la raiz avanza durante el golpe (la animacion lleva al personaje a distancia)
        float lunge = k == AttackKind::Heavy ? 3.2f : 2.4f;
        c.rootMotion = {{0.0f, vec3(0.0f)},
                        {d.windup * 0.8f, vec3(0.0f)},
                        {d.windup, vec3(0.0f, 0.0f, -lunge)},
                        {d.windup + d.strike, vec3(0.0f, 0.0f, -lunge * 0.4f)},
                        {d.windup + d.strike + d.recover * 0.5f, vec3(0.0f)}};
        return c;
    };
    {
        // Tajo amplio a una mano: el brazo izquierdo se suelta y equilibra
        P w = withArms(readyBody(), 0.05f, -0.60f, 1.30f, 1.15f, 0.70f, 0.35f, -0.50f, 0.40f);
        w.drop = 0.10f;
        w.yaw = 0.35f;
        w.headT = 0.2f;
        P s = withArms(readyBody(), -0.25f, 0.70f, 1.20f, -0.90f, 0.10f, -0.35f, -0.60f, 0.30f);
        s.drop = 0.16f;
        s.rFwd = 0.38f;
        s.lFwd = -0.30f;
        s.yaw = -0.25f;
        s.pelvisZ = 0.06f;
        P f = withArms(s, -0.32f, 0.85f, 0.80f, -1.10f, 0.25f, -0.40f, -0.70f, 0.35f);
        f.drop = 0.18f;
        f.headT = -0.15f;
        a.lightR = attack("lightR", AttackKind::Light, w, s, f);
    }
    {
        // Reves: el brazo cruza por delante y barre hacia fuera
        P w = withArms(readyBody(), 0.05f, 0.60f, 1.25f, -0.95f, 0.60f, 0.40f, -0.60f, 0.40f);
        w.drop = 0.10f;
        w.yaw = -0.25f;
        w.headT = -0.2f;
        P s = withArms(readyBody(), -0.22f, -0.70f, 1.10f, 1.05f, 0.10f, -0.25f, -0.70f, 0.30f);
        s.drop = 0.16f;
        s.rFwd = 0.36f;
        s.lFwd = -0.30f;
        s.yaw = 0.3f;
        s.pelvisZ = 0.06f;
        P f = withArms(s, -0.28f, -0.85f, 0.85f, 1.25f, 0.25f, -0.30f, -0.75f, 0.35f);
        f.drop = 0.18f;
        f.headT = 0.15f;
        a.lightL = attack("lightL", AttackKind::Light, w, s, f);
    }
    {
        P w = withArms(readyBody(), 0.18f, -0.10f, 2.60f, 0.15f, 0.90f, 2.40f, 0.50f, 0.80f);
        w.drop = 0.04f;
        w.headF = -0.1f;
        P s = withArms(readyBody(), -0.45f, 0.05f, 1.00f, 0.00f, 0.25f, 1.00f, 0.45f, 0.30f);
        s.drop = 0.22f;
        s.rFwd = 0.45f;
        s.lFwd = -0.38f;
        s.pelvisZ = 0.1f;
        s.headF = 0.25f;
        P f = withArms(s, -0.58f, 0.05f, 0.65f, 0.00f, 0.20f, 0.70f, 0.40f, 0.25f);
        f.drop = 0.26f;
        f.headF = 0.32f;
        a.heavy = attack("heavy", AttackKind::Heavy, w, s, f);
    }

    // --- Esquiva (salto corto agachado), salto, reacciones y levantarse
    {
        P c0 = readyBody();
        c0.drop = 0.2f;
        c0.torsoF = -0.25f;
        P air = readyBody();
        air.drop = 0.05f;
        air.lLift = 0.18f;
        air.rLift = 0.12f;
        air.torsoF = -0.15f;
        a.dodge = clipOf("dodge", {{0.0f, readyBody()}, {0.08f, c0}, {0.22f, air}, {0.36f, c0}, {0.5f, readyBody()}});
    }
    {
        // Salto: impulso con los brazos arriba, recoge las piernas y abre los brazos para caer
        P c0 = relaxed();
        c0.drop = 0.10f;
        c0.torsoF = -0.18f;
        c0.urF = -0.45f; c0.ulF = -0.45f;
        P up = relaxed();
        up.drop = -0.02f;
        up.torsoF = -0.08f;
        up.headF = 0.12f;
        up.urF = 1.70f; up.urA = 0.30f; up.frF = 0.40f;
        up.ulF = 1.70f; up.ulA = -0.30f; up.flF = 0.40f;
        up.lFwd = -0.18f; up.lLift = 0.12f;
        up.rFwd = 0.05f; up.rLift = 0.04f;
        P tuck = relaxed();
        tuck.torsoF = -0.12f;
        tuck.lLift = 0.38f; tuck.lFwd = 0.12f;
        tuck.rLift = 0.30f; tuck.rFwd = 0.02f;
        tuck.urF = 0.90f; tuck.urA = 0.65f; tuck.frF = 0.55f;
        tuck.ulF = 0.90f; tuck.ulA = -0.65f; tuck.flF = 0.55f;
        P fall = relaxed();
        fall.torsoF = -0.05f;
        fall.headF = -0.12f;
        fall.lLift = 0.16f; fall.lFwd = 0.08f;
        fall.rLift = 0.10f; fall.rFwd = -0.04f;
        fall.urF = 0.55f; fall.urA = 0.95f; fall.frF = 0.30f;
        fall.ulF = 0.55f; fall.ulA = -0.95f; fall.flF = 0.30f;
        a.jump = clipOf("jump", {{0.0f, c0}, {0.07f, up}, {0.30f, tuck}, {0.55f, fall}, {1.4f, fall}});
        P l0 = relaxed();
        l0.drop = 0.20f;
        l0.torsoF = -0.28f;
        l0.headF = 0.10f;
        l0.lFwd = 0.10f;
        l0.rFwd = -0.06f;
        l0.urF = 0.40f; l0.urA = 0.45f; l0.frF = 0.4f;
        l0.ulF = 0.40f; l0.ulA = -0.45f; l0.flF = 0.4f;
        P l1 = relaxed();
        l1.drop = 0.06f;
        l1.torsoF = -0.08f;
        a.land = clipOf("land", {{0.0f, fall}, {0.06f, l0}, {0.2f, l0}, {0.42f, l1}});
    }
    {
        P f = readyBody();
        f.torsoF = 0.3f;
        f.torsoT = 0.25f;
        f.headF = 0.35f;
        f.urF = 0.4f; f.urA = 0.5f;
        f.ulF = 0.5f; f.ulA = -0.4f;
        f.drop = 0.1f;
        a.flinch = clipOf("flinch", {{0.0f, readyBody()}, {0.07f, f}, {0.4f, readyBody()}});
        P r = f;
        r.torsoF = 0.45f;
        r.urF = 2.0f; r.urA = 0.6f; r.frF = 0.3f;
        r.ulF = 1.6f; r.ulA = -0.5f;
        r.lFwd = -0.3f;
        r.rFwd = 0.05f;
        a.recoil = clipOf("recoil", {{0.0f, readyBody()}, {0.1f, r}, {0.45f, r}, {0.8f, readyBody()}});
        P hr = f;
        hr.torsoF = 0.35f;
        hr.drop = 0.15f;
        a.hitReact = loopOf("hitReact", {{0.0f, hr}}, 1.0f);
    }
    {
        // de rodillas -> media altura -> en guardia
        P k = readyBody();
        k.drop = 0.42f;
        k.lFwd = 0.28f;
        k.rFwd = -0.45f;
        k.rLift = 0.0f;
        k.torsoF = -0.35f;
        k.headF = 0.2f;
        k.urF = 0.3f; k.ulF = 0.4f;
        P m = readyBody();
        m.drop = 0.2f;
        m.torsoF = -0.2f;
        a.getUp = clipOf("getUp", {{0.0f, k}, {0.45f, k}, {0.95f, m}, {1.3f, readyBody()}});
    }
    return a;
}
} // namespace

const SamuraiAnims& samuraiAnims() {
    static const SamuraiAnims anims = build();
    return anims;
}
} // namespace game
