#pragma once
// Personaje de una sola malla con skinning (jugador y ronin): kimono largo con mangas enormes que cuelgan,
// geta, pelo revuelto... Una piel continua deformada por los 13 huesos del esqueleto mas 4 huesos de tela
// (mangas y faldones) que cuelgan con un pendulo amortiguado: se quedan atras al correr y caen al levantar
// los brazos.
#include "Engine.h"
#include "anim/HumanSkeleton.h"

namespace game {
using namespace hz;

struct Look;

// Huesos de la malla: los del esqueleto y despues los de tela
enum : u32 { kSleeveL = kHumanBones, kSleeveR, kSkirtL, kSkirtR, kCharBones };

// Malla del personaje para ese aspecto (se construye una vez por combinacion de colores y se reutiliza)
MeshId characterMesh(Renderer& r, const Look& look);

// Estado de la tela (pendulos de mangas y faldones), por personaje
class CharacterCloth {
public:
    // Matrices de los huesos de la malla (de la pose de enlace al mundo, relativas a 'origin') para esta
    // pose; avanza la simulacion de la tela 'dt' segundos
    void update(const SkeletonWorld& s, float dt, const dvec3& origin, mat4 out[kCharBones]);
    void reset() { m_valid = false; }

private:
    struct Pendulum {
        dvec3 tip{0.0}, prev{0.0};
    };
    Pendulum m_p[4];
    bool m_valid = false;
};
} // namespace game
