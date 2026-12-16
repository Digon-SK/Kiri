#include "RoninAI.h"

namespace game {

void RoninAI::init(const dvec3& home, u32 seed, float aggression) {
    m_home = home;
    m_wanderTarget = home;
    m_rng = seed * 2654435761u + 12345u;
    m_aggression = aggression;
    m_attackCooldown = 1.0f + rand01();
}

float RoninAI::rand01() {
    m_rng ^= m_rng << 13;
    m_rng ^= m_rng >> 17;
    m_rng ^= m_rng << 5;
    return float(m_rng & 0xFFFFFF) / float(0xFFFFFF);
}

void RoninAI::update(Engine& e, Samurai& self, Samurai& player, float dt, int& tokens) {
    if (!self.alive()) return;
    const PhysicsWorld& p = e.physics;
    const dvec3 me = self.position(p);
    const dvec3 pl = player.position(p);
    vec2 toPlayer(float(pl.x - me.x), float(pl.z - me.z));
    const float dist = glm::length(toPlayer);
    const vec2 dirToPlayer = dist > 1e-3f ? toPlayer / dist : vec2(0.0f, -1.0f);
    const float headingToPlayer = std::atan2(-dirToPlayer.x, -dirToPlayer.y);
    vec2 toHome(float(m_home.x - me.x), float(m_home.z - me.z));
    const float homeDist = glm::length(toHome);

    m_timer -= dt;
    m_attackCooldown -= dt;
    m_guardTimer -= dt;
    m_strafeTimer -= dt;

    const bool playerOk = player.created() && player.alive();
    switch (m_state) {
    case State::Patrol: {
        self.clearFacing();
        self.setGuard(false);
        if (m_timer <= 0.0f) {
            float a = rand01() * 2.0f * kPi, r = 3.0f + rand01() * 9.0f;
            m_wanderTarget = m_home + dvec3(std::cos(a) * r, 0.0, std::sin(a) * r);
            m_timer = 4.0f + rand01() * 5.0f;
        }
        vec2 d(float(m_wanderTarget.x - me.x), float(m_wanderTarget.z - me.z));
        self.setMove(glm::length(d) > 1.0f ? glm::normalize(d) * 0.6f : vec2(0.0f), false);
        if (playerOk && dist < 22.0f) m_state = State::Alert;
        break;
    }
    case State::Alert:
        // Se gira hacia el jugador y se acerca corriendo
        self.setFacing(headingToPlayer);
        self.setMove(dirToPlayer, dist > 6.0f);
        if (dist < 7.0f) m_state = State::Combat;
        if (!playerOk || homeDist > 55.0f) m_state = State::Return;
        break;
    case State::Combat: {
        if (!playerOk || homeDist > 60.0f || dist > 30.0f) {
            m_state = State::Return;
            break;
        }
        self.setFacing(headingToPlayer);
        // Reaccion al amago del jugador: guardia con cierta probabilidad (una vez por amago)
        if (player.action() == Action::Windup && dist < 2.6f) {
            if (!m_reactedToWindup) {
                m_reactedToWindup = true;
                if (rand01() < 0.38f && self.stamina > 25.0f) m_guardTimer = 0.55f + 0.3f * rand01();
            }
        } else {
            m_reactedToWindup = false;
        }
        const bool busy = self.action() == Action::Windup || self.action() == Action::Strike;
        self.setGuard(m_guardTimer > 0.0f && !busy);

        // Distancia de duelo: ~1.5 m (alcance real de la katana), rodeo lateral, retirada si esta agotado
        vec2 move(0.0f);
        const vec2 side(-dirToPlayer.y, dirToPlayer.x);
        if (m_strafeTimer <= 0.0f) {
            m_strafeDir = rand01() < 0.5f ? -1.0f : 1.0f;
            m_strafeTimer = 1.2f + rand01() * 2.0f;
        }
        if (self.stamina < 22.0f) move = -dirToPlayer * 0.8f + side * m_strafeDir * 0.4f;
        else if (dist > 1.9f) move = dirToPlayer + side * m_strafeDir * 0.2f;
        else if (dist < 1.1f) move = -dirToPlayer * 0.7f;
        else move = side * m_strafeDir * 0.55f;
        self.setMove(move, dist > 7.0f);

        if (m_attackCooldown <= 0.0f && dist < 2.0f && tokens > 0 && self.action() == Action::Ready && self.stamina > 25.0f &&
            m_guardTimer <= 0.0f) {
            AttackKind k = rand01() < 0.3f ? AttackKind::Heavy : AttackKind::Light;
            if (self.attack(k, headingToPlayer)) {
                tokens--;
                m_attackCooldown = (1.1f + rand01() * 1.3f) / m_aggression;
            }
        }
        // Esquiva ocasional del golpe pesado del jugador
        if (player.action() == Action::Windup && player.attackKind() == AttackKind::Heavy && dist < 2.4f && rand01() < 0.02f)
            self.dodge(e, -dirToPlayer + side * m_strafeDir);
        break;
    }
    case State::Return:
        self.clearFacing();
        self.setGuard(false);
        self.setMove(homeDist > 2.0f ? toHome / homeDist : vec2(0.0f), homeDist > 8.0f);
        if (homeDist < 3.0f) m_state = State::Patrol;
        if (playerOk && dist < 14.0f && homeDist < 40.0f) m_state = State::Alert;
        break;
    }
}
} // namespace game
