#pragma once
// Edo en 1868 (el ano en que paso a llamarse Tokio), recreada a escala comprimida (~1:4 en planta,
// edificios a 1:1) sobre la llanura de Kanto del mapa, al norte de la bahia:
//   - Castillo de Edo en la meseta: doble anillo de fosos con murallas de piedra (ishigaki),
//     honmaru elevado, la base vacia del torreon (el tenshu ardio en 1657 y nunca se reconstruyo),
//     Fujimi-yagura de tres pisos, torres de esquina, yagura largas y puertas masugata.
//   - Residencias de daimyo (yashiki) alrededor del castillo y en las colinas del oeste (yamanote).
//   - Ciudad baja (shitamachi): cuadricula de manzanas de machiya, nagaya y almacenes kura,
//     canales con muelles de piedra, el puente de Nihonbashi y torres de vigia contra incendios.
//   - El rio Sumida con los puentes de Ryogoku y Azuma; Asakusa (Senso-ji), Ueno (Kan'ei-ji con
//     el estanque de Shinobazu) y Zojo-ji junto a la bahia.
// El relieve (meseta, ciudad baja, fosos, canales, rampas) se anade a la capa de parajes del motor;
// los edificios se dibujan instanciados por celdas con LOD y tienen colision de caja.
#include "JapanFlora.h"
#include "JapanLandmarks.h"
#include <memory>
#include <vector>

namespace game {
struct EdoRelief;

struct EdoMeshes {
    MeshId machiya[4], machiyaLod[4];  // 5.4 m, 7.2 m (udatsu), 9 m (dozo-zukuri negro), 5.4 m de un piso
    MeshId kura, kuraLod, nagaya, nagayaLod, dobei, dobeiLod;
    MeshId nagayaMon, nagayaMonLod, yashikiGate, goten, gotenLod;
    MeshId wallHonmaru, wallInner, wallBank, castleDobei, yagura2, fujimi, tamon, castleGate, koraimon, tenshudai;
    MeshId hondo, kaminarimon, sanmon, pagoda5, stall;
    MeshId bridgeCanal, nihonbashi, ryogoku, firetower, kido, well;
    // ciudad jugable: hitos, mobiliario y piezas de cada barrio
    MeshId tenshu, torii, noren, kanban, signBoard, sugidama, barrels, buckets, bench, parasol, yatai, tent, theatre, nobori;
    MeshId hokora, kosatsu, willow, logs, lumber, dyeRack, graves, fishShed, lighthouse, pier, rice, chochin, sento;
    // variedad: alturas, materiales y tejados distintos
    MeshId machiya3, machiya3Lod;   // casa-tienda de tres plantas con mirador (12 m)
    MeshId hatago, hatagoLod;       // posada de dos plantas con balcon corrido (12 m de fachada)
    MeshId chaya, chayaLod;         // casa de te con tejado de paja
    MeshId kuroKura, kuroKuraLod;   // almacen negro de tres plantas
    MeshId itabuki, itabukiLod;     // casa pobre con tejado de tablas sujetas con piedras
    MeshId tsuchikabe, tsuchikabeLod;  // casa de muro de barro ocre, planta y media
    MeshId shoro, copperHall;       // campanario y sala de templo con tejado de cobre
    MeshId palace, palaceGate;      // salon del palacio (tejado de corteza de cipres) y su puerta
    MeshId andon, andonGlow, chochinGlow;  // farol de poste (cruces, cuestas, escaleras) y papeles encendidos
};

// honWallH: altura de la muralla del honmaru (desde el fondo del foso hasta el patio)
EdoMeshes buildEdoMeshes(Renderer& r, float honWallH);
// Escalinata de piedra a lo largo de +X: 'flights' tramos de 'run' m (con rellanos de 'landing' m) que suben
// 'rise' m en total, con pretiles de piedra de 'parapet' m a los lados (0 = sin pretil). Base en y = 0, x = 0.
MeshId buildStairs(Renderer& r, float run, float rise, float halfW, int flights, float landing, float parapet, bool grand);
// Tramo de muro de una sola malla a lo largo de X (centrado en x = 0): tapia, tapia de castillo o muralla de
// piedra (stone = alto, talud, fondo). 'ground' (vacio = plano): perfil del suelo a lo largo del tramo,
// puntos (x, cota relativa a la base) ya simplificados; la malla solo se corta en los quiebros interiores
// y se adapta al terreno sin escalones ni solapes. Devuelve la geometria (la ciudad la agrupa por celdas).
enum class WallRunKind { Dobei, CastleDobei, Stone };
// Muelle de piedra continuo por una orilla curva: 'pts' (xz relativos al origen de la malla) y 'front'
// (direccion hacia el agua en cada punto). Perfil de muralla con talud, de y = 0 a y = h.
MeshData buildQuayRun(const std::vector<vec2>& pts, const std::vector<vec2>& front, float h, float batter);
MeshData buildWallRun(WallRunKind kind, float len, const std::vector<vec2>& ground, bool lod, vec3 stone = vec3(0.0f));

class EdoCity {
public:
    // Centro del castillo en el mundo (mismo origen que EDO_ORIGIN en tools/japan_map.py)
    static constexpr double kOriginX = 6118.0, kOriginZ = 2960.0;

