#pragma once
#include "CharacterModel.h"
#include "IcoPlaceholder.h"
#include <memory>
#include "JapanAssets.h"

namespace game {

enum class Team { Player, Ronin };
enum class Action { Ready, Windup, Strike, Recover, Guard, Stagger, Dodge, Dead };
enum class AttackKind { Light, Heavy };

struct AttackDef {
    float windup, strike, recover;  // segundos por fase
    float damage, impulse, stagger, stamina;
    float lunge;                    // impulso hacia delante al golpear
};
const AttackDef& attackDef(AttackKind k);

// Vestimenta (colores por hueso) y accesorios
struct Look {
    vec4 kimono{0.16f, 0.20f, 0.42f, 0.85f};
    vec4 sleeves{0.85f, 0.83f, 0.78f, 0.85f};
    vec4 hakama{0.14f, 0.13f, 0.15f, 0.9f};
    vec4 skin{0.86f, 0.68f, 0.52f, 0.6f};
    vec4 feet{0.9f, 0.88f, 0.84f, 0.8f};
    vec4 obi{0.10f, 0.08f, 0.10f, 0.8f};
    bool kasa = false;       // sombrero de paja (ronin)
    bool topknot = true;     // chonmage
    bool hachimaki = false;  // cinta en la frente
    vec3 inner{0.80f, 0.78f, 0.74f};  // cuello del kimono interior
    vec3 hair{0.03f, 0.027f, 0.03f};
    bool messyHair = false;  // pelo revuelto en la malla (sin coleta ni sombrero)
    bool geta = false;       // geta de madera (si no, waraji de paja)
};

struct HitResult {
    enum class Type { None, Hit, Blocked, Parried, GuardBroken, Killed } type = Type::None;
    float damage = 0.0f;
};

// Cuerpo del personaje en cada momento (como los peatones de GTA SA):
//   Animated: animacion + controlador cinematico (lo normal: andar, correr, atacar...)
//   Active:   active ragdoll tras un golpe fuerte; los musculos persiguen la pose animada
//   Limp:     ragdoll flacido (muerte, o derribado antes de levantarse)
enum class BodyMode { Animated, Active, Limp };

// Guerrero: animacion por capas + katana + maquina de estados de combate. La fisica del
// cuerpo solo entra en los golpes fuertes y la muerte. Lo usan el jugador y la IA por igual.
class Samurai {
public:
    struct Desc {
        dvec3 position{0.0};
        float heading = 0.0f;
        Team team = Team::Ronin;
        Look look;
        float maxHealth = 100.0f;
        float power = 1.0f;         // multiplicador de dano
        std::string name;
    };
    void create(Engine& e, const JapanMeshes& meshes, const Desc& d, int group);
    void destroy(Engine& e);
    void respawn(Engine& e, const dvec3& pos, float heading);

    // --- Ordenes (jugador o IA), se aplican en el siguiente paso fijo
    // ratio de movimiento al estilo SA: 0 quieto, 1 andar, 2 trotar, 3 esprintar
    void setMoveRatio(const vec2& dirXZ, float ratio);
    void setMove(const vec2& dirXZ, bool run);  // atajo para la IA (longitud < 1 = paso lento)
    bool jump(Engine& e);
    void setFacing(float heading) { m_desiredHeading = heading; m_hasFacing = true; }
    void clearFacing() { m_hasFacing = false; }
    bool attack(AttackKind k, float heading);
    void setGuard(bool on);
    bool dodge(Engine& e, const vec2& dirXZ);

    void fixedUpdate(Engine& e, float dt);
    void draw(Engine& e, float time) const;

    // --- Combate
    struct Segment {
        dvec3 a, b;
    };
    Segment blade(const PhysicsWorld& p, bool interpolated) const;   // de la habaki a la punta
    Segment prevBlade() const { return m_prevBlade; }
    void storeBlade(const PhysicsWorld& p) { m_prevBlade = blade(p, false); }
    bool striking() const { return m_action == Action::Strike; }
    AttackKind attackKind() const { return m_attack; }
    bool alreadyHit(const void* t) const;
    void markHit(const void* t) { m_hitList.push_back(t); }
    HitResult receiveHit(Engine& e, Samurai& attacker, const dvec3& point, const vec3& dir);
    // Tambaleo: con 'strengthDrop' >= 0.5 el cuerpo pasa a active ragdoll; si no, animacion de retroceso
    void stagger(Engine& e, float seconds, float strengthDrop, const vec3& push);
    void knockDown(Engine& e, const vec3& impulse, float seconds);   // derribo (ragdoll flacido y levantarse)
    BoneCapsule capsule(const PhysicsWorld& p, HumanBone bone) const;  // para las pruebas de impacto
    void nudge(const vec2& d);   // separacion entre personajes

    // --- Estado
    dvec3 position(const PhysicsWorld& p) const;       // centro de la pelvis (interpolado)
    dvec3 feet() const { return m_ctrl.position; }
    dvec3 headPosition(const PhysicsWorld& p) const;
    float heading() const { return m_heading; }
    vec3 forward() const { return vec3(-std::sin(m_heading), 0.0f, -std::cos(m_heading)); }
    vec3 velocity() const;
    bool alive() const { return m_action != Action::Dead; }
    bool created() const { return m_created; }
    Action action() const { return m_action; }
    BodyMode bodyMode() const { return m_mode; }
    bool grounded() const { return m_ctrl.grounded; }
    // --- Agua: a partir de ~0,24 m se mete en el agua (ondas, salpicaduras, va mas lento);
    // a partir de 1,32 m no hace pie y nada; sale por debajo de 1,26 m
    bool swimming() const { return m_ctrl.floating; }
    float waterDepth() const { return m_waterDepth; }   // profundidad del agua en los pies (0 = seco)
    float waterLevel() const { return m_waterLevel; }
    // Empuja las columnas de agua con las partes del cuerpo metidas en ella (paso fijo, tras fixedUpdate)
    void stirWater(Engine& e, float dt);
    float takeSplash() { const float s = m_splash; m_splash = 0.0f; return s; }  // caida al agua (m/s), una vez
    float actionTime() const { return m_actionTime; }
    float phaseProgress() const;
    bool guarding() const { return m_action == Action::Guard; }
    Team team() const { return m_team; }
    const std::string& name() const { return m_name; }
    float health = 100.0f, maxHealth = 100.0f;
    float stamina = 100.0f, maxStamina = 100.0f;
    float power = 1.0f;
    float deathTime = 0.0f;

