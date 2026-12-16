#include "Samurai.h"
#include "SamuraiAnims.h"
#include <algorithm>
#include <cstdlib>

namespace game {

namespace {
// Direccion de la hoja en el espacio local del antebrazo: con el brazo colgando la katana
// apunta hacia delante y abajo (guardia baja); al flexionar el brazo sube hasta chudan.
const vec3 kBladeReady = glm::normalize(vec3(0.05f, 0.55f, -0.85f));   // chudan no kamae
const vec3 kBladeGuard = glm::normalize(vec3(-0.3f, 0.9f, -0.35f));    // hoja vertical cruzada
// Arcos de corte: tres claves (inicio, centro, final) en el marco del personaje
const vec3 kLightR[3] = {glm::normalize(vec3(0.8f, 0.55f, -0.2f)), glm::normalize(vec3(0.0f, 0.12f, -1.0f)),
                         glm::normalize(vec3(-0.85f, -0.3f, -0.45f))};   // kesa-giri derecha -> izquierda
const vec3 kLightL[3] = {glm::normalize(vec3(-0.8f, 0.45f, -0.25f)), glm::normalize(vec3(0.0f, 0.05f, -1.0f)),
                         glm::normalize(vec3(0.85f, -0.2f, -0.45f))};    // gyaku-kesa de vuelta
const vec3 kHeavy[3] = {glm::normalize(vec3(0.0f, 0.8f, 0.6f)), glm::normalize(vec3(0.0f, 0.6f, -0.8f)),
                        glm::normalize(vec3(0.0f, -0.45f, -0.9f))};      // shomen-uchi (de arriba abajo)
vec3 arc(const vec3 k[3], float t) {
    t = glm::clamp(t, 0.0f, 1.0f);
    return t < 0.5f ? glm::normalize(glm::mix(k[0], k[1], t * 2.0f)) : glm::normalize(glm::mix(k[1], k[2], t * 2.0f - 1.0f));
}
constexpr float kBladeStart = 0.17f, kBladeEnd = 1.0f;

const AttackDef kAttacks[2] = {
    /* Ligero */ {0.17f, 0.15f, 0.25f, 22.0f, 170.0f, 0.35f, 14.0f, 95.0f},
    /* Pesado */ {0.45f, 0.17f, 0.40f, 46.0f, 420.0f, 0.90f, 28.0f, 170.0f},
};

float wrapAngle(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}
float approachAngle(float from, float to, float maxStep) {
    float d = wrapAngle(to - from);
    return from + glm::clamp(d, -maxStep, maxStep);
}
} // namespace

const AttackDef& attackDef(AttackKind k) { return kAttacks[int(k)]; }

namespace {
// Capa de postura (katana en guardia media): brazos completos, torso y cabeza a medias para
// que el balanceo del paso siga vivo.
BoneMask stanceMask() {
    BoneMask m = maskArms();
    m[u32(HumanBone::Torso)] = 0.45f;
    m[u32(HumanBone::Head)] = 0.3f;
    return m;
}
float terrainOrRay(Engine& e, const dvec3& p) {
    float g = e.terrain->height(p.x, p.z);
    RayHit hit;
    if (e.physics.raycast(p + dvec3(0, 0.3, 0), vec3(0, -1, 0), 2.5f, hit, ~u64(0x2)) && hit.normal.y > 0.45f)
        g = std::max(g, float(hit.point.y));
    return g;
}
} // namespace

RagdollDesc Samurai::ragdollDesc() const {
    RagdollDesc rd;
    rd.position = m_ctrl.position;
    rd.heading = m_heading;
    rd.useBoneColors = true;
    auto& c = rd.boneColors;
    const Look& L = m_look;
    c[u32(HumanBone::Pelvis)] = L.kimono * vec4(0.6f, 0.6f, 0.6f, 1.0f);  // obi
    c[u32(HumanBone::Torso)] = L.kimono;
    c[u32(HumanBone::Head)] = L.skin;
    c[u32(HumanBone::UpperArmL)] = c[u32(HumanBone::UpperArmR)] = L.sleeves;
    c[u32(HumanBone::ForeArmL)] = c[u32(HumanBone::ForeArmR)] = L.skin;
    c[u32(HumanBone::ThighL)] = c[u32(HumanBone::ThighR)] = L.hakama;
    c[u32(HumanBone::ShinL)] = c[u32(HumanBone::ShinR)] = L.hakama * vec4(0.85f, 0.85f, 0.85f, 1.0f);
    c[u32(HumanBone::FootL)] = c[u32(HumanBone::FootR)] = L.feet;
    return rd;
}

void Samurai::create(Engine& e, const JapanMeshes& meshes, const Desc& d, int group) {
    m_meshes = &meshes;
    m_look = d.look;
    m_body = characterMesh(e.renderer, m_look);
    m_cloth.reset();
    // placeholder privado de Ico para el jugador (HZ_SIN_ICO=1: el personaje propio)
    m_ico = (d.team == Team::Player && !std::getenv("HZ_SIN_ICO")) ? IcoModel::get(e.renderer) : nullptr;
    m_puppet = m_ico ? std::make_shared<IcoPuppet>(m_ico) : nullptr;
    if (m_ico) m_ico->rest(m_icoLocal);
    m_icoValid = m_icoDrive = false;
    m_clothTime = -1.0f;
    m_team = d.team;
    m_name = d.name;
    m_group = group;
    maxHealth = health = d.maxHealth;
    stamina = maxStamina;
    power = d.power;
    m_heading = m_desiredHeading = d.heading;

    m_ctrl = CharacterController{};
    m_ctrl.teleport(dvec3(d.position.x, double(terrainOrRay(e, dvec3(d.position.x, e.terrain->height(d.position.x, d.position.z) + 1.5, d.position.z))), d.position.z));
    m_ctrl.heading = m_heading;
    const SamuraiAnims& A = samuraiAnims();
    m_anim = Animator{};
    m_anim.setLocomotion({&A.idle, &A.walk, &A.run, &A.sprint});
    m_anim.setStance(&A.stance, stanceMask());
    m_anim.update(0.0f);
    solveSkeleton(m_anim.pose(), m_ctrl.position, m_heading, m_bones);
    m_prevBones = m_bones;
    m_mode = BodyMode::Animated;
    m_pushVel = m_dodgeVel = vec2(0.0f);
    m_airborne = false;
    m_moveDir = vec2(0.0f);
    m_ratio = 0.0f;
    m_hasFacing = false;

    m_bladeFromArm = false;
    m_bladeDir = kBladeReady;
    m_created = true;
    m_action = Action::Ready;
    m_actionTime = 0.0f;
    m_prevBlade = blade(e.physics, false);
}

void Samurai::destroy(Engine& e) {
    if (!m_created) return;
    m_ragdoll.destroy(e.physics);
    m_created = false;
}

void Samurai::respawn(Engine& e, const dvec3& pos, float heading) {
    Desc d;
    d.position = pos;
    d.heading = heading;
    d.team = m_team;
    d.look = m_look;
    d.maxHealth = maxHealth;
    d.power = power;
    d.name = m_name;
    const JapanMeshes* meshes = m_meshes;
    destroy(e);
    create(e, *meshes, d, m_group);
}

void Samurai::setMoveRatio(const vec2& dir, float ratio) {
    float l = glm::length(dir);
    if (l > 1e-3f) m_moveDir = dir / l;
    m_ratio = l > 1e-3f ? glm::clamp(ratio, 0.0f, 3.0f) : 0.0f;
}

void Samurai::setMove(const vec2& dir, bool run) {
    float l = std::min(glm::length(dir), 1.0f);
    setMoveRatio(dir, run ? 2.0f : l);
}

namespace {
constexpr float kJumpPrep = 0.18f, kJumpPrepRun = 0.08f;
}

bool Samurai::jump(Engine& e) {
    (void)e;
    if (!m_created || !alive() || m_mode != BodyMode::Animated || !m_ctrl.grounded || stamina < 10.0f) return false;
    if (m_action != Action::Ready && m_action != Action::Guard) return false;
    if (m_jumpPrep > 0.0f) return false;
    // anticipacion: flexion e impulso (el despegue llega en fixedUpdate al acabar)
    m_jumpRun = glm::length(vec2(m_ctrl.velocity.x, m_ctrl.velocity.z)) > 2.0f;
    m_jumpPrep = m_jumpRun ? kJumpPrepRun : kJumpPrep;
    if (!m_ico) m_anim.play(&samuraiAnims().jump, samuraiAnims().full, 0.08f);
    spendStamina(10.0f);
    return true;
}

void Samurai::setAction(Action a) {
    const Action old = m_action;
    m_action = a;
    m_actionTime = 0.0f;
    if (a == Action::Ready && old != Action::Ready && !m_airborne) m_anim.stopAction(0.18f);
}

void Samurai::spendStamina(float amount) {
    stamina = std::max(0.0f, stamina - amount);
    m_staminaDelay = 0.7f;
}

float Samurai::phaseProgress() const {
    const AttackDef& d = attackDef(m_attack);
    switch (m_action) {
    case Action::Windup: return m_actionTime / d.windup;
    case Action::Strike: return m_actionTime / d.strike;
    case Action::Recover: return m_actionTime / d.recover;
    case Action::Stagger: return m_actionTime / std::max(m_staggerDuration, 1e-3f);
    default: return 0.0f;
    }
}

bool Samurai::attack(AttackKind k, float heading) {
    if (!m_created || !alive() || m_mode != BodyMode::Animated || m_airborne || m_ctrl.floating) return false;
    const AttackDef& d = attackDef(k);
    bool can = m_action == Action::Ready || m_action == Action::Guard ||
               (m_action == Action::Recover && m_actionTime > attackDef(m_attack).recover * 0.45f);
    if (!can || stamina < d.stamina * 0.5f) return false;
    m_combo = (k == AttackKind::Light && (m_comboWindow > 0.0f || m_action == Action::Recover)) ? m_combo + 1 : 0;
    m_attack = k;
    m_attackHeading = heading;
    spendStamina(d.stamina);
    setAction(Action::Windup);
    const SamuraiAnims& A = samuraiAnims();
    const AnimClip* clip = k == AttackKind::Heavy ? &A.heavy : ((m_combo % 2) ? &A.lightL : &A.lightR);
    m_anim.play(clip, A.attackMask, 0.05f);
    return true;
}

void Samurai::setGuard(bool on) { m_wantGuard = on && !m_ctrl.floating; }  // nadando no hay guardia

bool Samurai::dodge(Engine& e, const vec2& dir) {
    (void)e;
    if (!m_created || !alive() || m_mode != BodyMode::Animated || !m_ctrl.grounded) return false;
    bool can = m_action == Action::Ready || m_action == Action::Guard ||
               (m_action == Action::Recover && m_actionTime > attackDef(m_attack).recover * 0.3f);
    if (!can || stamina < 18.0f) return false;
    vec2 d = glm::length(dir) > 0.1f ? glm::normalize(dir) : -vec2(forward().x, forward().z);
    m_dodgeVel = d * 7.0f;
    spendStamina(20.0f);
    setAction(Action::Dodge);
    m_anim.play(&samuraiAnims().dodge, samuraiAnims().full, 0.05f);
    return true;
}

bool Samurai::alreadyHit(const void* t) const {
    return std::find(m_hitList.begin(), m_hitList.end(), t) != m_hitList.end();
}

void Samurai::skeleton(const PhysicsWorld& p, bool interp, SkeletonWorld& out) const {
    if (m_mode != BodyMode::Animated && m_ragdoll.alive()) {
        m_ragdoll.readSkeleton(p, out, interp);
        return;
    }
    if (!interp) {
        out = m_bones;
        return;
    }
    const float a = p.alpha();
    for (u32 i = 0; i < kHumanBones; ++i) {
        out[i].position = glm::mix(m_prevBones[i].position, m_bones[i].position, double(a));
        quat q0 = m_prevBones[i].rotation, q1 = m_bones[i].rotation;
        if (glm::dot(q0, q1) < 0.0f) q1 = -q1;
        out[i].rotation = glm::normalize(glm::slerp(q0, q1, a));
    }
}

dvec3 Samurai::position(const PhysicsWorld& p) const {
    if (!m_created) return dvec3(0.0);
    SkeletonWorld s;
    skeleton(p, true, s);
    return s[0].position;
}

dvec3 Samurai::headPosition(const PhysicsWorld& p) const {
    SkeletonWorld s;
    skeleton(p, true, s);
    return boneEndPoint(s, HumanBone::Head);
}

vec3 Samurai::velocity() const {
    if (m_mode != BodyMode::Animated) return m_ragdoll.velocity();
    return m_ctrl.velocity;
}

BoneCapsule Samurai::capsule(const PhysicsWorld& p, HumanBone bone) const {
    if (m_mode != BodyMode::Animated && m_ragdoll.alive()) return m_ragdoll.boneCapsule(p, bone);
    BoneCapsule c;
    boneSegment(m_bones, bone, c.a, c.b, c.radius);
    return c;
}

void Samurai::nudge(const vec2& d) {
    if (m_mode != BodyMode::Animated) return;
    m_ctrl.position += dvec3(d.x, 0.0, d.y);
}

bool Samurai::icoWorld(const PhysicsWorld& p, bool interp, IcoWorld& out) const {
    if (!m_ico || !m_icoValid || !m_icoDrive || m_mode != BodyMode::Animated) return false;
    if (!interp) {
        out = m_icoW;
        return true;
    }
    const float a = p.alpha();
    for (u32 i = 0; i < m_ico->boneCount(); ++i) {
        quat q0 = m_icoPrevW.q[i], q1 = m_icoW.q[i];
        if (glm::dot(q0, q1) < 0.0f) q1 = -q1;
        out.q[i] = glm::normalize(glm::slerp(q0, q1, a));
        out.h[i] = glm::mix(m_icoPrevW.h[i], m_icoW.h[i], double(a));
    }
    return true;
}

dvec3 Samurai::bladeHand(const PhysicsWorld& p, bool interp) const {
    IcoWorld w;
    if (icoWorld(p, interp, w)) return m_ico->handPoint(w);
    SkeletonWorld s;
    skeleton(p, interp, s);
    return boneEndPoint(s, HumanBone::ForeArmR);
}

vec3 Samurai::bladeDirection(const PhysicsWorld& p, bool interp) const {
    if (!m_bladeFromArm) {  // Ico: el palo (aqui la katana) sale del puno y sigue su animacion
        IcoWorld w;
        if (icoWorld(p, interp, w)) return m_ico->stickDirection(w);
    }
    if (m_bladeFromArm) {
        SkeletonWorld s;
        skeleton(p, interp, s);
        return glm::normalize(s[u32(HumanBone::ForeArmR)].rotation * m_bladeArmLocal);
    }
    return glm::angleAxis(m_heading, vec3(0, 1, 0)) * m_bladeDir;
}

void Samurai::updateBlade(float dt) {
    if (m_bladeFromArm) return;
    const vec3* keys = m_attack == AttackKind::Heavy ? kHeavy : ((m_combo % 2) ? kLightL : kLightR);
    vec3 target = kBladeReady;
    float rate = 10.0f;
    switch (m_action) {
    case Action::Guard: target = kBladeGuard; rate = 18.0f; break;
    case Action::Windup: target = keys[0]; rate = m_attack == AttackKind::Heavy ? 9.0f : 22.0f; break;
    case Action::Strike: m_bladeDir = arc(keys, m_actionTime / attackDef(m_attack).strike); return;
    case Action::Recover: rate = 7.0f; break;
    case Action::Stagger: target = glm::normalize(vec3(0.3f, 0.2f, -0.9f)); rate = 6.0f; break;
    default: break;
    }
    if (m_ratio > 2.5f && m_action == Action::Ready) target = glm::normalize(vec3(0.1f, -0.3f, 0.95f));  // esprint: hoja atras
    m_bladeDir = glm::normalize(glm::mix(m_bladeDir, target, 1.0f - std::exp(-dt * rate)));
}

Samurai::Segment Samurai::blade(const PhysicsWorld& p, bool interp) const {
    if (!m_created) return {};
    const dvec3 hand = bladeHand(p, interp);
    vec3 dir = bladeDirection(p, interp);
    return {hand + dvec3(dir * kBladeStart), hand + dvec3(dir * kBladeEnd)};
}

// ---------------------------------------------------------------------------
// Transiciones animacion <-> fisica
// ---------------------------------------------------------------------------
void Samurai::enterRagdoll(Engine& e, const dvec3& point, const vec3& impulse, float drop, float seconds, bool limp) {
    if (m_mode == BodyMode::Animated) {
        // El ragdoll nace exactamente en la pose animada, con la velocidad de cada hueso
        std::array<vec3, kHumanBones> vel;
        for (u32 i = 0; i < kHumanBones; ++i)
            vel[i] = vec3(m_bones[i].position - m_prevBones[i].position) / std::max(m_lastDt, 1e-3f);
        m_ragdoll.createFromSkeleton(e.physics, ragdollDesc(), m_bones, vel, m_group);
        m_ragdoll.setTargetPose(samuraiAnims().hitReact.sample(0.0f).joints);
    }
    m_ragdoll.setHeading(m_heading);
    m_ragdoll.setMove(vec2(0.0f), 0.0f);
    m_ragdoll.balance = !limp;
    m_ragdoll.hit(e.physics, point, impulse, drop);
    if (limp) {
        m_ragdoll.setTargetStrength(0.0f);
        m_ragdoll.setStrength(0.0f);
    }
    m_mode = limp ? BodyMode::Limp : BodyMode::Active;
    m_modeTime = 0.0f;
    m_modeDuration = seconds;
    m_anim.stopAction(0.05f);
}

void Samurai::leaveRagdoll(Engine& e, bool getUp) {
    SkeletonWorld b;
    m_ragdoll.readSkeleton(e.physics, b, false);
    HumanPose pose;
    dvec3 root;
    float heading = m_heading;
    const float ground = terrainOrRay(e, b[0].position);
    poseFromSkeleton(b, ground, pose, root, heading);
    m_ragdoll.destroy(e.physics);
    m_heading = m_desiredHeading = heading;
    m_ctrl.teleport(root);
    m_ctrl.heading = heading;
    m_mode = BodyMode::Animated;
    // La animacion arranca desde la pose en la que quedo el cuerpo y se funde con lo animado
    m_anim.snapshot(pose, getUp ? 0.45f : 0.3f);
    setAction(Action::Stagger);
    if (getUp) {
        m_anim.play(&samuraiAnims().getUp, samuraiAnims().full, 0.01f);
        m_staggerDuration = samuraiAnims().getUp.duration * 0.92f;
    } else {
        m_staggerDuration = 0.3f;
    }
    m_bones = m_prevBones = b;
}

void Samurai::stagger(Engine& e, float seconds, float drop, const vec3& push) {
    if (!alive()) return;
    if (drop >= 0.5f || m_mode != BodyMode::Animated) {
        enterRagdoll(e, m_bones[1].position, push, drop, std::max(seconds, 0.7f), false);
        setAction(Action::Stagger);
        m_staggerDuration = 1e9f;  // termina al volver a la animacion
        return;
    }
    setAction(Action::Stagger);
    m_staggerDuration = seconds;
    m_pushVel += vec2(push.x, push.z) / 65.0f;
    m_anim.play(&samuraiAnims().recoil, samuraiAnims().full, 0.05f, 0.8f / std::max(seconds, 0.3f));
}

void Samurai::knockDown(Engine& e, const vec3& impulse, float seconds) {
    if (!alive() || !m_created) return;
    enterRagdoll(e, m_bones[1].position, impulse, 1.0f, seconds, true);
    setAction(Action::Stagger);
    m_staggerDuration = 1e9f;
}

HitResult Samurai::receiveHit(Engine& e, Samurai& attacker, const dvec3& point, const vec3& dir) {
    HitResult r;
    if (!alive()) return r;
    if (m_action == Action::Dodge && m_actionTime < 0.3f) return r;  // frames de invulnerabilidad
    const AttackDef& def = attackDef(attacker.attackKind());
    const bool heavy = attacker.attackKind() == AttackKind::Heavy;
    vec3 toAttacker = vec3(attacker.feet() - feet());
    toAttacker.y = 0.0f;
    const bool facing = glm::length(toAttacker) > 1e-3f && glm::dot(forward(), glm::normalize(toAttacker)) > 0.2f;

    if (m_action == Action::Guard && facing && m_mode == BodyMode::Animated) {
        if (m_actionTime < 0.22f) {  // parada perfecta: el atacante queda expuesto (tambaleo fisico)
            attacker.stagger(e, 1.1f, 0.75f, -attacker.forward() * 90.0f);
            stamina = std::min(maxStamina, stamina + 10.0f);
            r.type = HitResult::Type::Parried;
            return r;
        }
        spendStamina(def.stamina * 0.9f + 6.0f);
        if (stamina <= 0.0f) {  // guardia rota: el golpe lo desequilibra de verdad
            stagger(e, 0.9f, 0.55f, dir * def.impulse * 0.4f);
            r.type = HitResult::Type::GuardBroken;
            return r;
        }
        m_pushVel += vec2(dir.x, dir.z) * (heavy ? 2.4f : 1.3f);
        m_anim.play(&samuraiAnims().blockHit, samuraiAnims().upper, 0.03f);
        r.type = HitResult::Type::Blocked;
        return r;
    }

    r.damage = def.damage * attacker.power;
    health -= r.damage;
    m_flash = 0.12f;
    if (health <= 0.0f) {
        health = 0.0f;
        // Muerte: ragdoll flacido permanente; la katana pasa a seguir al antebrazo
        m_bladeArmLocal = glm::normalize(glm::inverse(m_bones[u32(HumanBone::ForeArmR)].rotation) * bladeDirection(e.physics, false));
        m_bladeFromArm = true;
        enterRagdoll(e, point, dir * def.impulse * attacker.power * 1.4f, 1.0f, 1e9f, true);
        setAction(Action::Dead);
        deathTime = e.time();
        r.type = HitResult::Type::Killed;
        return r;
    }
    if (heavy || m_mode != BodyMode::Animated) {
        // Golpe fuerte: active ragdoll (el cuerpo encaja el golpe y lucha por no caer)
        enterRagdoll(e, point, dir * def.impulse * attacker.power, def.stagger * 0.7f, 0.9f, false);
        setAction(Action::Stagger);
        m_staggerDuration = 1e9f;
    } else {
        // Golpe ligero: reaccion animada + pequeno empujon
        m_pushVel += vec2(dir.x, dir.z) * 2.2f;
        m_icoHit = vec2(dir.x, dir.z);
        setAction(Action::Stagger);
        m_staggerDuration = 0.42f;
        m_anim.play(&samuraiAnims().flinch, samuraiAnims().full, 0.03f);
    }
    r.type = HitResult::Type::Hit;
    return r;
}

// ---------------------------------------------------------------------------
// Paso fijo
// ---------------------------------------------------------------------------
void Samurai::updateAnimated(Engine& e, float dt) {
    const SamuraiAnims& A = samuraiAnims();
    // Ratio de marcha permitido segun la accion (atacando apenas se avanza)
    float ratio = m_ratio;
    switch (m_action) {
    case Action::Guard: ratio = std::min(ratio, 1.0f); break;
    case Action::Windup: case Action::Strike: case Action::Recover: ratio = std::min(ratio, 0.5f); break;
    case Action::Stagger: case Action::Dodge: case Action::Dead: ratio = 0.0f; break;
    default: break;
    }
    if (m_ctrl.floating) ratio = std::min(ratio, 1.0f);  // nadando: brazada lenta
    const bool moving = ratio > 0.02f;
    const bool strafe = m_hasFacing && moving && !m_ctrl.floating;
    if (strafe) ratio = std::min(ratio, 1.6f);  // con objetivo fijado: paso de combate
    vec2 local(0.0f);
    if (strafe) {
        const vec2 fwd(-std::sin(m_heading), -std::cos(m_heading)), right(std::cos(m_heading), -std::sin(m_heading));
        local = vec2(glm::dot(m_moveDir, right), glm::dot(m_moveDir, fwd));
    }
    m_anim.setMoveRatio(ratio);
    m_anim.setStrafe(strafe, local);
    m_anim.setStanceWeight(!m_drawn ? 0.0f : (m_ratio > 2.5f && m_action == Action::Ready ? 0.25f : 1.0f));
    m_anim.setAltIdle(&A.idleReady, m_drawn ? 1.0f : 0.0f);
    if (m_anim.action() == &A.land && m_anim.actionFinished()) m_anim.stopAction(0.2f);
    if (m_action == Action::Guard && m_anim.action() != &A.guard && m_anim.action() != &A.blockHit)
        m_anim.play(&A.guard, A.upper, 0.08f);
    if (m_anim.action() == &A.blockHit && m_anim.actionFinished()) m_anim.play(&A.guard, A.upper, 0.1f);
    m_anim.update(dt);

    // Velocidad: la de la animacion. Sin objetivo se avanza hacia donde mira el personaje
    // (gira hacia el stick, como en SA); con objetivo, en la direccion pulsada.
    const quat headingQ = glm::angleAxis(m_heading, vec3(0, 1, 0));
    const float speed = m_anim.locomotionSpeed();
    vec2 vel = strafe ? m_moveDir * speed : vec2(-std::sin(m_heading), -std::cos(m_heading)) * speed;
    vec3 rm = headingQ * m_anim.actionRootMotion();
    vel += vec2(rm.x, rm.z);
    if (m_action == Action::Dodge) vel += m_dodgeVel * glm::clamp(1.0f - m_actionTime / 0.45f, 0.0f, 1.0f);
    vel += m_pushVel;
    m_pushVel *= std::exp(-dt * 7.0f);
    // agua: vadeando se avanza peor cuanto mas hondo; nadando, braza lenta
    constexpr float kWadeDepth = 0.24f, kSwimDepth = 1.32f, kSwimExit = 0.06f;
    if (m_ctrl.floating) {
        const float sw = m_ratio > 2.5f ? 1.75f : m_ratio > 0.02f ? 1.15f * std::min(m_ratio, 1.0f) : 0.0f;
        vel = vec2(-std::sin(m_heading), -std::cos(m_heading)) * sw + m_pushVel;
    } else if (m_ctrl.grounded && m_waterDepth > kWadeDepth) {
        vel *= 1.0f - 0.5f * glm::smoothstep(kWadeDepth, 1.25f, m_waterDepth);
    }
    if (!m_ctrl.grounded && !m_ctrl.floating) vel = vec2(m_ctrl.velocity.x, m_ctrl.velocity.z);  // en el aire se conserva la inercia

    m_ctrl.heading = m_heading;
    // nivel del agua: lagos, rios y parajes; si no hay ninguno, el mar (donde el suelo queda por debajo)
    // con su oleaje: flotando se sube y se baja con las columnas de agua de Box3D
    m_waterLevel = e.water.restLevel(m_ctrl.position.x, m_ctrl.position.z);
    if (m_waterLevel > -999.0f) {  // media bajo el cuerpo, sin el temblor fino: un cuerpo no sigue cada rizo
        float o = 0.0f;
        for (int k = 0; k < 6; ++k) {
            const double a = double(k) * 1.0472;
            o += e.water.offset(m_ctrl.position.x + std::cos(a) * 0.9, m_ctrl.position.z + std::sin(a) * 0.9) / 6.0f;
        }
        m_waterBob += (glm::clamp(o, -0.3f, 0.3f) - m_waterBob) * (1.0f - std::exp(-dt * 8.0f));
        m_waterLevel += m_waterBob;
    }
    m_ctrl.floatLevel = m_waterLevel > -999.0f ? m_waterLevel - kSwimDepth : -1e30f;
    m_ctrl.floatExit = kSwimExit;
    const bool wasFloating = m_ctrl.floating;
    const float vyBefore = m_ctrl.verticalSpeed();
    m_ctrl.move(e.physics, *e.terrain, vel, dt);
    m_waterDepth = m_waterLevel > -999.0f ? std::max(0.0f, float(double(m_waterLevel) - m_ctrl.position.y)) : 0.0f;
    if (m_ctrl.floating && !wasFloating) {
        // al agua: una caida acaba aqui sin dano; se envaina y se suelta la guardia
        if (vyBefore < -2.0f) m_splash = -vyBefore;
        m_airborne = false;
        m_jumpPrep = 0.0f;
        m_drawn = false;
        m_wantGuard = false;
        if (m_action == Action::Guard) setAction(Action::Ready);
        if (!m_ico) m_anim.stopAction(0.15f);
    } else if (m_airborne && m_ctrl.grounded && m_waterDepth > kWadeDepth && vyBefore < -2.0f) {
        m_splash = -vyBefore;  // caida en agua somera
    }
    if (m_airborne && m_ctrl.grounded && m_ctrl.verticalSpeed() <= 0.0f && m_actionTime > 0.1f) {
        m_airborne = false;
        if (m_action == Action::Ready || m_action == Action::Guard) m_anim.play(&A.land, A.full, 0.04f);
        else m_anim.stopAction(0.12f);
    }
    if (m_ctrl.position.y < double(e.terrain->height(m_ctrl.position.x, m_ctrl.position.z)) - 2.0)
        m_ctrl.teleport(dvec3(m_ctrl.position.x, e.terrain->height(m_ctrl.position.x, m_ctrl.position.z), m_ctrl.position.z));

    // Inclinacion procedural: el cuerpo se vuelca hacia dentro de la curva (mas cuanto mas rapido) y
    // hacia delante al arrancar, hacia atras al frenar
    HumanPose pose = m_anim.pose();
    {
        float dh = m_heading - m_prevHeadingAnim;
        dh = std::atan2(std::sin(dh), std::cos(dh));
        m_prevHeadingAnim = m_heading;
        const float sp = glm::length(vec2(m_ctrl.velocity.x, m_ctrl.velocity.z));
        const float acc = (sp - m_prevSpeed) / std::max(dt, 1e-3f);
        m_prevSpeed = sp;
        const bool free = m_ctrl.grounded && (m_action == Action::Ready || m_action == Action::Guard);
        const float bankT = free ? glm::clamp(dh / std::max(dt, 1e-3f) * sp * 0.035f, -0.32f, 0.32f) : 0.0f;
        const float leanT = free ? glm::clamp(acc * 0.035f, -0.14f, 0.22f) : 0.0f;
        m_bank += (bankT - m_bank) * (1.0f - std::exp(-dt * 6.0f));
        m_accLean += (leanT - m_accLean) * (1.0f - std::exp(-dt * 5.0f));
        pose.pelvisRotation = glm::angleAxis(m_bank, vec3(0, 0, 1)) * pose.pelvisRotation;
        pose.joints[u32(HumanBone::Torso)] = jointX(-m_accLean) * pose.joints[u32(HumanBone::Torso)];
        pose.joints[u32(HumanBone::Head)] = jointX(m_accLean * 0.5f) * pose.joints[u32(HumanBone::Head)];
    }
    solveSkeleton(pose, m_ctrl.position, m_heading, m_bones);
}

// Placeholder de Ico: sus clips mandan y el esqueleto de juego (golpes, capsulas, katana) se deduce de
// su pose; en lo que Ico no tiene (levantarse del suelo, muerte) Ico sigue al esqueleto de juego
void Samurai::updateIco(float dt) {
    if (!m_ico) return;
    const SamuraiAnims& A = samuraiAnims();
    const AttackDef& def = attackDef(m_attack);
    IcoPuppet::Drive d;
    d.action = int(m_action);
    d.attack = int(m_attack);
    d.combo = m_combo;
    d.windup = def.windup, d.strike = def.strike, d.recover = def.recover;
    d.speed = m_ctrl.grounded || m_ctrl.floating ? glm::length(vec2(m_ctrl.velocity.x, m_ctrl.velocity.z)) : 0.0f;
    d.jumped = m_airborne;
    d.falling = !m_ctrl.grounded && !m_airborne && !m_ctrl.floating;
    d.swim = m_ctrl.floating;
    d.waterDepth = m_waterDepth;
    const bool inAir = d.jumped || d.falling;
    if (inAir && !m_icoPrevAir) m_icoAirTop = m_ctrl.position.y;
    if (inAir) m_icoAirTop = std::max(m_icoAirTop, m_ctrl.position.y);
    if (!inAir && m_icoPrevAir) d.dropHeight = float(m_icoAirTop - m_ctrl.position.y);
    m_icoPrevAir = inAir;
    d.battle = m_drawn;
    d.staggerTime = m_staggerDuration < 100.0f ? m_staggerDuration : 0.5f;
    const AnimClip* ac = m_anim.action();
    d.react = ac == &A.flinch ? 1 : ac == &A.recoil ? 2 : ac == &A.blockHit ? 3 : 0;
    d.humanOnly = m_action == Action::Dead || ac == &A.getUp;
    const vec2 fwd(-std::sin(m_heading), -std::cos(m_heading)), right(std::cos(m_heading), -std::sin(m_heading));
    if (glm::length(m_icoHit) > 1e-3f) {
        const vec2 v = glm::normalize(m_icoHit);
        d.hitLocal = vec2(glm::dot(v, right), glm::dot(v, fwd));
    }
    if (glm::length(m_dodgeVel) > 1e-3f) {
        const vec2 v = glm::normalize(m_dodgeVel);
        d.dodgeLocal = vec2(glm::dot(v, right), glm::dot(v, fwd));
    }
    d.jumpPrep = m_jumpPrep > 0.0f;
    d.prepTime = m_jumpRun ? kJumpPrepRun : kJumpPrep;
    d.vy = m_ctrl.verticalSpeed();
    d.accLean = m_accLean;
    d.bank = m_bank;
    const float hd = m_puppet->update(d, dt, m_icoLocal);
    IcoWorld w;
    m_ico->fk(m_icoLocal, m_ctrl.position, m_heading, w);
    if (hd > 0.001f) {
        IcoWorld wh;
        m_ico->fromHuman(m_bones, m_icoLocal, wh);
        for (u32 i = 0; i < m_ico->boneCount(); ++i) {
            quat q1 = wh.q[i];
            if (glm::dot(w.q[i], q1) < 0.0f) q1 = -q1;
            w.q[i] = glm::normalize(glm::slerp(w.q[i], q1, hd));
            w.h[i] = glm::mix(w.h[i], wh.h[i], double(hd));
        }
    }
    m_icoPrevW = m_icoValid ? m_icoW : w;
    m_icoW = w;
    m_icoValid = true;
    if (hd < 0.999f) m_ico->toHuman(m_icoW, m_bones);
    m_icoDrive = true;
}

void Samurai::fixedUpdate(Engine& e, float dt) {
    if (!m_created) return;
    m_lastDt = dt;
    m_prevBones = m_bones;
    m_actionTime += dt;
    m_comboWindow -= dt;
    m_flash = std::max(0.0f, m_flash - dt);
    m_staminaDelay -= dt;
    const AttackDef& def = attackDef(m_attack);
    if (m_ctrl.floating) {
        m_drawn = false;  // nadando la katana va en la vaina
    } else if (m_action != Action::Ready || m_hasFacing || m_wantGuard) {
        m_drawn = true;
        m_calm = 0.0f;
    } else if ((m_calm += dt) > 5.0f) {
        m_drawn = false;
    }

    switch (m_action) {
    case Action::Ready:
        if (m_wantGuard && stamina > 5.0f && !m_airborne) setAction(Action::Guard);
        break;
    case Action::Guard:
        if (!m_wantGuard) setAction(Action::Ready);
        break;
    case Action::Windup:
        if (m_actionTime >= def.windup) {
            setAction(Action::Strike);
            m_hitList.clear();
        }
        break;
    case Action::Strike:
        if (m_actionTime >= def.strike) setAction(Action::Recover);
        break;
    case Action::Recover:
        if (m_actionTime >= def.recover) {
            setAction(Action::Ready);
            m_comboWindow = 0.35f;
        }
        break;
    case Action::Stagger:
        if (m_mode == BodyMode::Animated && m_actionTime >= m_staggerDuration) setAction(Action::Ready);
        break;
    case Action::Dodge:
        if (m_actionTime >= 0.45f) setAction(Action::Ready);
        break;
    case Action::Dead: break;
    }

    if (alive() && m_staminaDelay <= 0.0f)
        stamina = std::min(maxStamina, stamina + (m_action == Action::Guard ? 10.0f : 30.0f) * dt);

    // Rumbo: fijo durante el golpe, si no hacia el objetivo o hacia donde se pulsa.
    // Giro rapido como los peatones de SA (unos 2 rad/s andando, mas corriendo).
    float target = m_heading;
    float rate = 7.0f + m_ratio * 2.0f;
    if (m_action == Action::Windup || m_action == Action::Strike) {
        target = m_attackHeading;
        rate = 14.0f;
    } else if (m_hasFacing) {
        target = m_desiredHeading;
        rate = 10.0f;
    } else if (m_ratio > 0.02f) {
        target = std::atan2(-m_moveDir.x, -m_moveDir.y);
    }
    if (m_action == Action::Stagger || m_action == Action::Dead || m_action == Action::Dodge || m_mode != BodyMode::Animated)
        rate = 0.0f;
    if (m_airborne) rate *= 0.3f;
    m_heading = approachAngle(m_heading, target, rate * dt);

    if (m_jumpPrep > 0.0f) {
        m_jumpPrep -= dt;
        if (!m_ctrl.grounded || m_mode != BodyMode::Animated || (m_action != Action::Ready && m_action != Action::Guard)) {
            m_jumpPrep = 0.0f;  // interrumpido (golpe, caida...)
        } else if (m_jumpPrep <= 0.0f) {
            m_jumpPrep = 0.0f;
            // v = sqrt(2 g h): ~0,5 m parado, ~0,6 m corriendo (g = 16)
            m_ctrl.jump(m_jumpRun ? 4.4f : 4.0f);
            m_airborne = true;
        }
    }

    if (m_mode == BodyMode::Animated) {
        updateAnimated(e, dt);
        updateIco(dt);
    } else {
        m_icoValid = false;
        m_modeTime += dt;
        m_ragdoll.control(e.physics, dt);
        m_ragdoll.readSkeleton(e.physics, m_bones, false);
        m_ctrl.position = dvec3(m_bones[0].position.x, m_ctrl.position.y, m_bones[0].position.z);
        if (alive() && m_modeTime >= m_modeDuration) {
            if (m_mode == BodyMode::Active) {
                // Si sigue de pie, vuelve a la animacion; si ha caido, se queda flacido y se levanta
                const float pelvisH = float(m_bones[0].position.y) - terrainOrRay(e, m_bones[0].position);
                const vec3 torsoUp = m_bones[u32(HumanBone::Torso)].rotation * vec3(0, 1, 0);
                if (pelvisH > 0.72f && torsoUp.y > 0.75f) {
                    leaveRagdoll(e, false);
                } else {
                    m_mode = BodyMode::Limp;
                    m_ragdoll.balance = false;
                    m_ragdoll.setTargetStrength(0.0f);
                    m_ragdoll.setStrength(0.0f);
                    m_modeTime = 0.0f;
                    m_modeDuration = 1.2f;
                }
            } else if (glm::length(m_ragdoll.velocity()) < 1.5f || m_modeTime > m_modeDuration + 2.0f) {
                leaveRagdoll(e, true);
            }
        }
    }
    updateBlade(dt);
}

void Samurai::stirWater(Engine& e, float dt) {
    for (float& t : m_arcTimer) t -= dt;
    if (!m_created || dt <= 0.0f) return;
    const dvec3 c = m_bones[0].position;
    const float level = e.water.restLevel(c.x, c.z);
    if (level < -999.0f || float(m_ctrl.position.y) > level + 0.6f || e.terrain->height(c.x, c.z) > level) return;
    struct Part {
        HumanBone bone;
        float radius;
    };
    static const Part parts[] = {{HumanBone::Pelvis, 0.19f}, {HumanBone::Torso, 0.22f},   {HumanBone::Head, 0.12f},  {HumanBone::ForeArmL, 0.10f},
                                 {HumanBone::ForeArmR, 0.10f}, {HumanBone::ShinL, 0.10f}, {HumanBone::ShinR, 0.10f}, {HumanBone::FootL, 0.10f},
                                 {HumanBone::FootR, 0.10f}};
    auto vel = [&](HumanBone b) {
        vec3 v = vec3(boneEndPoint(m_bones, b) - boneEndPoint(m_prevBones, b)) / dt;  // la mano, no el codo
        const float l = glm::length(v);
        return l > 9.0f ? v * (l > 40.0f ? 0.0f : 9.0f / l) : v;  // (un salto grande es un teletransporte)
    };
    for (const Part& p : parts) e.water.push(boneEndPoint(m_bones, p.bone), p.radius, vel(p.bone));

    // estelas: abanicos de arcos detras de las manos al nadar, y de las piernas al vadear
    const bool swim = m_ctrl.floating;
    const HumanBone lim[2] = {swim ? HumanBone::ForeArmL : HumanBone::ShinL, swim ? HumanBone::ForeArmR : HumanBone::ShinR};
    const vec2 body(m_ctrl.velocity.x, m_ctrl.velocity.z);
    for (int k = 0; k < 2; ++k) {
        if (m_arcTimer[k] > 0.0f) continue;
        const vec3 v = vel(lim[k]);
        const vec2 vh(v.x, v.z);
        const float s = glm::length(vh);
        const dvec3 p = swim ? boneEndPoint(m_bones, lim[k]) : m_bones[u32(lim[k])].position;
        if (s < (swim ? 0.7f : 0.9f) || m_waterDepth < 0.12f || std::abs(float(p.y) - m_waterLevel) > (swim ? 0.45f : 0.35f)) continue;
        // se abren hacia atras de la marcha y hacia el lado de cada mano
        const vec2 side(std::cos(m_heading), -std::sin(m_heading));
        vec2 dir = glm::length(body) > 0.3f ? -glm::normalize(body) : -vh / s;
        dir = glm::normalize(dir + side * (k == 0 ? -0.75f : 0.75f));
        e.water.strokeArcs(p, dir, glm::clamp(0.55f + s * 0.18f, 0.6f, 1.0f));
        m_arcTimer[k] = swim ? 0.42f : 0.30f;
    }
}

void Samurai::draw(Engine& e, float time) const {
    if (!m_created) return;
    const PhysicsWorld& p = e.physics;
    Renderer& r = e.renderer;
    SkeletonWorld s;
    skeleton(p, true, s);

    // Cuerpo: una sola malla con skinning; mangas y faldones cuelgan con su propia inercia.
    // Mas apagado cuanto menos fuerza le queda (ragdoll).
    const float strength = m_mode == BodyMode::Animated ? 1.0f : m_ragdoll.strength();
    const float dim = glm::mix(0.45f, 1.0f, strength);
    const vec3 emissive = vec3(m_flash / 0.12f) * 3.0f;
    if (m_ico) {  // placeholder privado de Ico
        IcoWorld w;
        if (!icoWorld(p, true, w)) m_ico->fromHuman(s, m_icoLocal, w);
        mat4 bones[kIcoMaxBones];
        const dvec3 origin = s[0].position;
        const float dt = m_clothTime < 0.0f ? 0.0f : glm::clamp(time - m_clothTime, 0.0f, 0.066f);
        m_clothTime = time;
        m_ico->skinMatrices(w, origin, bones, &m_icoCloth, dt);
        r.drawSkinned(m_ico->mesh(), origin, bones, m_ico->skinCount(), vec4(vec3(dim), 0.85f), emissive);
    } else {
        const float dt = m_clothTime < 0.0f ? 0.0f : glm::clamp(time - m_clothTime, 0.0f, 0.066f);
        m_clothTime = time;
        mat4 bones[kCharBones];
        const dvec3 origin = s[0].position;
        m_cloth.update(s, dt, origin, bones);
        r.drawSkinned(m_body, origin, bones, kCharBones, vec4(vec3(dim), 0.85f), emissive);
    }

    // Vaina en la cadera izquierda (por fuera del obi)
    const BoneWorld& pel = s[u32(HumanBone::Pelvis)];
    const quat sayaRot = pel.rotation * glm::rotation(vec3(0, 1, 0), glm::normalize(vec3(0.15f, -0.35f, 1.0f)));
    const dvec3 sayaMouth = pel.position + dvec3(pel.rotation * vec3(-0.20f, 0.0f, -0.02f));
    r.drawMesh(m_meshes->saya, sayaMouth + dvec3(sayaRot * vec3(0, 0.25f, 0)), sayaRot, vec3(1.0f), vec4(1.0f, 1.0f, 1.0f, 0.4f));

    // Katana: en la mano derecha, o envainada (la empunadura asoma por la boca de la vaina)
    if (m_drawn || m_bladeFromArm || !alive()) {
        dvec3 hand = bladeHand(p, true);
        quat bladeRot = glm::rotation(vec3(0, 1, 0), bladeDirection(p, true));
        vec3 glow(0.0f);
        // Telegrafia del golpe pesado enemigo: la hoja brilla en rojo (ventana para la parada)
        if (m_team == Team::Ronin && m_action == Action::Windup && m_attack == AttackKind::Heavy)
            glow = vec3(4.0f, 0.4f, 0.15f) * (0.6f + 0.4f * std::sin(time * 40.0f));
        r.drawMesh(m_meshes->katana, hand, bladeRot, vec3(1.0f), vec4(1.0f, 1.0f, 1.0f, 0.3f), glow);
    } else {
        // la vaina va de -0.15 a +0.65 m de la cadera; la tsuba queda en su boca (hoja algo acortada dentro)
        r.drawMesh(m_meshes->katana, sayaMouth - dvec3(sayaRot * vec3(0, 0.15f + 0.135f * 0.92f, 0)), sayaRot, vec3(1.0f, 0.92f, 1.0f),
                   vec4(1.0f, 1.0f, 1.0f, 0.3f));
    }

    // Cabeza: pelo, coleta, sombrero o cinta
    const BoneWorld& head = s[u32(HumanBone::Head)];
    if (m_look.messyHair) return;  // el pelo va en la malla
    if (!m_look.kasa) r.drawMesh(m_meshes->hair, head.position + dvec3(head.rotation * vec3(0.0f, 0.035f, 0.012f)), head.rotation,
                                 vec3(1.0f), vec4(1.0f, 1.0f, 1.0f, 0.8f));
    if (m_look.topknot && !m_look.kasa)
        r.drawMesh(m_meshes->topknot, head.position + dvec3(head.rotation * vec3(0.0f, 0.12f, 0.03f)), head.rotation, vec3(1.0f),
                   vec4(1.0f, 1.0f, 1.0f, 0.8f));
    if (m_look.hachimaki)
        r.drawMesh(m_meshes->hachimaki, head.position + dvec3(head.rotation * vec3(0.0f, 0.03f, 0.0f)), head.rotation, vec3(1.0f),
                   vec4(1.0f, 1.0f, 1.0f, 0.8f));
    if (m_look.kasa)
        r.drawMesh(m_meshes->kasa, head.position + dvec3(head.rotation * vec3(0.0f, 0.09f, 0.0f)), head.rotation, vec3(1.0f),
                   vec4(1.0f, 1.0f, 1.0f, 0.9f));
}
} // namespace game