    // 1) Relieve y agua (antes de TerrainGenerator::setLandmarks): mide la meseta con el terreno
    //    original y anade primitivas, agua y zona al conjunto de parajes.
    void plan(const TerrainGenerator& gen, LandmarkSet& set);
    // 2) Con el terreno definitivo: mallas, trazado de la ciudad y colisiones
    void build(Engine& e, const JapanMeshes& jm, const FloraMeshes& fm, MeshId boat);
    void submit(Renderer& r, const Camera& cam, float shadowDistance);
    // Faroles encendidos de noche: papel emisivo y luz puntual (las mas cercanas)
    void submitLights(Renderer& r, const Camera& cam, MeshId stoneLanternGlow);
    // Volumenes de los edificios para las sombras prelight (cajas de las mallas)
    void collectOccluders(double minX, double minZ, double maxX, double maxZ, const MeshLibrary& meshes,
                          std::vector<ShadowOccluder>& out) const;
    void shutdown(PhysicsWorld& physics);

    // Puntos de interes (mundo xz) para el recorrido y el mapa
    struct Poi {
        const char* name;
        vec2 view, look;   // punto de vista y lo que se mira
        float height;
    };
    const std::vector<Poi>& pois() const { return m_pois; }
    size_t buildingCount() const { return m_count; }

private:
    struct Canal {
        std::vector<vec2> pts;  // local (relativo al castillo)
        float halfTop;
        bool river;
    };
    struct StairRun {
        vec2 a, b;           // pie y cima (local)
        float halfW, ya, yb, run;
        int flights;
        float landing, parapet;
        bool grand;
    };
    struct Item {
        MeshId mesh, lod;
        vec2 p;          // mundo xz
        float yaw, scale;
        float y;         // altura de la base (mundo)
        u32 tint;
        float lodDist;
        bool shadow;
        bool volume = true;  // su caja cuenta como volumen de sombra horneada (los lotes de muros, no)
    };
    struct Cell {
        i32 cx, cz;
        dvec3 origin;
        float minY = 1e30f, maxY = -1e30f, radius = 0.0f;
        // instancias agrupadas por (mesh, lod, lodDist)
        struct Group {
            MeshId mesh, lod;
            float lodDist;
            bool shadow, volume;
            std::vector<InstanceData> inst;
        };
        std::vector<Group> groups;
    };

    vec2 W(vec2 local) const { return local + vec2(float(kOriginX), float(kOriginZ)); }
    void add(MeshId mesh, MeshId lod, vec2 worldP, float yaw, float y, float scale = 1.0f, vec3 tint = vec3(1.0f),
             float lodDist = 260.0f, bool shadow = true);
    u32 packTint(vec3 tint) const;  // tinte + pintura actual (m_paint*) -> color de instancia
    void collide(vec2 worldP, float yaw, float y, vec3 center, vec3 half);
    bool inWater(vec2 local, float margin) const;
    bool reserved(vec2 local) const;

    // Niveles (m) medidos en plan()
    // Pintura de la proxima pieza (shaders/mesh.vert): paleta de tejado (0-15), madera (0-7) y tela (0-7);
    // m_paintRoof < 0 = sin pintar (tinte de siempre)
    int m_paintRoof = -1, m_paintTrim = 7, m_paintAccent = 0;
    float m_lp = 12.0f;                  // meseta del castillo (fuera del foso exterior)
    float m_li = 15.0f, m_lh = 21.0f;    // recinto interior y honmaru
    float m_lw = 10.0f;                  // agua de los fosos
    float m_hill = 30.0f;                // cima de la colina del santuario
    static constexpr float kLow = 3.0f;  // ciudad baja (canales al nivel del mar)
    std::vector<Canal> m_canals;
    std::vector<StairRun> m_stairs;
    u32 m_alleyStairs = 0;               // indice del primer callejon de escaleras en m_stairs
    std::vector<vec4> m_reserved;        // rectangulos locales (min.x, min.z, max.x, max.z) sin manzanas
    std::vector<Poi> m_pois;
    // Faroles: posicion de la llama (mundo), giro, escala y tipo (0 piedra, 1 chochin, 2 andon)
    struct Lamp {
        dvec3 base, flame;
        float yaw, scale;
        int kind;
    };
    std::vector<Lamp> m_lamps;
    // Caminos pisados (local): para la mascara de suelo
    struct PathSeg {
        vec2 a, b;
        float halfW;
    };
    std::vector<PathSeg> m_paths;
    float m_shinobazuLevel = 0.0f, m_gardenLevel = 4.0f;
    std::shared_ptr<const EdoRelief> m_relief;  // relieve de la ciudad (lo comparte el terreno)

    EdoMeshes m_m{};
    Engine* m_engine = nullptr;
    std::vector<Item> m_items;
    std::vector<Cell> m_cells;
    std::vector<ShadowOccluder> m_runOccluders;  // tramos de muro agrupados: su volumen de sombra uno a uno
    std::vector<BodyId> m_bodies;
    std::vector<std::vector<InstanceData>> m_scratch;
    size_t m_count = 0;
};
} // namespace game
