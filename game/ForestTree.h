#pragma once
// Arboles de los bosques de Japon sobre los fustes de los pinos del mod "Beautiful Nature" del
// usuario (perfiles en assets/models/bn_trunks.txt, tools/import_bn.py).
//
//  - Fuste: el perfil del pino del mod (altura, conicidad, eje, radio del pie) rehecho como una
//    malla de anillos regulares, con el pie ensanchado en lobulos (raices que asoman).
//  - Ramas 3D (pocas) SOLDADAS al fuste: cada rama nace de una cara del fuste. Esa cara se quita
//    y sus cuatro vertices son el primer anillo de la rama (tubo de 4 lados), asi que rama y
//    fuste son la misma superficie: nada de mallas que se atraviesan. Alrededor de cada rama el
//    fuste lleva dos anillos propios, separados lo que mide la cara, para que el arranque sea
//    cuadrado y no una ranura.
//  - Follaje de la especie: coniferas con ramilletes (tarjetas curvadas a lo largo de cada rama y
//    ramilletes sueltos del fuste, a la manera del mod); frondosas con racimos de tarjetas en las
//    ramas. Normales de copa y color con oclusion: oscuro dentro, claro en la piel.
// LOD1: fuste de menos lados y anillos, ramas de menos tramos y parte de las tarjetas, mayores.
#include "MeshHelpers.h"
#include "CosmoTree.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace game {

// Anillos del fuste: (t, centro x, centro z, radio), todo en fracciones de la altura; t = 0 suelo
struct TrunkProfile {
    std::vector<vec4> rings{{0.0f, 0.0f, 0.0f, 0.019f}, {0.39f, 0.0f, 0.0f, 0.0115f}, {0.73f, 0.0f, 0.0f, 0.006f}, {1.0f, 0.0f, 0.0f, 0.0f}};
    vec4 at(float t) const {
        if (t <= rings.front().x) return rings.front();
        for (size_t i = 1; i < rings.size(); ++i)
            if (t <= rings[i].x) {
                const float k = (t - rings[i - 1].x) / std::max(rings[i].x - rings[i - 1].x, 1e-5f);
                return glm::mix(rings[i - 1], rings[i], k);
            }
        return rings.back();
    }
};

inline std::map<std::string, TrunkProfile> loadTrunkProfiles(const std::string& path) {
    std::map<std::string, TrunkProfile> out;
    std::ifstream f(path);
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream h(line);
        std::string name;
        int n = 0;
        if (!(h >> name >> n) || n < 2) continue;
        TrunkProfile p;
        p.rings.clear();
        for (int i = 0; i < n && std::getline(f, line); ++i) {
            std::istringstream r(line);
            vec4 v;
            r >> v.x >> v.y >> v.z >> v.w;
            p.rings.push_back(v);
        }
        if (int(p.rings.size()) == n) out[name] = p;
    }
    if (out.empty()) HZ_WARN("Sin perfiles de fuste (%s): se usa uno conico por defecto", path.c_str());
    return out;
}

struct ForestTree {
    u32 seed = 1;
    TrunkProfile profile;
    float height = 20.0f, girth = 1.0f;     // girth multiplica el radio del perfil
    float bend = 0.0f;                       // desplome de la punta (fraccion de la altura)
    float lean = 0.15f;                      // inclinacion (m en la punta)
    float trunkEnd = 1.0f;                   // frondosas: el fuste se cierra aqui y siguen las ramas
    int sides = 7;
    float ringStep = 0.6f;                   // m entre anillos
    float flare = 0.6f, flareHeight = 0.05f, flareLobes = 0.7f, sink = 0.5f;
    // ramas 3D
    int branches = 7;
    float branchStart = 0.45f, branchEnd = 0.9f;
    float angleBottom = 95.0f, angleTop = 70.0f;  // grados desde el eje del fuste (90 = horizontal)
    float lenBottom = 0.2f, lenTop = 0.09f;       // fraccion de la altura
    float branchCurve = 0.0f;                     // > 0 la punta sube, < 0 cae
    float gnarl = 0.15f;
    int branchSegs = 4;
    // follaje
    bool conifer = true;
    int leafLayer = Tex::NeedleCard;
    float leafOwn = 0.0f;
    vec3 leafDark{0.06f}, leafLight{0.2f};
    float innerAO = 0.5f;
    // coniferas
    int spraysPerBranch = 5;
    float sprayLen = 0.08f, sprayWidth = 0.7f, sprayDroop = 18.0f, spraySag = 0.2f;
    int fillSprays = 16;
    float fillStart = 0.42f, fillEnd = 0.97f, fillLenBottom = 0.18f, fillLenTop = 0.06f, fillDroop0 = 28.0f, fillDroop1 = 46.0f;
    // frondosas
    int clustersPerBranch = 4;
    float clusterSize = 0.12f;
    // corteza
    vec3 bark{0.3f, 0.25f, 0.2f};
    float barkScale = 1.2f, barkOwn = 0.4f;
    float wind = 0.4f, lodKeep = 0.5f;
};

