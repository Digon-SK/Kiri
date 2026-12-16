#pragma once
#include "anim/HumanSkeleton.h"
#include "render/Renderer.h"
#include <array>
#include <string>
#include <vector>

namespace game {
using namespace hz;

// ---------------------------------------------------------------------------
// Interfaz del placeholder privado del jugador (solo existe en la copia local del autor, fuera del
// repositorio). Esta version publica no carga nada: IcoModel::get() devuelve nullptr y el juego usa
// siempre el personaje propio (CharacterModel).
// ---------------------------------------------------------------------------
constexpr u32 kIcoMaxBones = 64;

struct IcoLocal {  // pose local: giro y posicion respecto al padre (raices: en el personaje)
    std::array<quat, kIcoMaxBones> q;
    std::array<vec3, kIcoMaxBones> p;
};
struct IcoWorld {  // pose en el mundo: giro y cabeza de cada hueso
    std::array<quat, kIcoMaxBones> q;
    std::array<dvec3, kIcoMaxBones> h;
};

// Faldones de ropa con pendulo (uno por personaje)
constexpr u32 kIcoSkirtFlaps = 4;
struct IcoCloth {
    std::array<dvec3, kIcoSkirtFlaps> tip{}, prev{};
    bool valid = false;
    void reset() { valid = false; }
};

class IcoModel {
public:
    struct Clip {
        std::string name;
        u32 frames = 0;
        float fps = 30.0f, duration = 0.0f;
        bool closed = false;        // el ultimo fotograma repite el primero (bucle)
        vec3 rootStart{0}, rootEnd{0};
        float speed = 0.0f;         // avance de la raiz (m/s, plano)
        float phase0 = 0.0f;        // fase (0..1) con el pie izquierdo mas adelantado
        std::vector<quat> q;        // frames * huesos
        std::vector<vec3> p;
    };
    // Carga una vez (nullptr si no estan los archivos o las capas de textura)
    static const IcoModel* get(Renderer& r);

    u32 boneCount() const { return m_count; }
    int bone(const char* name) const;
    const Clip* clip(const char* name) const;
    MeshId mesh() const { return m_mesh; }

    // t en segundos; con 'loop' da la vuelta. La raiz pierde el avance (lo pone el controlador) y
    // la subida por encima de la postura de pie (saltos: la altura la pone la fisica)
    void sample(const Clip& c, float t, bool loop, IcoLocal& out) const;
    static void blend(IcoLocal& a, const IcoLocal& b, float w, u32 n);
    void rest(IcoLocal& out) const;
    void fk(const IcoLocal& l, const dvec3& root, float heading, IcoWorld& out) const;
    // Matrices de skinning (de la pose de enlace al mundo, relativas a 'origin'): skinCount() matrices,
    // los huesos del esqueleto y, si se le da 'cloth', los faldones (avanza su simulacion 'dt' s)
    void skinMatrices(const IcoWorld& w, const dvec3& origin, mat4* out, IcoCloth* cloth = nullptr, float dt = 0.0f) const;
    u32 skinCount() const { return m_skinCount; }

    // Esqueleto de juego (13) <-> Ico
    void toHuman(const IcoWorld& w, SkeletonWorld& out) const;
    void fromHuman(const SkeletonWorld& s, const IcoLocal& local, IcoWorld& out) const;
    // Direccion del palo/katana en la mano derecha (unitaria, mundo)
    vec3 stickDirection(const IcoWorld& w) const;
    dvec3 handPoint(const IcoWorld& w) const;

private:
    u32 m_count = 0, m_skinCount = 0;
    MeshId m_mesh{};
};

// Reproductor de clips guiado por el estado del Samurai (uno por personaje).
class IcoPuppet {
public:
    struct Drive {
        int action = 0;            // Samurai::Action
        int attack = 0;            // AttackKind
        int combo = 0;
        float windup = 0, strike = 0, recover = 0, staggerTime = 0;
        float speed = 0.0f;        // m/s en el plano (0 en el aire)
        bool jumped = false;       // en el aire por un salto
        bool falling = false;      // sin suelo bajo los pies (sin haber saltado)
        float dropHeight = 0.0f;   // al tocar suelo: altura bajada desde el punto mas alto
        bool battle = false;       // arma preparada (BATTLE10: guardia baja, paso de combate)
        int react = 0;             // 0 nada, 1 golpe recibido, 2 golpe rechazado, 3 golpe parado
        vec2 hitLocal{0.0f};       // empuje del golpe recibido (x derecha, y delante)
        bool humanOnly = false;
        vec2 dodgeLocal{0.0f};     // direccion de la esquiva (x derecha, y delante)
        bool jumpPrep = false;     // salto pedido: preparacion hasta el impulso
        float prepTime = 0.18f;    // lo que dura la preparacion (s)
        bool swim = false;         // nadando
        float waterDepth = 0.0f;   // agua en los pies (m)
        float vy = 0.0f;           // velocidad vertical (m/s)
        float accLean = 0.0f;      // inclinacion por aceleracion (rad, + adelante)
        float bank = 0.0f;         // inclinacion hacia dentro de la curva (rad)
    };
    explicit IcoPuppet(const IcoModel* m) : m_m(m) {}
    // Avanza y deja la pose local; devuelve el peso con el que manda el esqueleto de juego (0..1)
    float update(const Drive& d, float dt, IcoLocal& out);

private:
    const IcoModel* m_m;
};
} // namespace game
