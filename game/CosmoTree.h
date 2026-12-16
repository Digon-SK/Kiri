#pragma once
// Generador de arboles procedural, port a C++ de Cosmo Tree Gen (addon de Godot 4 de
// CosmonautFrog, estilo EZ-Tree): https://github.com/FrogCosmonaut/cosmo_tree_gen
//
//   Copyright (c) 2026 CosmonautFrog - MIT License
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this
//   software and associated documentation files (the "Software"), to deal in the Software
//   without restriction, including without limitation the rights to use, copy, modify, merge,
//   publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons
//   to whom the Software is furnished to do so, subject to the following conditions: The above
//   copyright notice and this permission notice shall be included in all copies or substantial
//   portions of the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND.
//
// Idea: el tronco es una polilinea (lean = se va de lado hacia arriba, wobble = ondula por ruido,
// flare = se ensancha en el suelo con lobulos). Cada nivel de ramas crece 'count' ramas de cada
// rama del nivel anterior, repartidas entre start y end con el angulo aureo, a 'angle' grados del
// padre; cada rama son 'segments' tramos que se doblan por gnarl (azar) y upForce (> 0 sube,
// < 0 llora); 'terminal' prolonga el padre desde su punta (el eje no acaba en seco) y lengthCurve
// da la silueta (p. ej. conica). Las raices son otro nivel que sale de la base hacia abajo.
// Las hojas son tarjetas a lo largo de las ramas del ultimo nivel (tilt, gravedad, cruzadas), con
// normales mezcladas hacia un elipsoide de copa (se iluminan como un volumen) y oclusion en el
// color: mas oscuras dentro de la copa. El LOD conserva una fraccion de tarjetas y las agranda.
//
// Cambios para Kiri: tubos low poly (lados por nivel), las texturas son tarjetas de ramillete
// (CROWNCARD, NEEDLECARD...) en lugar de hojas sueltas, color oscuro->claro por AO y altura, peso
// de viento en el alfa, y planos de copa opcionales (relleno estilo PS2) para la silueta lejana.
#include "MeshHelpers.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace game {

struct CTLevel {
    int count = 6;
    bool terminal = false;
    float start = 0.4f, end = 0.9f;
    float angle = 50.0f;  // grados respecto al padre
    float length = 0.4f;  // fraccion de la longitud del padre
    std::vector<vec2> lengthCurve;  // (posicion en el padre, factor); vacia = 1
    float radius = 0.6f;  // fraccion del radio del padre donde nace
    int segments = 3;
    float gnarl = 0.3f, upForce = 0.5f, brokenChance = 0.0f;
};

struct CTTree {
    u32 seed = 1;
    // tronco
    int amount = 1;
    float spread = 1.0f, height = 4.5f, radiusBottom = 0.35f, radiusTop = 0.1f, lean = 0.6f, wobble = 0.15f;
    float flare = 0.0f, flareHeight = 0.15f, flareLobes = 0.6f, sinkDepth = 0.3f;
    int trunkSides = 6, trunkRings = 3;
    std::vector<CTLevel> levels;
    bool hasRoots = false;
    CTLevel roots;
    // follaje
    int leafCount = 12;
    bool leafTip = false, leafDouble = true;
    float leafSize = 0.6f, leafAspect = 1.0f, leafLengthInfluence = 0.0f, leafSizeVariance = 0.3f, leafStart = 0.3f;
    float leafAngle = 40.0f, leafGravity = 0.0f, canopyNormals = 0.8f, innerAO = 0.35f;
    std::vector<vec2> leafSizeCurve;
    vec3 leafOffset{0.0f};
    int leafLayer = Tex::CrownCard;
    float leafOwn = 0.0f;
    vec3 leafDark{0.1f, 0.25f, 0.1f}, leafLight{0.3f, 0.5f, 0.2f};
    int fillLayer = -1;      // planos cruzados de copa (silueta), -1 = no
    float fillScale = 0.75f;
    bool fillStanding = false;  // conifera: planos de pie de la base de la copa al apice
    bool fillLod0 = true;       // false = solo en LOD1 (de cerca se leen como laminas)
    // corteza
    vec3 bark{0.3f, 0.25f, 0.2f};
    float barkScale = 1.5f, barkOwn = 0.3f;
    float wind = 0.35f;
    int aerialRoots = 0;  // higuera de Bengala: raices que bajan de las ramas primarias al suelo
    // LOD1: niveles de rama que se dibujan, fraccion de tarjetas que se conservan
    int lodLevels = 1;
    float lodKeep = 0.35f;
};

