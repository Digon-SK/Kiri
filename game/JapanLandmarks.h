#pragma once
// Parajes emblematicos de Japon recreados sobre el mapa horneado: relieve local (capa
// LandmarkSet del motor), agua propia, cascadas, arquitectura y vegetacion de cada lugar.
//   - Fuji con lenguas de nieve, campo de shibazakura con estanque (Motosu)
//   - Momiji en la orilla norte del Kawaguchiko
//   - Garganta de Takachiho: paredes de basalto, rio esmeralda, cascada Manai, puente y barcas
//   - Nachi: pagoda roja de tres pisos frente a la gran cascada, escalinata y cerezos
//   - Daisekirin-zan: pinaculos de caliza, cicas, taro gigante y pasarelas de madera
//   - Circo de Senjojiki: picos dentados nevados y matorral alpino de otono
//   - Dunas de Tottori con el pinar negro detras
#include "JapanFlora.h"
#include <vector>

namespace game {

// Etiquetas de zona (LandmarkSet::zone)
enum LmTag : int { kLmNone = 0, kLmPhlox, kLmMomiji, kLmGorge, kLmNachi, kLmKarst, kLmCirque, kLmDunes, kLmCity };
// Zonas donde no crece el bosque del bioma (campo de flores, circo glaciar)
inline bool lmTreeFree(int tag) { return tag == kLmPhlox || tag == kLmCirque; }

struct Waterfall {
    vec2 lip;          // borde de la caida (xz)
    vec2 dir;          // hacia donde cae (horizontal, normalizado)
    float width = 6.0f;
    float pool = 0.0f;  // nivel del agua al pie
    // trayectoria del chorro en mundo (se calcula con el terreno final)
    std::vector<vec3> path;
    MeshId mesh = MeshId::Cube;
};

enum class LmPropKind { Pagoda, Bridge, Boat, Torii, Lantern, Stairs, Walkway };
struct LmProp {
    LmPropKind kind;
    vec2 a, b;          // posicion (y destino para escaleras/pasarelas)
    float yaw = 0.0f;   // giro sobre Y (eje X local -> direccion)
    float y = -1e9f;    // altura fija (-1e9 = suelo)
};

struct JapanLandmarks {
    std::shared_ptr<LandmarkSet> set;
    std::vector<Waterfall> falls;
    std::vector<LmProp> props;
    std::vector<vec2> walkway;  // anillo de pasarelas de Daisekirin (cerrado)
    vec2 karstCenter{0.0f};
    std::vector<ClearZone> clears;  // claros extra (vistas, caminos)
};

// Planifica los parajes. 'gen' todavia no debe tener parajes (se mide el relieve original).
JapanLandmarks planJapanLandmarks(const TerrainGenerator& gen);

struct LandmarkMeshes {
    MeshId pagoda, bridge, boat, walkDeck, walkPost, step, karstTower, karstSpire, taro, scrub, phlox, phloxLod, fallenLeaves;
};
LandmarkMeshes buildLandmarkMeshes(Renderer& r);

// Con el terreno definitivo: trayectoria y malla de cada cascada
void buildWaterfalls(Renderer& r, const TerrainGenerator& gen, std::vector<Waterfall>& falls);

// Vegetacion propia de cada paraje (capas extra del sistema cercano)
void registerLandmarkFoliage(FoliageSystem& nearSys, const JapanMeshes& m, const FloraMeshes& f, const LandmarkMeshes& lm,
                             const JapanLandmarks& layout, const std::vector<ClearZone>* clearZones);
} // namespace game
