#pragma once
#include "Engine.h"

namespace game {
using namespace hz;

// Camara a pie al estilo de GTA San Andreas (implementacion propia del comportamiento):
//  - personaje centrado, la camara orbita con el raton alrededor de un pivote a la altura del pecho
//  - tres distancias de zoom que se alternan con V (cerca / media / lejos)
//  - si se corre sin tocar el raton, la camara se coloca poco a poco detras del personaje
//    y el cabeceo vuelve a su angulo por defecto
//  - mirar atras con el boton central (mientras se mantiene)
//  - colision en cono (varios rayos): se acerca al instante y se aleja despacio
//  - retraso de posicion (muelle) y un poco mas de distancia/FOV al esprintar
//  - fijacion de objetivo: se coloca detras del jugador encuadrando al rival
class ThirdPersonCamera {
public:
    struct Frame {
        dvec3 focus{0.0};         // pelvis del personaje
        float heading = 0.0f;     // rumbo del personaje (rad)
        float speed = 0.0f;       // m/s horizontales
        bool sprinting = false;
        const dvec3* lockTarget = nullptr;
        bool mouseLook = true;    // raton capturado
        bool lookBehind = false;  // boton central
    };
    void update(Engine& e, const Frame& f, float dt);
    void addShake(float amount) { m_shake = std::min(1.0f, m_shake + amount); }
    void reset(const dvec3& focus, float yaw);
    void cycleZoom() { m_zoom = (m_zoom + 1) % 3; }
    int zoom() const { return m_zoom; }

    float yaw = 0.0f, pitch = -0.2f;
    float sensitivity = 0.0025f;
    float defaultPitch = -0.2f;
    float autoFollowDelay = 1.2f;  // segundos sin raton antes de recolocarse detras

private:
    dvec3 m_pivot{0.0};
    vec3 m_pivotVel{0.0f};
    float m_currentDist = 4.0f;
    float m_extraDist = 0.0f;
    float m_fovExtra = 0.0f;
    float m_mouseIdle = 0.0f;
    float m_shake = 0.0f;
    float m_time = 0.0f;
    int m_zoom = 1;
    bool m_init = false;
};
} // namespace game