namespace ct {

constexpr float kGolden = 2.399963229728653f;
constexpr float kGoldenConj = 0.618033988749895f;

inline u32 mix32(u32 a, u32 b) {
    u32 h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
    h ^= h >> 16; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h;
}

struct Rng {
    u32 s;
    explicit Rng(u32 seed) : s(seed ? seed : 1u) {}
    float f() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(s & 0xFFFFFFu) / 16777216.0f; }
    float range(float a, float b) { return a + (b - a) * f(); }
};

inline float curve(const std::vector<vec2>& c, float x) {
    if (c.empty()) return 1.0f;
    if (x <= c.front().x) return c.front().y;
    for (size_t i = 1; i < c.size(); ++i)
        if (x <= c[i].x) return glm::mix(c[i - 1].y, c[i].y, (x - c[i - 1].x) / std::max(c[i].x - c[i - 1].x, 1e-5f));
    return c.back().y;
}

// ruido 1D suave en [-1, 1]
inline float noise1(u32 seed, float x) {
    const float fl = std::floor(x);
    const float t = x - fl;
    const int i = int(fl);
    const float a = float(mix32(seed, u32(i)) & 0xFFFFu) / 32767.5f - 1.0f;
    const float b = float(mix32(seed, u32(i + 1)) & 0xFFFFu) / 32767.5f - 1.0f;
    return glm::mix(a, b, t * t * (3.0f - 2.0f * t));
}

struct Branch {
    std::vector<vec3> pts;
    std::vector<float> rad;
    u32 seed = 0;
    int level = 0;
    int terminal = -1;  // indice de la rama que lo prolonga
    bool isTerminal = false, broken = false, isRoot = false;

    float length() const {
        float t = 0.0f;
        for (size_t i = 1; i < pts.size(); ++i) t += glm::length(pts[i] - pts[i - 1]);
        return t;
    }
    float idx(float t) const { return glm::clamp(t, 0.0f, 1.0f) * float(pts.size() - 1); }
    int seg(float t) const { return std::min(int(idx(t)), int(pts.size()) - 2); }
    vec3 sample(float t) const { const int i = seg(t); return glm::mix(pts[i], pts[i + 1], idx(t) - float(i)); }
    float radiusAt(float t) const { const int i = seg(t); return glm::mix(rad[i], rad[i + 1], idx(t) - float(i)); }
    vec3 tangent(float t) const { const int i = seg(t); return glm::normalize(pts[i + 1] - pts[i]); }
};

inline Branch growOne(const CTLevel& L, Rng& rng, vec3 pos, vec3 dir, float r0, float step) {
    Branch br;
    br.broken = rng.f() < L.brokenChance;
    const int n = std::max(L.segments, 1);
    const float extent = br.broken ? rng.range(0.33f, 0.66f) : 1.0f;
    const float len = std::max(step, 0.01f) * extent;
    const float up = br.broken ? -std::abs(L.upForce) : L.upForce;
    for (int i = 0; i <= n; ++i) {
        const float prog = float(i) / float(n) * extent;
        br.pts.push_back(pos);
        br.rad.push_back(glm::mix(r0, r0 * 0.2f, prog));
        const vec3 rnd(rng.range(-1, 1), rng.range(-1, 1), rng.range(-1, 1));
        dir = glm::normalize(dir + (vec3(0, 1, 0) * up + rnd * L.gnarl) / float(n));
        pos += dir * len;
    }
    return br;
}

