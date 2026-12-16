#pragma once
#include "Samurai.h"

namespace game {

// Cerebro de un ronin (bandido). Mismas reglas que el jugador: usa attack/guard/dodge del
// Samurai. Estados: patrulla -> alerta -> combate (rodeo, ataque, guardia reactiva) -> regreso.
class RoninAI {
public:
    enum class State { Patrol, Alert, Combat, Return };

    void init(const dvec3& home, u32 seed, float aggression = 1.0f);
    // 'attackTokens': ataques simultaneos permitidos entre todos los ronin (combate legible)
    void update(Engine& e, Samurai& self, Samurai& player, float dt, int& attackTokens);
    State state() const { return m_state; }
    bool alerted() const { return m_state == State::Alert || m_state == State::Combat; }
    void alert() { if (m_state == State::Patrol || m_state == State::Return) m_state = State::Alert; }

private:
    float rand01();
    dvec3 m_home{0.0};
    dvec3 m_wanderTarget{0.0};
    State m_state = State::Patrol;
    float m_timer = 0.0f;
    float m_attackCooldown = 1.0f;
    float m_strafeTimer = 0.0f;
    float m_strafeDir = 1.0f;
    float m_guardTimer = 0.0f;
    float m_aggression = 1.0f;
    bool m_reactedToWindup = false;
    u32 m_rng = 1;
};
} // namespace game