namespace ft {
struct Path { std::vector<vec3> c, d; float len = 0.0f; };
inline vec3 pathAt(const Path& p, float u, vec3* dir = nullptr) {
    const float x = glm::clamp(u, 0.0f, 1.0f) * float(p.c.size() - 1);
    const int i = std::min(int(x), int(p.c.size()) - 2);
    const float k = x - float(i);
    if (dir) *dir = glm::normalize(glm::mix(p.d[size_t(i)], p.d[size_t(i) + 1], k));
    return glm::mix(p.c[size_t(i)], p.c[size_t(i) + 1], k);
}
// triangulo con la cara hacia 'outw'
inline void triOut(MeshBuilder& b, vec3 p0, vec3 p1, vec3 p2, vec3 n0, vec3 n1, vec3 n2, vec4 c0, vec4 c1, vec4 c2, const vec3& outw) {
    if (glm::dot(glm::cross(p1 - p0, p2 - p0), outw) < 0.0f) { std::swap(p1, p2); std::swap(n1, n2); std::swap(c1, c2); }
    const vec3 p[3] = {p0, p1, p2}, n[3] = {n0, n1, n2};
    const vec4 c[3] = {c0, c1, c2};
    b.triangleEx(p, n, c, false);
}
}  // namespace ft

inline void growForest(MeshBuilder& b, const ForestTree& t, int lod) {
    using namespace ct;
    using namespace ft;
    const float H = t.height;
    const vec3 up(0, 1, 0);
    Rng rng(t.seed);
    const int N = lod == 0 ? std::max(t.sides, 4) : std::max(4, t.sides - 2);
    const float step = lod == 0 ? t.ringStep : t.ringStep * 2.0f;
    const float leanAz = rng.f() * 6.2831853f, bendAz = rng.f() * 6.2831853f;
    const vec3 leanD(std::cos(leanAz), 0.0f, std::sin(leanAz)), bendD(std::cos(bendAz), 0.0f, std::sin(bendAz));
    const vec3 bendS = glm::cross(up, bendD);
    const vec4 base = t.profile.at(0.0f);
    auto center = [&](float tt) {
        const float u = glm::clamp(tt, 0.0f, 1.0f);
        const vec4 p = t.profile.at(u);
        return vec3((p.y - base.y) * H, tt * H, (p.z - base.z) * H) + leanD * (t.lean * u * u) +
               bendD * (t.bend * H * u * u) + bendS * (0.3f * t.bend * H * std::sin(4.712389f * u) * u);
    };
    auto radius = [&](float tt) { return std::max(t.profile.at(glm::clamp(tt, 0.0f, 1.0f)).w * H * t.girth, tt >= 0.999f ? 0.0f : 0.015f); };
    auto axisDir = [&](float tt) { return glm::normalize(center(tt + 0.01f) - center(tt - 0.01f)); };
    const float ph1 = float(t.seed % 628u) * 0.01f, ph2 = float((t.seed / 7u) % 628u) * 0.01f;
    auto flareK = [&](float tt, float a) {
        const float s = 1.0f - tt / std::max(t.flareHeight, 1e-3f);
        if (s <= 0.0f) return 1.0f;
        const float lobe = 0.5f * (0.6f * std::sin(3.0f * a + ph1) + 0.4f * std::sin(5.0f * a + ph2));
        return 1.0f + t.flare * s * s * s * (1.0f + 2.0f * t.flareLobes * lobe);
    };
    auto trunkWind = [&](float y) { return t.wind * 0.12f * glm::clamp(y / H, 0.0f, 1.0f); };
    const float topT = t.trunkEnd;

    // ---- ramas: altura, lado del fuste y anillos propios
    struct Slot { float t0, t1, tm; int k; float az; int ring = -1; };
    std::vector<Slot> slots;
    const float azStep = 6.2831853f / float(N);
    const float az0 = rng.f() * 6.2831853f;
    for (int i = 0; i < t.branches; ++i) {
        Rng br(mix32(t.seed, u32(i) * 13u + 5u));
        float tm = glm::mix(t.branchStart, t.branchEnd, (float(i) + 0.5f + br.range(-0.3f, 0.3f)) / float(std::max(t.branches, 1)));
        if (tm >= topT - 0.03f) continue;
        const float az = az0 + float(i) * kGolden + br.range(-0.3f, 0.3f);
        const float w = 6.2831853f * radius(tm) / float(N);
        float half = 0.5f * w / H;
        bool ok = false;
        for (int tries = 0; tries < 4 && !ok; ++tries) {
            ok = true;
            for (const Slot& s : slots)
                if (tm - half < s.t1 + half * 0.6f && tm + half > s.t0 - half * 0.6f) { ok = false; tm = s.t1 + half * 1.7f; break; }
            if (tm >= topT - 0.03f) { ok = false; break; }
        }
        if (!ok) continue;
        const float wr = 6.2831853f * radius(tm) / float(N);
        half = 0.5f * wr / H;
        int k = int(std::floor(std::fmod(std::fmod(az, 6.2831853f) + 6.2831853f, 6.2831853f) / azStep)) % N;
        slots.push_back({tm - half, tm + half, tm, k, az});
    }
    // ---- anillos: uniformes + los dos de cada rama (los uniformes cercanos se quitan)
    std::vector<float> ringT;
    for (float y = -t.sink; y < topT * H - 1e-3f; y += step) {
        const float tt = y / H;
        bool nearSlot = false;
        for (const Slot& s : slots)
            if (tt > s.t0 - (s.t1 - s.t0) * 0.6f && tt < s.t1 + (s.t1 - s.t0) * 0.6f) nearSlot = true;
        if (!nearSlot) ringT.push_back(tt);
    }
    if (lod == 0 && t.flare > 0.0f)  // anillos extra junto al suelo para los lobulos del pie
        for (float tt : {t.flareHeight * 0.25f, t.flareHeight * 0.55f}) ringT.push_back(tt);
    for (const Slot& s : slots) { ringT.push_back(s.t0); ringT.push_back(s.t1); }
    ringT.push_back(topT);
    std::sort(ringT.begin(), ringT.end());
    ringT.erase(std::unique(ringT.begin(), ringT.end(), [&](float a, float c) { return std::abs(a - c) * H < 0.02f; }), ringT.end());
    for (Slot& s : slots)
        for (size_t i = 0; i + 1 < ringT.size(); ++i)
            if (std::abs(ringT[i] - s.t0) * H < 0.03f) s.ring = int(i);
    const int R = int(ringT.size());
    std::vector<vec3> V(size_t(R) * N), Nn(size_t(R) * N);
    std::vector<vec4> C(size_t(R) * N);
    for (int i = 0; i < R; ++i) {
        const float tt = ringT[size_t(i)];
        const vec3 c = center(tt);
        const float r = (i == R - 1 && topT >= 0.999f) ? 0.0f : radius(tt);
        const float slope = (radius(tt + 0.01f) - radius(tt - 0.01f)) / (0.02f * H);
        for (int k = 0; k < N; ++k) {
            const float a = float(k) * azStep;
            const vec3 d(std::cos(a), 0.0f, std::sin(a));
            const size_t id = size_t(i) * N + k;
            V[id] = c + d * (r * flareK(tt, a));
            Nn[id] = glm::normalize(d - up * slope);
            const float ao = glm::mix(0.72f, 1.0f, glm::clamp(tt * 6.0f, 0.0f, 1.0f));
            C[id] = vec4(t.bark * ao, trunkWind(V[id].y));
        }
    }
    const u32 prevBits = b.surfaceBits();
    b.surface(Tex::Bark, t.barkScale, t.barkOwn);
    auto isSlot = [&](int i, int k) {
        for (const Slot& s : slots)
            if (s.ring == i && s.k == k) return true;
        return false;
    };
    for (int i = 0; i + 1 < R; ++i)
        for (int k = 0; k < N; ++k) {
            if (isSlot(i, k)) continue;
            const int k1 = (k + 1) % N;
            const size_t a = size_t(i) * N + k, bb = size_t(i) * N + k1, c = size_t(i + 1) * N + k1, d = size_t(i + 1) * N + k;
            const vec3 outw = Nn[a] + Nn[bb];
            triOut(b, V[a], V[bb], V[c], Nn[a], Nn[bb], Nn[c], C[a], C[bb], C[c], outw);
            triOut(b, V[a], V[c], V[d], Nn[a], Nn[c], Nn[d], C[a], C[c], C[d], outw);
        }
    if (topT < 0.999f) {  // frondosas: el fuste se cierra en un cono corto
        const vec3 apex = center(topT) + axisDir(topT) * (radius(topT) * 2.5f);
        const vec4 ca(t.bark, trunkWind(apex.y));
        for (int k = 0; k < N; ++k) {
            const size_t a = size_t(R - 1) * N + k, bb = size_t(R - 1) * N + (k + 1) % N;
            triOut(b, V[a], V[bb], apex, Nn[a], Nn[bb], up, C[a], C[bb], ca, Nn[a] + Nn[bb] + up);
        }
    }
    // ---- ramas soldadas: la cara (ring, k) es el arranque
    std::vector<Path> paths;
    std::vector<float> pathT;
    const int segs = lod == 0 ? std::max(t.branchSegs, 2) : std::max(2, t.branchSegs / 2);
    const float sx[4] = {-1, 1, 1, -1}, sy[4] = {-1, -1, 1, 1};
    for (const Slot& s : slots) {
        if (s.ring < 0) continue;
        const int i = s.ring, k = s.k, k1 = (s.k + 1) % N;
        const size_t ids[4] = {size_t(i) * N + k, size_t(i) * N + k1, size_t(i + 1) * N + k1, size_t(i + 1) * N + k};
        vec3 Q[4], QN[4];
        vec4 QC[4];
        for (int m = 0; m < 4; ++m) { Q[m] = V[ids[m]]; QN[m] = Nn[ids[m]]; QC[m] = C[ids[m]]; }
        const vec3 q = (Q[0] + Q[1] + Q[2] + Q[3]) * 0.25f;
        vec3 U = glm::normalize(Q[1] - Q[0]), W = glm::normalize(Q[3] - Q[0]);
        vec3 n0 = glm::normalize(glm::cross(U, W));
        if (glm::dot(n0, q - center(s.tm)) < 0.0f) n0 = -n0;
        const float r0 = 0.5f * std::min(glm::length(Q[1] - Q[0]), glm::length(Q[3] - Q[0]));
        const float hRel = glm::clamp((s.tm - t.branchStart) / std::max(t.branchEnd - t.branchStart, 1e-3f), 0.0f, 1.0f);
        const float alpha = glm::radians(glm::mix(t.angleBottom, t.angleTop, hRel));
        const vec3 T = axisDir(s.tm);
        Rng br(mix32(t.seed, u32(s.k) * 31u + u32(s.ring) * 7u));
        const float L = H * glm::mix(t.lenBottom, t.lenTop, hRel) * br.range(0.8f, 1.15f);
        vec3 dir = glm::normalize(T * std::cos(alpha) + n0 * std::sin(alpha));
        Path P;
        P.c.push_back(q);
        P.d.push_back(dir);
        std::vector<float> rr{r0};
        const float collar = std::max(r0 * 1.1f, L * 0.06f);
        vec3 c = q + dir * collar;
        P.c.push_back(c);
        P.d.push_back(dir);
        rr.push_back(r0 * 0.72f);
        const float segLen = (L - collar) / float(segs);
        for (int j = 1; j <= segs; ++j) {
            const vec3 rnd(br.range(-1, 1), br.range(-1, 1), br.range(-1, 1));
            dir = glm::normalize(dir + (up * t.branchCurve + rnd * t.gnarl) / float(segs));
            c += dir * segLen;
            P.c.push_back(c);
            P.d.push_back(dir);
            rr.push_back(glm::mix(r0 * 0.62f, r0 * 0.12f, float(j) / float(segs)));
        }
        P.len = L;
        // anillos de la rama: el 0 son los vertices de la cara del fuste
        std::vector<std::array<vec3, 4>> ring(P.c.size());
        std::vector<std::array<vec3, 4>> rn(P.c.size());
        std::vector<vec4> rc(P.c.size());
        const float w0 = (QC[0].w + QC[1].w + QC[2].w + QC[3].w) * 0.25f;
        for (int m = 0; m < 4; ++m) { ring[0][size_t(m)] = Q[m]; rn[0][size_t(m)] = QN[m]; }
        vec3 Uj = U, Wj = W;
        for (size_t j = 1; j < P.c.size(); ++j) {
            const vec3 dj = P.d[j];
            vec3 Un = Uj - dj * glm::dot(Uj, dj);
            Un = glm::length(Un) > 1e-4f ? glm::normalize(Un) : glm::normalize(glm::cross(dj, Wj));
            vec3 Wn = glm::cross(dj, Un);
            if (glm::dot(Wn, Wj) < 0.0f) Wn = -Wn;
            Uj = Un; Wj = Wn;
            for (int m = 0; m < 4; ++m) {
                const vec3 o = (Uj * sx[m] + Wj * sy[m]) * rr[j];
                ring[j][size_t(m)] = P.c[j] + o;
                rn[j][size_t(m)] = glm::normalize(o);
            }
            rc[j] = vec4(t.bark * 0.92f, w0 + t.wind * 0.55f * float(j) / float(P.c.size() - 1));
        }
        for (size_t j = 0; j + 1 < P.c.size(); ++j)
            for (int m = 0; m < 4; ++m) {
                const int m1 = (m + 1) % 4;
                const vec4 c0 = j == 0 ? QC[m] : rc[j], c1 = j == 0 ? QC[m1] : rc[j];
                const vec3 mid = (ring[j][size_t(m)] + ring[j][size_t(m1)] + ring[j + 1][size_t(m)] + ring[j + 1][size_t(m1)]) * 0.25f;
                const vec3 outw = mid - (P.c[j] + P.c[j + 1]) * 0.5f;
                triOut(b, ring[j][size_t(m)], ring[j][size_t(m1)], ring[j + 1][size_t(m1)], rn[j][size_t(m)], rn[j][size_t(m1)],
                       rn[j + 1][size_t(m1)], c0, c1, rc[j + 1], outw);
                triOut(b, ring[j][size_t(m)], ring[j + 1][size_t(m1)], ring[j + 1][size_t(m)], rn[j][size_t(m)], rn[j + 1][size_t(m1)],
                       rn[j + 1][size_t(m)], c0, rc[j + 1], rc[j + 1], outw);
            }
        const size_t last = P.c.size() - 1;
        const vec3 tip = P.c[last] + P.d[last] * (rr[last] * 3.0f);
        for (int m = 0; m < 4; ++m) {
            const int m1 = (m + 1) % 4;
            triOut(b, ring[last][size_t(m)], ring[last][size_t(m1)], tip, rn[last][size_t(m)], rn[last][size_t(m1)], P.d[last], rc[last],
                   rc[last], rc[last], ring[last][size_t(m)] + ring[last][size_t(m1)] - P.c[last] * 2.0f);
        }
        paths.push_back(std::move(P));
        pathT.push_back(hRel);
    }

    // ---- follaje
    struct Card { vec3 o, dir, side, face; float L, W, sag, cup, hRel; int grid; bool standing; };
    std::vector<Card> cards;
    const float kept = lod == 0 ? 1.0f : glm::clamp(t.lodKeep, 0.1f, 1.0f);
    const float grow = lod == 0 ? 1.0f : 1.0f / std::sqrt(kept);
    auto flatCard = [&](const vec3& o, const vec3& d, float L, float roll, float hRel, float sag) {
        vec3 side = glm::cross(up, d);
        side = glm::length(side) > 1e-4f ? glm::normalize(side) : vec3(1, 0, 0);
        side = glm::angleAxis(roll, d) * side;
        vec3 face = glm::normalize(glm::cross(side, d));
        if (face.y < 0.0f) face = -face;
        cards.push_back({o, d, side, face, L, L * t.sprayWidth, sag, 0.1f, hRel, 2, false});
    };
    if (t.conifer) {
        // ramilletes a lo largo de cada rama 3D (alternos, hacia delante) y uno en la punta
        for (size_t p = 0; p < paths.size(); ++p) {
            const Path& P = paths[p];
            Rng sr(mix32(t.seed, u32(p) * 101u + 9u));
            for (int s = 0; s < t.spraysPerBranch; ++s) {
                const float u = glm::mix(0.3f, 0.92f, (float(s) + 0.5f) / float(t.spraysPerBranch));
                vec3 d;
                const vec3 o = pathAt(P, u, &d);
                const vec3 side = glm::normalize(glm::cross(up, d) + vec3(1e-4f, 0, 0));
                const float beta = glm::radians(sr.range(35.0f, 60.0f)) * ((s & 1) ? 1.0f : -1.0f);
                const float droop = glm::radians(t.sprayDroop + sr.range(-8.0f, 8.0f));
                vec3 sd = glm::normalize(d * std::cos(beta) + side * std::sin(beta));
                sd = glm::normalize(sd - up * std::tan(droop) * 0.5f);
                flatCard(o, sd, H * t.sprayLen * (1.0f - 0.35f * u) * sr.range(0.85f, 1.15f), sr.range(-0.4f, 0.4f), pathT[p], t.spraySag);
            }
            vec3 d;
            const vec3 o = pathAt(P, 0.97f, &d);
            flatCard(o, glm::normalize(d - up * 0.15f), H * t.sprayLen * 0.9f, sr.range(-0.3f, 0.3f), pathT[p], t.spraySag);
        }
        // ramilletes del fuste (la tecnica de los pinos del mod): verticilos de 4, girados en
        // espiral, de largo conico, que cierran la copa entre las ramas 3D
        Rng fr(mix32(t.seed, 0xF1F1u));
        const int whorls = std::max(1, t.fillSprays / 4);
        for (int k = 0; k < whorls * 4; ++k) {
            const int w = k / 4, q = k % 4;
            const float hRel = (float(w) + 0.5f + fr.range(-0.35f, 0.35f)) / float(whorls);
            const float tt = glm::mix(t.fillStart, t.fillEnd, glm::clamp(hRel, 0.0f, 1.0f));
            const float az = az0 + 1.3f + float(w) * kGolden + float(q) * 1.5708f + fr.range(-0.35f, 0.35f);
            const vec3 out(std::cos(az), 0.0f, std::sin(az));
            const float droop = glm::radians(glm::mix(t.fillDroop0, t.fillDroop1, hRel) + fr.range(-6.0f, 6.0f));
            const vec3 d = glm::normalize(out * std::cos(droop) - up * std::sin(droop));
            const float L = H * glm::mix(t.fillLenBottom, t.fillLenTop, hRel) * fr.range(0.85f, 1.15f);
            flatCard(center(tt) + out * (radius(tt) * 0.9f), d, L, fr.range(-0.5f, 0.5f), hRel, t.spraySag * 1.2f);
        }
        // guia: dos ramilletes de pie en la punta
        const float Lg = H * std::max(t.fillLenTop, 0.04f) * 1.2f;
        const vec3 top = center(t.fillEnd);
        for (int k = 0; k < 2; ++k) {
            const float a = az0 + 1.5708f * float(k);
            const vec3 side(std::cos(a), 0.0f, std::sin(a));
            cards.push_back({top, up, side, glm::normalize(glm::cross(side, up)), Lg, Lg * 0.6f, 0.0f, 0.0f, 1.0f, 1, true});
        }
    } else {
        // frondosas: racimos (una tarjeta tumbada y dos cruzadas de pie) por las ramas
        for (size_t p = 0; p < paths.size(); ++p) {
            const Path& P = paths[p];
            Rng cr(mix32(t.seed, u32(p) * 59u + 3u));
            for (int s = 0; s < t.clustersPerBranch; ++s) {
                const float u = glm::mix(0.38f, 1.0f, float(s) / float(std::max(t.clustersPerBranch - 1, 1)));
                vec3 d;
                vec3 o = pathAt(P, u, &d);
                o += vec3(cr.range(-1, 1), cr.range(-0.3f, 0.6f), cr.range(-1, 1)) * (H * t.clusterSize * 0.3f);
                const float sz = H * t.clusterSize * cr.range(0.8f, 1.2f) * (0.75f + 0.25f * u);
                const float a = cr.f() * 6.2831853f;
                const vec3 s1(std::cos(a), 0.0f, std::sin(a)), s2(-std::sin(a), 0.0f, std::cos(a));
                cards.push_back({o - s1 * (sz * 0.5f), s1, s2, up, sz, sz, 0.08f, 0.15f, pathT[p], 2, false});    // tumbada
                cards.push_back({o - up * (sz * 0.45f), up, s1, s2, sz, sz, 0.0f, 0.0f, pathT[p], 1, true});      // de pie
                cards.push_back({o - up * (sz * 0.45f), up, s2, s1, sz, sz, 0.0f, 0.0f, pathT[p], 1, true});
            }
        }
        // remate sobre el fuste
        const vec3 o = center(topT) + up * (H * t.clusterSize * 0.5f);
        const float sz = H * t.clusterSize * 1.2f;
        cards.push_back({o - vec3(sz * 0.5f, 0, 0), vec3(1, 0, 0), vec3(0, 0, 1), up, sz, sz, 0.08f, 0.15f, 1.0f, 2, false});
    }
    if (!cards.empty()) {
        vec3 lo(1e9f), hi(-1e9f);
        for (const Card& c : cards) { lo = glm::min(lo, glm::min(c.o, c.o + c.dir * c.L)); hi = glm::max(hi, glm::max(c.o, c.o + c.dir * c.L)); }
        const vec3 cen = (lo + hi) * 0.5f, radii = glm::max((hi - lo) * 0.5f, vec3(0.5f));
        b.cardSurface(t.leafLayer, t.leafOwn);
        for (size_t ci = 0; ci < cards.size(); ++ci) {
            if (lod > 0 && std::fmod(float(ci) * kGoldenConj + 0.21f, 1.0f) >= kept) continue;
            const Card& cd = cards[ci];
            const int n = lod == 0 ? cd.grid : 1;
            const float L = cd.L * grow, W = cd.W * grow;
            const vec3 org = cd.standing ? cd.o - cd.dir * (L - cd.L) * 0.5f : cd.o;
            std::vector<vec3> pos(size_t(n + 1) * 3), nrm(pos.size());
            std::vector<vec4> col(pos.size());
            std::vector<vec2> uv(pos.size());
            const float jit = float(mix32(t.seed, u32(ci)) & 0xFFu) / 255.0f - 0.5f;
            for (int i = 0; i <= n; ++i) {
                const float s = float(i) / float(n);
                for (int j = 0; j < 3; ++j) {
                    const float w = float(j - 1);
                    const vec3 p = org + cd.dir * (L * s) - up * (cd.sag * L * s * s) + cd.side * (w * W * 0.5f) + cd.face * (cd.cup * W * std::abs(w));
                    const size_t id = size_t(i) * 3 + size_t(j);
                    pos[id] = p;
                    const vec3 pn = (p - cen) / radii;
                    const float l = glm::length(pn);
                    vec3 outw = l > 1e-4f ? pn / l : up;
                    if (t.conifer) {  // copa conica: hacia fuera desde el eje y hacia arriba
                        const vec3 ax = center(glm::clamp(p.y / H, 0.0f, 1.0f));
                        vec3 radial(p.x - ax.x, 0.0f, p.z - ax.z);
                        radial = glm::length(radial) > 1e-4f ? glm::normalize(radial) : vec3(0);
                        outw = glm::normalize(radial + up * 0.6f);
                    }
                    vec3 fn = cd.face;
                    if (glm::dot(fn, outw) < 0.0f) fn = -fn;
                    nrm[id] = glm::normalize(glm::mix(fn, outw, 0.6f) + vec3(0, 1e-4f, 0));
                    const float out = std::min(l, 1.0f), hy = glm::clamp(pn.y * 0.5f + 0.5f, 0.0f, 1.0f);
                    const float ao = glm::mix(t.innerAO, 1.0f, out);
                    const float k01 = glm::clamp(0.45f * out + 0.3f * hy + 0.25f * s + jit * 0.25f, 0.0f, 1.0f);
                    col[id] = vec4(glm::mix(t.leafDark, t.leafLight, k01) * glm::mix(0.8f, 1.0f, ao), t.wind * (0.35f + 0.65f * out));
                    uv[id] = cd.standing ? vec2(0.5f + w * 0.5f, 1.0f - s) : vec2(s, 0.5f + w * 0.5f);
                }
            }
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < 2; ++j) {
                    const size_t a = size_t(i) * 3 + size_t(j), bb = a + 1, c = a + 3, d = a + 4;
                    const vec3 pa[3] = {pos[a], pos[bb], pos[d]}, na[3] = {nrm[a], nrm[bb], nrm[d]};
                    const vec4 ca[3] = {col[a], col[bb], col[d]};
                    const vec2 ua[3] = {uv[a], uv[bb], uv[d]};
                    b.triangleEx(pa, na, ca, true, ua);
                    const vec3 pb[3] = {pos[a], pos[d], pos[c]}, nb[3] = {nrm[a], nrm[d], nrm[c]};
                    const vec4 cb[3] = {col[a], col[d], col[c]};
                    const vec2 ub[3] = {uv[a], uv[d], uv[c]};
                    b.triangleEx(pb, nb, cb, true, ub);
                }
        }
    }
    b.surfaceBits(prevBits);
}