// hace crecer las ramas de 'L' sobre la rama 'pi' (se anaden al final de 'all')
inline void growBranches(std::vector<Branch>& all, size_t pi, const CTLevel& L, bool roots) {
    if (all[pi].broken) return;
    const Branch parent = all[pi];  // copia: 'all' crece
    const float step = parent.length() * L.length / float(std::max(L.segments, 1));
    for (int k = 0; k < L.count; ++k) {
        const u32 bs = mix32(parent.seed, u32(k) + 1u);
        Rng rng(bs);
        const float t = glm::mix(L.start, L.end, (float(k) + rng.f()) / float(L.count));
        const vec3 origin = parent.sample(t), tan = parent.tangent(t);
        const vec3 helper = std::abs(tan.y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0);
        const float az = float(k) * kGolden + rng.range(-0.3f, 0.3f);
        const vec3 side = glm::angleAxis(az, tan) * glm::normalize(glm::cross(tan, helper));
        const float tilt = glm::radians(L.angle);
        const vec3 dir = tan * std::cos(tilt) + side * std::sin(tilt);
        const float r0 = parent.radiusAt(t) * std::min(L.radius, 0.8f);
        const float bstep = step * curve(L.lengthCurve, t);
        if (bstep <= 0.0f) continue;
        Branch br = growOne(L, rng, origin, dir, r0, bstep);
        br.seed = bs;
        br.level = parent.level + 1;
        br.isRoot = roots;
        all.push_back(std::move(br));
    }
    if (L.terminal && !roots) {
        const u32 bs = mix32(parent.seed, 0xA5A5u);
        Rng rng(bs);
        Branch br = growOne(L, rng, parent.pts.back(), parent.tangent(1.0f), parent.rad.back(), step * curve(L.lengthCurve, 1.0f));
        br.seed = bs;
        br.level = parent.level + 1;
        br.isTerminal = true;
        all[pi].terminal = int(all.size());
        all.push_back(std::move(br));
    }
}

// tubo continuo por una polilinea (marco por transporte paralelo, normales suaves)
inline void tube(MeshBuilder& b, const std::vector<vec3>& P, const std::vector<float>& R, int sides, const CTTree* flareT, u32 seed) {
    if (P.size() < 2) return;
    sides = std::max(sides, 3);
    const size_t n = P.size();
    std::vector<vec3> T(n);
    for (size_t i = 0; i < n; ++i) {
        const vec3 d = (i + 1 < n ? P[i + 1] : P[i]) - (i > 0 ? P[i - 1] : P[i]);
        T[i] = glm::length(d) > 1e-6f ? glm::normalize(d) : vec3(0, 1, 0);
    }
    vec3 N = glm::cross(T[0], std::abs(T[0].y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0));
    N = glm::normalize(N);
    std::vector<vec3> ring((n) * size_t(sides)), nrm(ring.size());
    const float ph1 = float(seed % 628u) * 0.01f, ph2 = float((seed / 628u) % 628u) * 0.01f;
    for (size_t i = 0; i < n; ++i) {
        if (i > 0) {  // transporte paralelo
            const vec3 ax = glm::cross(T[i - 1], T[i]);
            const float s = glm::length(ax);
            if (s > 1e-6f) N = glm::angleAxis(std::atan2(s, glm::dot(T[i - 1], T[i])), ax / s) * N;
            N = glm::normalize(N - T[i] * glm::dot(N, T[i]));
        }
        const vec3 B = glm::cross(T[i], N);
        for (int k = 0; k < sides; ++k) {
            const float a = 6.2831853f * float(k) / float(sides);
            const vec3 d = N * std::cos(a) + B * std::sin(a);
            vec3 p = P[i] + d * R[i];
            if (flareT && flareT->flare > 0.0f) {  // flare con lobulos (raices que asoman)
                const float reach = flareT->height * flareT->flareHeight;
                const float s = std::min(1.0f - p.y / reach, 1.0f);
                if (s > 0.0f) {
                    const vec2 off(p.x - P[0].x, p.z - P[0].z);
                    const float ang = std::atan2(off.y, off.x);
                    const float lobe = 0.5f * (0.6f * std::sin(3.0f * ang + ph1) + 0.4f * std::sin(5.0f * ang + ph2));
                    const float grow = 1.0f + flareT->flare * s * s * s * (1.0f + 2.0f * flareT->flareLobes * lobe);
                    p.x = P[0].x + off.x * grow;
                    p.z = P[0].z + off.y * grow;
                }
            }
            ring[i * sides + k] = p;
            nrm[i * sides + k] = d;
        }
    }
    const vec4 c(b.currentColor(), b.currentWind());
    const vec4 cc[3] = {c, c, c};
    for (size_t i = 0; i + 1 < n; ++i)
        for (int k = 0; k < sides; ++k) {
            const size_t a0 = i * sides + k, a1 = i * sides + (k + 1) % sides, b0 = a0 + sides, b1 = a1 + sides;
            const vec3 outw = nrm[a0] + nrm[a1];
            auto tri = [&](size_t x, size_t y, size_t z) {
                vec3 p[3] = {ring[x], ring[y], ring[z]}, q[3] = {nrm[x], nrm[y], nrm[z]};
                if (glm::dot(glm::cross(p[1] - p[0], p[2] - p[0]), outw) < 0.0f) { std::swap(p[1], p[2]); std::swap(q[1], q[2]); }
                b.triangleEx(p, q, cc, false);
            };
            tri(a0, a1, b1);
            if (R[i + 1] > 1e-4f) tri(a0, b1, b0);
        }
}

