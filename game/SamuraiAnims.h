#pragma once
#include "Engine.h"

namespace game {
using namespace hz;

// Biblioteca de animaciones del samurai (generadas por codigo: poses clave + ciclos con IK de
// pierna). Los tiempos de los ataques coinciden con las fases de AttackDef.
struct SamuraiAnims {
    AnimClip idle, walk, run, sprint;   // idle = de pie relajado (katana envainada)
    AnimClip idleReady;                      // reposo en guardia (chudan), se funde con idle al desenvainar
    AnimClip land;                           // caida: amortiguar y recuperarse
    AnimClip stance;                         // tren superior: katana en chudan (dos manos)
    AnimClip guard;                          // bucle de guardia alta
    AnimClip lightR, lightL, heavy;          // ataques (amago, golpe, recuperacion)
    AnimClip dodge, jump, flinch, recoil, blockHit;
    AnimClip hitReact;                       // objetivo de los musculos durante el active ragdoll
    AnimClip getUp;
    BoneMask upper, full, attackMask;
};
const SamuraiAnims& samuraiAnims();
} // namespace game
