#include "ThirdPersonCamera.h"

namespace game {

namespace {
// Distancias de zoom a pie (SA usa 3 niveles; valores ajustados a personajes de ~1.75 m)
constexpr float kZoomDistance[3] = {2.8f, 4.0f, 5.6f};
constexpr float kPivotHeight = 0.55f;   // sobre la pelvis: pecho
constexpr float kLookAbove = 0.18f;     // el personaje queda algo por debajo del centro
constexpr float kCamRadius = 0.22f;     // radio del "cono" de colision

float wrap(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}
float damp(float rate, float dt) { return 1.0f - std::exp(-rate * dt); }
} // namespace

void ThirdPersonCamera::reset(const dvec3& focus, float y) {
    m_pivot = focus + dvec3(0.0, kPivotHeight, 0.0);
    m_pivotVel = vec3(0.0f);
    yaw = y;
    pitch = defaultPitch;
    m_currentDist = kZoomDistance[m_zoom];
    m_mouseIdle = 0.0f;
    m_init = true;
}

void ThirdPersonCamera::update(Engine& e, const Frame& f, float dt) {
    m_time += dt;
    if (!m_init) reset(f.focus, yaw);
    Input& in = e.input;

    // --- Raton
    if (f.mouseLook) {
        vec2 md = in.mouseDelta();
        if (glm::length(md) > 0.5f) m_mouseIdle = 0.0f;
        md *= sensitivity;
        yaw -= md.x;
        pitch = glm::clamp(pitch - md.y, -1.2f, 0.75f);
    }
    m_mouseIdle += dt;

    // --- Recolocacion automatica detras del personaje (como al correr en SA sin tocar el raton)
    if (f.lockTarget) {
        vec3 d = vec3(*f.lockTarget - m_pivot);
        float horiz = std::sqrt(d.x * d.x + d.z * d.z);
        if (horiz > 0.5f) {
            yaw += wrap(std::atan2(-d.x, -d.z) - yaw) * damp(6.0f, dt);
            pitch += (glm::clamp(std::atan2(d.y - 0.4f, horiz) - 0.22f, -0.6f, 0.15f) - pitch) * damp(4.0f, dt);
        }
    } else if (m_mouseIdle > autoFollowDelay && f.speed > 0.6f) {
        float k = glm::clamp((f.speed - 0.6f) / 4.0f, 0.0f, 1.0f);
        float diff = wrap(f.heading - yaw);
        // si corre hacia la camara, gira mas despacio (evita latigazos de 180 grados)
        float facing = 0.35f + 0.65f * (0.5f + 0.5f * std::cos(diff));
        yaw += diff * damp(2.2f * k * facing, dt);
        pitch += (defaultPitch - pitch) * damp(1.5f * k, dt);
    }
    yaw = wrap(yaw);

    // --- Pivote con muelle critico (retraso de camara); el eje vertical es mas blando
    const dvec3 want = f.focus + dvec3(0.0, kPivotHeight, 0.0);
    {
        const float w = 14.0f;  // rigidez
        vec3 err = vec3(want - m_pivot);
        if (glm::length(err) > 6.0f) {  // teletransporte / reaparicion
            m_pivot = want;
            m_pivotVel = vec3(0.0f);
        } else {
            vec3 acc = err * (w * w) - m_pivotVel * (2.0f * w);
            acc.y *= 0.45f;
            m_pivotVel += acc * dt;
            m_pivot += dvec3(m_pivotVel * dt);
        }
    }

    // --- Distancia: nivel de zoom + rueda, algo mas lejos al esprintar
    m_extraDist = glm::clamp(m_extraDist - in.scrollDelta() * 0.4f, -1.5f, 3.0f);
    const float sprintTarget = f.sprinting ? 1.0f : 0.0f;
    m_fovExtra += (sprintTarget - m_fovExtra) * damp(3.0f, dt);
    const float distance = std::max(1.6f, kZoomDistance[m_zoom] + m_extraDist + m_fovExtra * 0.5f);

    // --- Direccion de vista (mirar atras invierte el rumbo sin perder la orbita)
    Camera& cam = e.camera;
    cam.yaw = f.lookBehind ? wrap(f.heading + kPi) : yaw;
    cam.pitch = f.lookBehind ? -0.15f : pitch;
    const vec3 fwd = cam.forward();
    const vec3 right = cam.right();
    const vec3 up = glm::normalize(glm::cross(right, fwd));
    const dvec3 lookAt = m_pivot + dvec3(0.0, kLookAbove, 0.0);

    // --- Colision en cono: rayo central + 4 rayos desplazados; la mas corta manda
    float want_d = distance;
    const vec3 offsets[5] = {vec3(0.0f), right * kCamRadius, -right * kCamRadius, up * kCamRadius, -up * kCamRadius};
    for (const vec3& o : offsets) {
        RayHit hit;
        if (e.physics.raycast(lookAt + dvec3(o * 0.3f), -fwd, distance + kCamRadius, hit, ~u64(0x2)))
            want_d = std::min(want_d, std::max(0.5f, hit.distance - kCamRadius));
    }
    m_currentDist = want_d < m_currentDist ? want_d : m_currentDist + (want_d - m_currentDist) * damp(2.0f, dt);

    dvec3 pos = lookAt - dvec3(fwd * m_currentDist);
    // muy cerca del personaje (pegado a una pared): sube un poco para no meterse en la cabeza
    if (m_currentDist < 1.2f) pos.y += double((1.2f - m_currentDist) * 0.5f);
    float ground = e.terrain->height(pos.x, pos.z);
    if (pos.y < double(ground) + 0.4) pos.y = double(ground) + 0.4;

    if (m_shake > 0.0f) {
        float s = m_shake * m_shake * 0.12f;
        pos += dvec3(std::sin(m_time * 63.0f) * s, std::sin(m_time * 71.0f + 1.3f) * s, std::cos(m_time * 57.0f) * s);
        m_shake = std::max(0.0f, m_shake - dt * 3.0f);
    }
    cam.position = pos;
    cam.fovY = glm::radians(e.settings.fovDegrees + 5.0f * m_fovExtra);
}
} // namespace game