struct Quad { vec3 base, up, right; float sizeK; };

}  // namespace ct

// Construye el arbol. lod 0 = cerca; lod 1 = solo los primeros niveles de rama, tubos de menos
// lados y una fraccion de las tarjetas, mas grandes (misma masa de copa).
inline void growCT(MeshBuilder& b, const CTTree& t, int lod) {
    using namespace ct;
    std::vector<Branch> all;
    Rng rng(t.seed);
    const float startAngle = rng.f() * 6.2831853f;
    const int rings = std::max(2, lod == 0 ? t.trunkRings : (t.trunkRings + 1) / 2);
    for (int k = 0; k < t.amount; ++k) {
        Branch tr;
        tr.seed = t.seed + u32(k);
        const float jit = k > 0 ? rng.range(-0.25f, 0.25f) : 0.0f;
        const float ang = startAngle + 6.2831853f * (float(k) + jit) / float(t.amount);
        const vec3 dirA(std::cos(ang), 0.0f, std::sin(ang));
        const vec3 base = t.amount < 2 ? vec3(0.0f) : dirA * (t.spread * t.radiusBottom / std::sin(3.14159265f / float(t.amount)));
        const vec3 leanV = dirA * t.lean;
        if (t.sinkDepth > 0.0f) { tr.pts.push_back(base - vec3(0, t.sinkDepth, 0)); tr.rad.push_back(t.radiusBottom); }
        for (int i = 0; i <= rings; ++i) {
            const float u = float(i) / float(rings);
            vec3 c = base + vec3(leanV.x * u * u, t.height * u, leanV.z * u * u);
            const float w = t.wobble * std::sin(3.14159265f * u);
            c.x += w * noise1(tr.seed, u * t.height * 0.5f);
            c.z += w * noise1(tr.seed + 77u, u * t.height * 0.5f + 100.0f);
            tr.pts.push_back(c);
            tr.rad.push_back(glm::mix(t.radiusBottom, t.radiusTop, u));
            if (i == 0 && t.flare > 0.0f && lod == 0) {  // anillos extra junto al suelo para el flare
                const vec3 nx = base + vec3(leanV.x / float(rings * rings), t.height / float(rings), leanV.z / float(rings * rings));
                for (int f = 0; f < 3; ++f) {
                    const float s = std::pow(float(f + 1) / 4.0f, 2.0f);
                    tr.pts.push_back(glm::mix(c, nx, s));
                    tr.rad.push_back(glm::mix(t.radiusBottom, glm::mix(t.radiusBottom, t.radiusTop, 1.0f / float(rings)), s));
                }
            }
        }
        all.push_back(std::move(tr));
    }
    const size_t nTrunks = all.size();
    // niveles de rama
    std::vector<size_t> parents;
    for (size_t i = 0; i < nTrunks; ++i) parents.push_back(i);
    int lastLevel = 0;
    for (size_t li = 0; li < t.levels.size(); ++li) {
        const size_t first = all.size();
        for (size_t p : parents) growBranches(all, p, t.levels[li], false);
        if (all.size() == first) break;
        parents.clear();
        for (size_t i = first; i < all.size(); ++i) parents.push_back(i);
        lastLevel = int(li) + 1;
    }
    const size_t nBranches = all.size();
    if (t.hasRoots)
        for (size_t i = 0; i < nTrunks; ++i) growBranches(all, i, t.roots, true);

    // ---- corteza: cada rama (con sus terminales encadenadas) es un tubo
    const u32 prev = b.surfaceBits();
    b.surface(Tex::Bark, t.barkScale, t.barkOwn);
    const int maxLevel = lod == 0 ? 99 : t.lodLevels;
    for (size_t i = 0; i < all.size(); ++i) {
        const Branch& br = all[i];
        if (br.isTerminal || br.level > maxLevel) continue;
        std::vector<vec3> P = br.pts;
        std::vector<float> R = br.rad;
        for (int nx = br.terminal; nx >= 0; nx = all[size_t(nx)].terminal) {
            if (all[size_t(nx)].level > maxLevel) break;
            P.insert(P.end(), all[size_t(nx)].pts.begin() + 1, all[size_t(nx)].pts.end());
            R.insert(R.end(), all[size_t(nx)].rad.begin() + 1, all[size_t(nx)].rad.end());
        }
        if (lod > 0 && P.size() > 4) {  // LOD: un punto de cada dos
            std::vector<vec3> P2; std::vector<float> R2;
            for (size_t k = 0; k < P.size(); k += 2) { P2.push_back(P[k]); R2.push_back(R[k]); }
            if ((P.size() - 1) % 2) { P2.push_back(P.back()); R2.push_back(R.back()); }
            P.swap(P2); R.swap(R2);
        }
        int sides = br.level == 0 ? t.trunkSides : (br.level == 1 ? std::max(3, t.trunkSides - 2) : 3);
        if (lod > 0) sides = std::max(3, sides - 2);
        const float tint = br.level == 0 ? 1.0f : 1.0f - 0.08f * float(br.level);
        b.color(t.bark * tint, t.wind * std::min(1.0f, 0.15f * float(br.level)));
        tube(b, P, R, sides, br.level == 0 && !br.isRoot ? &t : nullptr, br.seed);
    }

    // ---- raices aereas (extension propia): de puntos de las ramas primarias, rectas al suelo
    if (t.aerialRoots > 0) {
        std::vector<std::pair<vec3, float>> pts;
        for (size_t i = nTrunks; i < nBranches; ++i)
            if (all[i].level == 1 && !all[i].isTerminal)
                for (size_t k = 1; k < all[i].pts.size(); ++k)
                    if (all[i].pts[k].y > 2.0f) pts.push_back({all[i].pts[k], all[i].rad[k]});
        Rng ar(mix32(t.seed, 0xA11Au));
        const int n = lod == 0 ? t.aerialRoots : t.aerialRoots / 2;
        for (int i = 0; i < n && !pts.empty(); ++i) {
            const auto& pp = pts[size_t(ar.f() * float(pts.size())) % pts.size()];
            const float r = std::max(0.04f, pp.second * 0.3f);
            b.color(t.bark * 0.92f, 0.1f);
            const vec3 foot(pp.first.x * 1.03f + ar.range(-0.2f, 0.2f), -0.3f, pp.first.z * 1.03f + ar.range(-0.2f, 0.2f));
            tube(b, {pp.first, glm::mix(pp.first, foot, 0.5f) + vec3(ar.range(-0.1f, 0.1f), 0, ar.range(-0.1f, 0.1f)), foot},
                 {r, r * 1.15f, r * 1.4f}, lod == 0 ? 4 : 3, nullptr, 0u);
        }
    }
    // ---- hojas: tarjetas a lo largo de las ramas del ultimo nivel (o del tronco si no hay ramas)
    std::vector<Quad> quads;
    std::vector<size_t> tips;
    for (size_t i = 0; i < nBranches; ++i)
        if (all[i].level == lastLevel && !all[i].isRoot) tips.push_back(i);
    float longest = 0.0f;
    for (size_t i : tips) longest = std::max(longest, all[i].length());
    const float tilt0 = glm::radians(t.leafAngle);
    auto addLeaf = [&](vec3 origin, vec3 tan, float az, float size, float tilt) {
        const vec3 helper = std::abs(tan.y) > 0.9f ? vec3(1, 0, 0) : vec3(0, 1, 0);
        const vec3 side = glm::angleAxis(az, tan) * glm::normalize(glm::cross(tan, helper));
        const vec3 dir = glm::normalize(tan * std::cos(tilt) + side * std::sin(tilt));
        const quat hang = glm::slerp(quat(1, 0, 0, 0), glm::rotation(dir, vec3(0, -1, 0)), t.leafGravity);
        const vec3 up = hang * dir * size;
        const vec3 right = hang * glm::normalize(glm::cross(tan, side)) * size * t.leafAspect;
        quads.push_back({origin, up, right, size});
        if (t.leafDouble) quads.push_back({origin, up, glm::normalize(glm::cross(up, right)) * size * t.leafAspect, size});
    };
    for (size_t i : tips) {
        const Branch& br = all[i];
        if (br.broken) continue;
        Rng lr(mix32(br.seed, 0xBEEFu));
        const float infl = glm::mix(1.0f, br.length() / std::max(longest, 1e-3f), t.leafLengthInfluence);
        auto sizeAt = [&](float u) { return t.leafSize * infl * (1.0f + lr.range(-1, 1) * t.leafSizeVariance) * curve(t.leafSizeCurve, u); };
        for (int k = 0; k < t.leafCount; ++k) {
            const float u = glm::mix(t.leafStart, 1.0f, (float(k) + lr.f()) / float(t.leafCount));
            const float az = float(k) * kGolden + lr.range(-0.3f, 0.3f);
            const float s = sizeAt(u);
            if (s > 0.0f) addLeaf(br.sample(u) + t.leafOffset, br.tangent(u), az, s, tilt0);
        }
        if (t.leafTip) {
            const float s = sizeAt(1.0f);
            if (s > 0.0f) addLeaf(br.pts.back() + t.leafOffset, br.tangent(1.0f), lr.f() * 6.2831853f - 1.5708f, s, 0.0f);
        }
    }
    if (!quads.empty()) {
        vec3 lo(1e9f), hi(-1e9f);
        for (const Quad& q : quads)
            for (const vec3& p : {q.base - q.right * 0.5f, q.base + q.right * 0.5f + q.up, q.base + q.up}) { lo = glm::min(lo, p); hi = glm::max(hi, p); }
        const vec3 cen = (lo + hi) * 0.5f, radii = glm::max((hi - lo) * 0.5f, vec3(0.01f));
        auto canopyDir = [&](const vec3& p) {  // p normalizado al elipsoide
            const float l = glm::length(p);
            const vec3 outw = l > 1e-5f ? p / l : vec3(0, 1, 0);
            const float s = glm::clamp(l / 0.5f, 0.0f, 1.0f);
            return glm::normalize(glm::mix(vec3(0, 1, 0), outw, s * s * (3.0f - 2.0f * s)));
        };
        b.cardSurface(t.leafLayer, t.leafOwn);
        const int per = t.leafDouble ? 2 : 1;
        const int leaves = int(quads.size()) / per;
        const float kept = lod == 0 ? 1.0f : glm::clamp(t.lodKeep, 1.0f / float(std::max(leaves, 1)), 1.0f);
        const float scale = std::sqrt(1.0f / kept);
        for (int lf = 0; lf < leaves; ++lf) {
            if (std::fmod(float(lf) * kGoldenConj, 1.0f) >= kept) continue;
            for (int c = 0; c < per; ++c) {
                const Quad& q = quads[size_t(lf * per + c)];
                const vec3 mid = q.base + q.up * 0.5f;
                const vec3 up = q.up * scale, right = q.right * scale;
                const vec3 p[4] = {mid - right * 0.5f - up * 0.5f, mid + right * 0.5f - up * 0.5f, mid + right * 0.5f + up * 0.5f, mid - right * 0.5f + up * 0.5f};
                const vec2 uv[4] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
                vec3 fn = glm::cross(right, up);
                if (glm::length(fn) < 1e-9f) continue;
                fn = glm::normalize(fn);
                if (glm::dot(fn, canopyDir((mid - cen) / radii)) < 0.0f) fn = -fn;
                vec3 n[4];
                vec4 col[4];
                const float jit = float(mix32(t.seed, u32(lf)) & 0xFFu) / 255.0f - 0.5f;
                for (int k = 0; k < 4; ++k) {
                    const vec3 pn = (p[k] - cen) / radii;
                    n[k] = glm::normalize(glm::mix(fn, canopyDir(pn), t.canopyNormals) + vec3(0, 1e-4f, 0));
                    const float out = std::min(glm::length(pn), 1.0f);          // 0 dentro .. 1 en la piel de la copa
                    const float hy = glm::clamp(pn.y * 0.5f + 0.5f, 0.0f, 1.0f);  // 0 abajo .. 1 arriba
                    const float ao = glm::mix(t.innerAO, 1.0f, out);
                    const float k01 = glm::clamp((ao - t.innerAO) / std::max(1.0f - t.innerAO, 1e-3f) * 0.65f + hy * 0.35f + jit * 0.25f, 0.0f, 1.0f);
                    col[k] = vec4(glm::mix(t.leafDark, t.leafLight, k01) * glm::mix(0.8f, 1.0f, ao), t.wind * (0.45f + 0.55f * out));
                }
                const vec3 pa[3] = {p[0], p[1], p[2]}, na[3] = {n[0], n[1], n[2]};
                const vec4 ca[3] = {col[0], col[1], col[2]};
                const vec2 ua[3] = {uv[0], uv[1], uv[2]};
                b.triangleEx(pa, na, ca, true, ua);
                const vec3 pb[3] = {p[0], p[2], p[3]}, nb[3] = {n[0], n[2], n[3]};
                const vec4 cb[3] = {col[0], col[2], col[3]};
                const vec2 ub[3] = {uv[0], uv[2], uv[3]};
                b.triangleEx(pb, nb, cb, true, ub);
            }
        }
        // ---- planos de copa (relleno estilo PS2): tapan los huecos y dan la silueta de lejos
        if (t.fillLayer >= 0 && (lod > 0 || t.fillLod0)) {
            b.cardSurface(t.fillLayer, t.leafOwn);
            Rng fr(mix32(t.seed, 0xF111u));
            for (int k = 0; k < 3; ++k) {
                const float a = float(k) * 1.0472f + fr.f();
                if (t.fillStanding) {
                    const float y0 = lo.y - radii.y * 0.1f, y1 = hi.y + radii.y * 0.04f;
                    const vec3 right(std::cos(a) * radii.x * t.fillScale, 0.0f, std::sin(a) * radii.z * t.fillScale);
                    b.color(glm::mix(t.leafDark, t.leafLight, 0.35f), t.wind * 0.5f)
                        .card(vec3(cen.x, (y0 + y1) * 0.5f, cen.z), right, vec3(0, (y1 - y0) * 0.5f, 0), vec3(cen.x, y0, cen.z), 0.65f);
                } else {
                    const vec3 right(std::cos(a) * radii.x * t.fillScale, 0.0f, std::sin(a) * radii.z * t.fillScale);
                    b.color(glm::mix(t.leafDark, t.leafLight, 0.3f), t.wind * 0.6f)
                        .card(cen, right, vec3(0, radii.y * t.fillScale, 0), cen - vec3(0, radii.y, 0), 0.6f);
                }
            }
        }
    }
    b.surfaceBits(prev);
}

}  // namespace game
