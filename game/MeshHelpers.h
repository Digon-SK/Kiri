#pragma once
// Utilidades de modelado procedural compartidas (personajes, vegetacion, props)
#include "Engine.h"

namespace game {
using namespace hz;

// Capas de assets/textures/surfaces.hztex (mismo orden que tools/bake_textures.py)
namespace Tex {
constexpr int Grass = 0, DryGrass = 1, Dirt = 2, Sand = 3, Rock = 4, Strata = 5, Limestone = 6, Snow = 7, Basalt = 8,
              Forest = 9, Moss = 10, Mud = 11, Coral = 12, Bark = 13, Leaves = 14, Needles = 15, Brick = 16, Flowers = 17,
              AshRed = 18, Cloth = 19, Wood = 20,
              // tarjetas de follaje (alfa recortado)
              LeafCard = 21, NeedleCard = 22, FrondCard = 23, BlossomCard = 24, GrassCard = 25, MapleCard = 26,
              BambooCard = 27, FarBroad = 28, FarConifer = 29, CrownCard = 30, ConiferCard = 31,
              // arquitectura de Edo: en muros 'v' sube; en tejados 'v' baja por la pendiente (cumbrera en X)
              Kawara = 32, Plaster = 33, Namako = 34, Ishigaki = 35, Boards = 36, Lattice = 37, Shoji = 38, Street = 39,
              // follaje de los arboles de bosque (game/ForestTree.h), techo de hojas y agujas del mod
              // "Beautiful Nature" (BN_*: orden alfabetico de assets/textures/bn). Van tambien en
              // cards_hi.hztex a 256 px.
              SugiCard = 61, HinokiCard = 62, Canopy = 63, BnNeedles = 64, BnRwNeedles = 65,
              // atlas pintado de los personajes (tools/bake_character.py, UV de game/CharacterModel.cpp)
              Character = 66;
}

// Efectos de material (MatFX) del juego: ids que rellena registerGameMatFX (JapanAssets.cpp)
namespace Fx {
inline u32 Chrome = 0, Gold = 0, Lacquer = 0, Banner = 0;
}

inline quat rx(float a) { return glm::angleAxis(a, vec3(1, 0, 0)); }
inline quat ry(float a) { return glm::angleAxis(a, vec3(0, 1, 0)); }
inline quat rz(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }

// Cilindro de 'from' a 'to' (ramas, postes inclinados, cuerdas)
inline void limb(MeshBuilder& b, const vec3& from, const vec3& to, float r0, float r1, int segs, bool caps = false) {
    vec3 d = to - from;
    float len = glm::length(d);
    if (len < 1e-4f) return;
    quat q = glm::rotation(vec3(0, 1, 0), d / len);
    b.pushTRS(from, q).cylinder(0.0f, len, r0, r1, segs, caps).pop();
}

// Hoja/brizna a doble cara
inline void blade2(MeshBuilder& b, const vec3& a, const vec3& c, const vec3& tip) {
    vec3 n = glm::cross(c - a, tip - a);
    if (glm::length(n) < 1e-8f) return;
    b.triangle(a, c, tip, n);
    b.triangle(a, tip, c, -n);
}

inline float hashf(u32 i) {
    i = (i ^ 61u) ^ (i >> 16);
    i *= 9u;
    i ^= i >> 4;
    i *= 0x27d4eb2du;
    i ^= i >> 15;
    return float(i & 0xFFFFFF) / float(0xFFFFFF);
}

// Color dado en valores de pantalla -> albedo lineal
inline vec3 srgb(float r, float g, float b) { return glm::pow(vec3(r, g, b), vec3(2.2f)); }

// Rama/tronco curvo: Bezier cuadratica a trozos con grosor decreciente (los trozos se
// solapan un poco para que no se abran huecos en las curvas)
inline void curvedLimb(MeshBuilder& b, const vec3& p0, const vec3& p1, const vec3& p2, float r0, float r1, int pieces, int segs) {
    vec3 prev = p0;
    for (int i = 1; i <= pieces; ++i) {
        float t = float(i) / float(pieces);
        vec3 p = (1.0f - t) * (1.0f - t) * p0 + 2.0f * (1.0f - t) * t * p1 + t * t * p2;
        float ra = glm::mix(r0, r1, float(i - 1) / float(pieces)), rb = glm::mix(r0, r1, t);
        vec3 d = p - prev;
        float len = glm::length(d);
        if (len > 1e-4f) limb(b, prev - d / len * (ra * 0.4f), p, ra, rb, segs);
        prev = p;
    }
}

// Rama fina que se enrosca en espiral hacia la punta (el garabato de tinta de los fondos)
inline void curlBranch(MeshBuilder& b, const vec3& start, vec3 dir, const vec3& axis, float len, float r0, float curl) {
    const int n = 10;
    vec3 p = start;
    dir = glm::normalize(dir);
    const vec3 ax = glm::normalize(axis);
    for (int i = 0; i < n; ++i) {
        float t = (float(i) + 0.5f) / float(n);
        float seg = len / float(n) * (1.15f - 0.6f * t);
        dir = glm::normalize(glm::angleAxis(curl * 2.0f * t / float(n), ax) * dir);
        vec3 q = p + dir * seg;
        limb(b, p, q, glm::mix(r0, r0 * 0.25f, float(i) / float(n)), glm::mix(r0, r0 * 0.25f, float(i + 1) / float(n)), 4);
        p = q;
    }
}

// Tronco de piramide (caja con tapas de distinto tamano) a lo largo de Y
inline void taperBox(MeshBuilder& b, float y0, float y1, const vec2& h0, const vec2& h1) {
    const vec3 v[8] = {{-h0.x, y0, -h0.y}, {h0.x, y0, -h0.y}, {h0.x, y0, h0.y}, {-h0.x, y0, h0.y},
                       {-h1.x, y1, -h1.y}, {h1.x, y1, -h1.y}, {h1.x, y1, h1.y}, {-h1.x, y1, h1.y}};
    const vec3 c(0.0f, (y0 + y1) * 0.5f, 0.0f);
    const int faces[6][4] = {{0, 1, 2, 3}, {4, 5, 6, 7}, {0, 1, 5, 4}, {1, 2, 6, 5}, {2, 3, 7, 6}, {3, 0, 4, 7}};
    for (const auto& f : faces) {
        vec3 fc = (v[f[0]] + v[f[1]] + v[f[2]] + v[f[3]]) * 0.25f;
        b.triangle(v[f[0]], v[f[1]], v[f[2]], fc - c);
        b.triangle(v[f[0]], v[f[2]], v[f[3]], fc - c);
    }
}

// ------------------------------------------------------------------ follaje de tarjetas
// Base ortonormal (right, up) de un plano que mira hacia 'facing', girada 'roll' radianes
inline void cardAxes(const vec3& facing, float roll, vec3& right, vec3& up) {
    vec3 f = glm::normalize(facing);
    vec3 ref = std::abs(f.y) > 0.92f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    vec3 r = glm::normalize(glm::cross(ref, f)), u = glm::cross(f, r);
    right = r * std::cos(roll) + u * std::sin(roll);
    up = glm::cross(f, right);
}

// Copa de tarjetas (la tecnica de la epoca): 'count' tarjetas repartidas por la superficie de un
// elipsoide (espiral de Fibonacci con jitter, a 70-100 % del radio), mirando hacia fuera con
// inclinacion y giro aleatorios, mas 3 tarjetas cruzadas en el interior que tapan los huecos.
// Normales de volumen: la copa se ilumina (Gouraud) como una masa redonda, pero su silueta y
// sus huecos son hojas recortadas. Vientre oscuro y cara alta clara.
inline void cardCrown(MeshBuilder& b, const vec3& c, const vec3& r, int count, int layer, const vec3& dark, const vec3& light,
                      float wind, u32 seed, float size = 0.62f, float own = 0.0f) {
    const u32 prev = b.surfaceBits();
    b.cardSurface(layer, own);
    const float rm = (r.x + r.y + r.z) / 3.0f;
    for (int i = 0; i < count; ++i) {
        float t = (float(i) + 0.5f) / float(count);
        float y = 1.0f - 2.0f * t * 0.92f;  // casi sin tarjetas mirando justo abajo
        float rad = std::sqrt(std::max(0.0f, 1.0f - y * y));
        float phi = float(i) * 2.39996f + hashf(seed + u32(i) * 13u) * 0.7f;
        vec3 dir(std::cos(phi) * rad, y, std::sin(phi) * rad);
        float depth = 0.68f + 0.32f * hashf(seed * 7u + u32(i));
        vec3 p = c + dir * r * depth;
        vec3 jit(hashf(seed + u32(i) * 31u) - 0.5f, hashf(seed + u32(i) * 37u) - 0.5f, hashf(seed + u32(i) * 41u) - 0.5f);
        vec3 right, up;
        cardAxes(dir + jit * 0.9f, hashf(seed + u32(i) * 43u) * 6.2832f, right, up);
        float s = rm * size * (0.8f + 0.4f * hashf(seed + u32(i) * 47u));
        float k = glm::clamp(dir.y * 0.5f + 0.5f + (hashf(seed + u32(i) * 53u) - 0.5f) * 0.3f, 0.0f, 1.0f);
        b.color(glm::mix(dark, light, k), wind).card(p, right * s, up * s, c, 0.85f);
    }
    // relleno interior: tres planos verticales cruzados a 60 grados (con hojas: textura de copa
    // entera, hojas pequenas; si no, la misma tarjeta)
    if (layer == Tex::LeafCard) b.cardSurface(Tex::CrownCard, own);
    for (int k = 0; k < 3; ++k) {
        float a = float(k) * 1.0472f + hashf(seed + 99u) * 1.0f;
        vec3 right(std::cos(a) * r.x * 0.85f, 0.0f, std::sin(a) * r.z * 0.85f), up(0.0f, r.y * 0.8f, 0.0f);
        b.color(glm::mix(dark, light, 0.35f), wind).card(c, right, up, c - vec3(0, r.y, 0), 0.6f);
    }
    b.surfaceBits(prev);
}

// N tarjetas verticales cruzadas (hierba, matas, siluetas lejanas): base en 'base', ancho 2*halfW,
// alto h. Con upNormal > 0 las normales apuntan arriba (se iluminan como el suelo); si no, hacia
// fuera del eje (volumen).
inline void crossCards(MeshBuilder& b, const vec3& base, float halfW, float h, int n, int layer, float own, float rot,
                       float upNormal = 0.0f) {
    const u32 prev = b.surfaceBits();
    b.cardSurface(layer, own);
    for (int k = 0; k < n; ++k) {
        float a = rot + float(k) * 3.14159f / float(n);
        vec3 right(std::cos(a) * halfW, 0.0f, std::sin(a) * halfW), up(0.0f, h * 0.5f, 0.0f);
        vec3 c = base + vec3(0.0f, h * 0.5f, 0.0f);
        if (upNormal > 0.0f) b.card(c, right, up, c - vec3(0.0f, 100.0f, 0.0f), upNormal);
        else b.card(c, right, up, base + vec3(0.0f, h * 0.35f, 0.0f), 0.7f);
    }
    b.surfaceBits(prev);
}

} // namespace game
