#pragma once
#include "JapanAssets.h"

namespace game {

// Flora de los biomas de Japon (low-poly, estilo fondo pintado). Cada especie tiene LOD0
// (cerca) y LOD1 (media distancia); ademas hay mallas SLOD de 20-70 triangulos que pintan
// bosques enteros hasta el horizonte desde el sistema de vegetacion lejana.
// Arboles de bosque sobre los fustes del mod "Beautiful Nature" (game/ForestTree.h)
enum ForestSpecies : int { kEzomatsu, kTodomatsu, kSugi, kHinoki, kBuna, kMizunara, kShii, kForestSpecies };

struct FloraMeshes {
    // Arboles
    // arboles de bosque (game/ForestTree.h): especie x variante (normal, alto, curvo) y techo de hojas
    MeshId forest[kForestSpecies][3], forestLod[kForestSpecies][3], canopy[2], canopyLod[2];
    MeshId birch, birchLod, rimeTree, rimeTreeLod;
    MeshId banyan, banyanLod, palm, palmLod, mangrove, mangroveLod;
    // Gigantes (mas poligonos: se ven de cerca y desde muy lejos)
    MeshId ancientCedar, ancientCedarLod, camphor, camphorLod;
    // Arbustos, matas y suelo
    MeshId haimatsu, cycad, hibiscus, susuki, reed, fern, sasa, flowerClump, pinnacle;
    // SLOD (siluetas lejanas, color por instancia)
    MeshId farConifer, farBroadleaf, farGiant;
};

FloraMeshes buildFloraMeshes(Renderer& renderer);

// Capas de vegetacion por bioma usando el mapa del mundo:
//  near: vegetacion detallada (celdas de 64 m), far: gigantes + SLOD de bosques (celdas de 512 m)
void registerBiomeFoliage(FoliageSystem& nearSys, FoliageSystem& farSys, const JapanMeshes& m, const FloraMeshes& f,
                          std::shared_ptr<const WorldMap> map, const std::vector<ClearZone>* clearZones,
                          std::shared_ptr<const LandmarkSet> landmarks = nullptr);
} // namespace game
