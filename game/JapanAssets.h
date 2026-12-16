#pragma once
#include "Engine.h"
#include <vector>

namespace game {
using namespace hz;

// Mallas procedurales del Japon feudal estilizado (low-poly, color por vertice).
// Todas se construyen al arrancar con MeshBuilder: cero archivos de assets.
struct JapanMeshes {
    // Personajes / equipo
    MeshId katana, saya, kasa, hair, topknot, hachimaki;
    // Cuerpo segmentado: una malla por hueso (espacio local del hueso, +Y a lo largo del hueso,
    // centrada en su punto medio), en blanco para tenirla con la ropa de cada personaje, y
    // piezas de acento: obi, cuello del kimono interior, cara (tinta), punos y suelas.
    MeshId body[kHumanBones];
    MeshId obi, collar, face, cuff, sole;
    // Vegetacion (LOD0 / LOD1)
    MeshId pine, pineLod, sakura, sakuraLod, maple, mapleLod, bamboo, bambooLod, rock, rockLod, grass, flower;
    // Arquitectura y props
    MeshId torii, lantern, lanternLight, shrine, crate, campfireLogs, tent;
};

// Zona sin vegetacion (santuario, campamentos, caminos)
struct ClearZone {
    dvec3 center;
    float radius;
};

JapanMeshes buildJapanMeshes(Renderer& renderer);

// Registra las capas de vegetacion: pinos, cerezos, arces, bambusales, rocas, hierba y flores.
// 'clearZones' debe permanecer vivo y sin cambios mientras exista la vegetacion (se lee en hilos).
void registerJapanFoliage(FoliageSystem& foliage, const JapanMeshes& m, const std::vector<ClearZone>* clearZones);
} // namespace game