// Pieza del techo de hojas de los bosques densos (como el de Shadow of the Colossus): una lamina
// de 'size' m a 'height' m del suelo, abombada y caida en los bordes, con la textura CANOPY (masa
// de hojas vista desde abajo, con huecos). Las piezas se solapan con giro aleatorio. Solo tiene
// la cara de abajo: desde el aire se ve a traves de ella y quedan las copas de los arboles.
inline void growCanopyTile(MeshBuilder& b, float size, float height, u32 seed, int lod, const vec3& tint) {
    const int n = lod == 0 ? 4 : 2;
    ct::Rng r(seed);
    const float ph = r.f() * 6.283f;
    const u32 prev = b.surfaceBits();
    b.cardSurface(Tex::Canopy, 0.0f);
    auto P = [&](int i, int j) {
        const float u = float(i) / float(n), v = float(j) / float(n);
        const float x = (u - 0.5f) * size, z = (v - 0.5f) * size;
        const float e = std::max(std::abs(u - 0.5f), std::abs(v - 0.5f)) * 2.0f;
        const float y = height + size * (0.05f * std::sin(u * 5.0f + ph) * std::sin(v * 4.0f - ph) - 0.2f * e * e);
        return vec3(x, y, z);
    };
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            const vec3 p[4] = {P(i, j), P(i + 1, j), P(i + 1, j + 1), P(i, j + 1)};
            const vec2 uv[4] = {{float(i) / n, float(j) / n}, {float(i + 1) / n, float(j) / n}, {float(i + 1) / n, float(j + 1) / n},
                                {float(i) / n, float(j + 1) / n}};
            vec3 nn[4];
            vec4 cc[4];
            for (int k = 0; k < 4; ++k) {
                nn[k] = glm::normalize(vec3(p[k].x, size * 0.6f, p[k].z));
                const float e = glm::length(vec2(p[k].x, p[k].z)) / (size * 0.7f);
                cc[k] = vec4(tint * glm::mix(1.0f, 0.8f, glm::clamp(e, 0.0f, 1.0f)), 0.06f);
            }
            for (const auto& tr : {std::array<int, 3>{0, 1, 2}, std::array<int, 3>{0, 2, 3}}) {
                int i0 = tr[0], i1 = tr[1], i2 = tr[2];
                if (glm::cross(p[i1] - p[i0], p[i2] - p[i0]).y > 0.0f) std::swap(i1, i2);  // cara hacia abajo: visible desde abajo
                const vec3 pa[3] = {p[i0], p[i1], p[i2]}, na[3] = {nn[i0], nn[i1], nn[i2]};
                const vec4 ca[3] = {cc[i0], cc[i1], cc[i2]};
                const vec2 ua[3] = {uv[i0], uv[i1], uv[i2]};
                b.triangleEx(pa, na, ca, false, ua);
            }
        }
    b.surfaceBits(prev);
}

}  // namespace game