    vec3 bladeDirection(const PhysicsWorld& p, bool interpolated) const;  // unitaria, mundo
    void spendStamina(float amount);  // tambien la usa el esprint del jugador

private:
    void setAction(Action a);
    void updateBlade(float dt);
    void skeleton(const PhysicsWorld& p, bool interpolated, SkeletonWorld& out) const;
    void enterRagdoll(Engine& e, const dvec3& point, const vec3& impulse, float strengthDrop, float seconds, bool limp);
    void leaveRagdoll(Engine& e, bool getUp);
    void updateAnimated(Engine& e, float dt);
    void updateIco(float dt);
    bool icoWorld(const PhysicsWorld& p, bool interpolated, IcoWorld& out) const;  // true si manda Ico
    dvec3 bladeHand(const PhysicsWorld& p, bool interpolated) const;
    RagdollDesc ragdollDesc() const;

    const JapanMeshes* m_meshes = nullptr;
    Look m_look;
    MeshId m_body{};                  // malla unica con skinning (CharacterModel)
    mutable CharacterCloth m_cloth;   // mangas y faldones (se simulan al dibujar)
    mutable float m_clothTime = -1.0f;
    mutable IcoCloth m_icoCloth;      // faldones de la tunica del placeholder de Ico
    Team m_team = Team::Ronin;
    std::string m_name;
    int m_group = 0;
    bool m_created = false;

    // Cuerpo
    CharacterController m_ctrl;
    Animator m_anim;
    ActiveRagdoll m_ragdoll;
    BodyMode m_mode = BodyMode::Animated;
    float m_modeTime = 0.0f, m_modeDuration = 0.0f;
    SkeletonWorld m_bones{}, m_prevBones{};  // pose resuelta en el paso fijo actual y el anterior
    float m_lastDt = 1.0f / 60.0f;
    vec2 m_pushVel{0.0f};     // empujon de un golpe (decae)
    vec2 m_dodgeVel{0.0f};
    bool m_airborne = false;
    float m_waterDepth = 0.0f, m_waterLevel = -1000.0f;
    float m_waterBob = 0.0f;             // oleaje bajo el cuerpo, suavizado
    float m_arcTimer[2] = {0.0f, 0.0f};  // estelas de las manos (o de los pies, vadeando)
    float m_splash = 0.0f;
    // Salto con anticipacion: el impulso llega al acabar la preparacion (0,18 s parado, 0,08 s corriendo:
    // sale de la zancada). ~0,5 m de altura parado y ~0,6 m corriendo.
    float m_jumpPrep = 0.0f;
    bool m_jumpRun = false;
    // Katana: envainada mientras todo esta en calma; se desenvaina al atacar, guardar, fijar objetivo o
    // recibir un golpe, y vuelve a la vaina tras unos segundos tranquilos
    bool m_drawn = false;
    float m_calm = 0.0f;
    // Placeholder privado de Ico (solo el jugador, si estan los archivos en privado/): IcoPlaceholder.h
    const IcoModel* m_ico = nullptr;
    std::shared_ptr<IcoPuppet> m_puppet;
    IcoLocal m_icoLocal{};
    IcoWorld m_icoW{}, m_icoPrevW{};
    bool m_icoValid = false, m_icoDrive = false, m_icoPrevAir = false;
    double m_icoAirTop = 0.0;          // punto mas alto del vuelo (altura de caida al aterrizar)
    vec2 m_icoHit{0.0f};               // empuje del ultimo golpe recibido (mundo, xz)
    // Inclinacion procedural: hacia dentro en las curvas y hacia delante al acelerar
    float m_bank = 0.0f, m_accLean = 0.0f, m_prevHeadingAnim = 0.0f, m_prevSpeed = 0.0f;

    Action m_action = Action::Ready;
    float m_actionTime = 0.0f;
    float m_staggerDuration = 0.0f;
    AttackKind m_attack = AttackKind::Light;
    int m_combo = 0;
    float m_comboWindow = 0.0f;
    float m_attackHeading = 0.0f;
    bool m_wantGuard = false;
    float m_staminaDelay = 0.0f;
    float m_flash = 0.0f;
    std::vector<const void*> m_hitList;
    Segment m_prevBlade{};
    // Orientacion de la hoja en el marco del personaje (X derecha, Y arriba, -Z delante).
    // La mano sigue la animacion; la hoja se anima por arcos de corte. Al morir pasa a
    // seguir al antebrazo para caer con el cuerpo.
    vec3 m_bladeDir{0.05f, 0.5f, -0.85f};
    bool m_bladeFromArm = false;
    vec3 m_bladeArmLocal{0.0f, 0.0f, -1.0f};

    vec2 m_moveDir{0.0f};
    float m_ratio = 0.0f;
    float m_desiredHeading = 0.0f;
    bool m_hasFacing = false;
    float m_heading = 0.0f;
};
} // namespace game
