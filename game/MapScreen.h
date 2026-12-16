#pragma once
#include "Engine.h"
#include <string>
#include <vector>

namespace game {
using namespace hz;

// Mapa del mundo a pantalla completa (tecla M), como el menu de mapa de los sandbox de la epoca:
//  - imagen de Japon horneada al arrancar desde el mapa del mundo: color pintado del suelo con
//    relieve sombreado, mar y lagos por profundidad y la linea de costa marcada
//  - rueda = zoom hacia el cursor, arrastrar con clic izquierdo = desplazar, clic derecho = viajar
//  - cuadricula de longitud/latitud, escala en km, lugares del recorrido, flecha del jugador e
//    informacion del punto bajo el cursor (bioma, coordenadas, altitud)
class MapScreen {
public:
    enum class MarkerKind { Place, Shrine, Camp };
    struct Marker {
        dvec3 position;
        std::string name;
        MarkerKind kind = MarkerKind::Place;
    };

    void build(Engine& e);  // genera y sube la imagen del mapa (necesita e.worldMap)
    bool available() const { return m_ready; }
    bool isOpen() const { return m_open; }
    void open(Engine& e, const dvec3& focus);
    void close(Engine& e);
    // Entrada del mapa abierto. Devuelve true si el jugador pide viajar (destino en travelTo, y = 0)
    bool update(Engine& e, dvec3& travelTo);
    void draw(Engine& e, const dvec3& player, const vec3& facing, bool flying, const std::vector<Marker>& markers);

private:
    struct View {
        vec2 pos, size;  // rectangulo de la vista en pantalla
        float ppu;       // pixeles por unidad de UV del mapa
    };
    View view(Engine& e) const;
    vec2 toScreen(const View& v, double x, double z) const;
    vec2 toUv(const View& v, const vec2& screen) const;
    void clampCenter();

    bool m_ready = false;
    bool m_open = false;
    bool m_wasCaptured = false;
    float m_zoom = 1.0f;
    vec2 m_center{0.5f};  // centro de la vista, en UV del mapa
    float m_dragPixels = 0.0f;
    double m_minX = 0.0, m_minZ = 0.0, m_size = 1.0;
};
} // namespace game
