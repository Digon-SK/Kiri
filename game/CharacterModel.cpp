#include "CharacterModel.h"
#include "MeshHelpers.h"
#include "Samurai.h"
#include <cstring>
#include <map>
#include <unordered_map>

// Modelado al modo de ICO: una piel lisa y continua de pocos poligonos, normales suaves, y el detalle
// (cara, mechones, pliegues, vetas de la madera) pintado en un atlas de 256 px por UV
// (tools/bake_character.py pinta el atlas con este mismo mapeado). Proporciones de chico delgado:
// cuello fino, hombros caidos, brazos largos; kimono negro hasta los tobillos con mangas de campana
// que cuelgan del hombro, cuello cruzado con la linea blanca del kimono interior, geta con tira roja
// y pelo negro abundante en mechones gruesos.
namespace game {

namespace {
constexpr u32 bP = u32(HumanBone::Pelvis), bT = u32(HumanBone::Torso), bH = u32(HumanBone::Head);
constexpr u32 bUAL = u32(HumanBone::UpperArmL), bFAL = u32(HumanBone::ForeArmL), bUAR = u32(HumanBone::UpperArmR),
              bFAR = u32(HumanBone::ForeArmR);
constexpr u32 bTHL = u32(HumanBone::ThighL), bSHL = u32(HumanBone::ShinL), bFTL = u32(HumanBone::FootL);
constexpr u32 bTHR = u32(HumanBone::ThighR), bSHR = u32(HumanBone::ShinR), bFTR = u32(HumanBone::FootR);

// --- Atlas (pixeles de 256; tools/bake_character.py usa las mismas regiones)
struct Rect {
    float x0, y0, x1, y1;
    // (s, t) en 0..1 dentro de la region, con 2 px de margen (los mips no mezclan regiones)
    vec2 at(float s, float t) const {
        return {(x0 + 2.0f + (x1 - x0 - 4.0f) * glm::clamp(s, 0.0f, 1.0f)) / 256.0f,
                (y0 + 2.0f + (y1 - y0 - 4.0f) * glm::clamp(t, 0.0f, 1.0f)) / 256.0f};
    }
};
constexpr Rect rHead{0, 0, 128, 128}, rHair{128, 0, 256, 96}, rTorso{0, 128, 128, 176}, rSkirt{0, 176, 128, 256},
               rSleeve{128, 96, 256, 192}, rSkin{128, 192, 192, 256}, rObi{192, 192, 256, 208}, rInner{192, 208, 256, 224},
               rWood{192, 224, 256, 244}, rThong{192, 244, 256, 256};
// Cabeza: u = 0.5 delante; el angulo lateral se reparte con potencia 0.5 (mas texeles para la cara)
constexpr float kFacePow = 0.5f;
float headU(float alpha) {  // alpha en -pi..pi (0 = delante, + = derecha del personaje)
    const float a = glm::clamp(std::abs(alpha) / kPi, 0.0f, 1.0f);
    return 0.5f + 0.5f * (alpha < 0.0f ? -1.0f : 1.0f) * std::pow(a, kFacePow);
}

// v por tramos: la franja de la cara (theta 1.1..2.3) se lleva el 65 % de la altura
float headV(float th) {
    if (th < 1.1f) return 0.20f * th / 1.1f;
    if (th < 2.3f) return 0.20f + 0.65f * (th - 1.1f) / 1.2f;
    return 0.85f + 0.15f * (th - 2.3f) / (kPi - 2.3f);
}

// Pesos de un vertice: dos huesos y el peso del segundo
struct Wt {
    u32 a = 0, b = 0;
    float wb = 0.0f;
};
Wt one(u32 b) { return {b, b, 0.0f}; }
// De una lista de (hueso, peso) se quedan los dos mayores
Wt mixW(std::initializer_list<std::pair<u32, float>> list) {
    std::pair<u32, float> best[2] = {{0u, -1.0f}, {0u, -1.0f}};
    for (const auto& e : list) {
        if (e.second > best[0].second) {
            best[1] = best[0];
            best[0] = e;
        } else if (e.second > best[1].second) {
            best[1] = e;
        }
    }
    if (best[1].second <= 1e-4f) return one(best[0].first);
    return {best[0].first, best[1].first, best[1].second / (best[0].second + best[1].second)};
}

// Superficie del atlas: own = 1 -> el color es el de la textura (piel, cara, pelo, madera);
// own = 0 -> la textura es detalle neutro (gris medio) sobre el color del vertice (telas tenidas)
u32 atlasBits(float own) {
    return (u32(Tex::Character + 1) & 255u) | (16u << 8) | (u32(glm::clamp(own, 0.0f, 1.0f) * 255.0f + 0.5f) << 16);
}

// Malla con pesos y UV por vertice; normales suaves al final (soldadas en las costuras de UV)
struct SkinMesh {
    struct V {
        vec3 p, c;
        Wt w;
        vec2 uv;
        u32 surf = 0;
        vec3 n{0.0f};
        bool fixedN = false;
    };
    std::vector<V> v;
    std::vector<u32> idx;
    u32 surf = 0;  // superficie de lo que se anade

    u32 add(const vec3& p, const vec3& c, const Wt& w, const vec2& uv) {
        v.push_back({p, c, w, uv, surf});
        return u32(v.size() - 1);
    }
    u32 addN(const vec3& p, const vec3& n, const vec3& c, const Wt& w, const vec2& uv) {
        v.push_back({p, c, w, uv, surf, n, true});
        return u32(v.size() - 1);
    }
    void tri(u32 a, u32 b, u32 c, const vec3& outward) {
        const vec3 n = glm::cross(v[b].p - v[a].p, v[c].p - v[a].p);
        if (glm::dot(n, n) < 1e-14f) return;
        if (glm::dot(n, outward) < 0.0f) std::swap(b, c);
        idx.insert(idx.end(), {a, b, c});
    }
    void quad(u32 a, u32 b, u32 c, u32 d, const vec3& outward) {
        tri(a, b, c, outward);
        tri(a, c, d, outward);
    }
    vec3 centroid(const std::vector<u32>& r) const {
        vec3 c(0.0f);
        for (u32 i : r) c += v[i].p;
        return c / float(r.size());
    }
    // Banda entre dos anillos con costura (el ultimo punto repite el primero)
    void band(const std::vector<u32>& r0, const std::vector<u32>& r1, bool inward = false) {
        const vec3 axis = (centroid(r0) + centroid(r1)) * 0.5f;
        for (size_t i = 0; i + 1 < r0.size(); ++i) {
            const vec3 mid = (v[r0[i]].p + v[r0[i + 1]].p + v[r1[i]].p + v[r1[i + 1]].p) * 0.25f;
            const vec3 out = mid - axis;
            quad(r0[i], r0[i + 1], r1[i + 1], r1[i], inward ? -out : out);
        }
    }
    void fan(const std::vector<u32>& r, u32 center, const vec3& outward) {
        for (size_t i = 0; i + 1 < r.size(); ++i) tri(r[i], r[i + 1], center, outward);
    }
    void loft(const std::vector<std::vector<u32>>& rings, bool inward = false) {
        for (size_t k = 0; k + 1 < rings.size(); ++k) band(rings[k], rings[k + 1], inward);
    }
    // Caja de caras planas; cada cara cubre la region 'uvr' entera
    void box(const vec3& c, const vec3& half, const mat3& axes, const vec3& col, const Wt& w, const Rect& uvr) {
        for (int f = 0; f < 6; ++f) {
            const int ax = f / 2;
            const float s = (f & 1) ? 1.0f : -1.0f;
            const vec3 n = axes[ax] * s;
            const vec3 u = axes[(ax + 1) % 3] * half[(ax + 1) % 3], t = axes[(ax + 2) % 3] * half[(ax + 2) % 3];
            const vec3 fc = c + n * half[ax];
            const u32 a = addN(fc - u - t, n, col, w, uvr.at(0, 0)), b = addN(fc + u - t, n, col, w, uvr.at(1, 0)),
                      cc = addN(fc + u + t, n, col, w, uvr.at(1, 1)), d = addN(fc - u + t, n, col, w, uvr.at(0, 1));
            quad(a, b, cc, d, n);
        }
    }
    void beam(const vec3& a, const vec3& b, float w, float h, const vec3& col, const Wt& wt, const Rect& uvr) {
        const vec3 d = b - a;
        const float len = glm::length(d);
        if (len < 1e-5f) return;
        const vec3 z = d / len;
        vec3 x = glm::cross(vec3(0, 1, 0), z);
        if (glm::length(x) < 1e-3f) x = vec3(1, 0, 0);
        x = glm::normalize(x);
        const vec3 y = glm::cross(z, x);
        box((a + b) * 0.5f, vec3(w * 0.5f, h * 0.5f, len * 0.5f), mat3(x, y, z), col, wt, uvr);
    }
    // Elipsoide liso. uvOf(theta, alpha) da la UV (theta polar desde arriba, alpha lateral, 0 delante)
    template <class Weight, class Shape, class UV>
    void ellipsoid(const vec3& c, const vec3& r, int stacks, int slices, const vec3& col, Weight weight, Shape shape, UV uvOf) {
        auto put = [&](float th, float al) {
            vec3 p = c + vec3(r.x * std::sin(th) * std::sin(al), r.y * std::cos(th), -r.z * std::sin(th) * std::cos(al));
            p = shape(p);
            return add(p, col, weight(p), uvOf(th, al));
        };
        std::vector<std::vector<u32>> rings;
        for (int i = 1; i < stacks; ++i) {
            const float th = kPi * float(i) / float(stacks);
            std::vector<u32> ring;
            for (int j = 0; j <= slices; ++j) ring.push_back(put(th, -kPi + 2.0f * kPi * float(j) / float(slices)));
            rings.push_back(ring);
        }
        const u32 top = put(0.0f, 0.0f), bot = put(kPi, 0.0f);
        fan(rings.front(), top, vec3(0, 1, 0));
        loft(rings);
        fan(rings.back(), bot, vec3(0, -1, 0));
    }

    MeshData finish() {
        for (size_t t = 0; t + 2 < idx.size(); t += 3) {
            V &a = v[idx[t]], &b = v[idx[t + 1]], &c = v[idx[t + 2]];
            const vec3 n = glm::cross(b.p - a.p, c.p - a.p);  // ponderada por area
            if (!a.fixedN) a.n += n;
            if (!b.fixedN) b.n += n;
            if (!c.fixedN) c.n += n;
        }
        // costuras de UV: los vertices repetidos (misma posicion y huesos) comparten normal
        std::map<std::tuple<int, int, int, u32, u32>, vec3> weld;
        auto key = [](const V& x) {
            return std::make_tuple(int(std::lround(x.p.x * 2e4f)), int(std::lround(x.p.y * 2e4f)), int(std::lround(x.p.z * 2e4f)), x.w.a,
                                   x.surf);
        };
        for (const V& x : v)
            if (!x.fixedN) weld[key(x)] += x.n;
        MeshData m;
        m.vertices.reserve(v.size());
        for (const V& x : v) {
            MeshVertex mv;
            mv.position = x.p;
            const vec3 n = x.fixedN ? x.n : weld[key(x)];
            mv.normal = glm::length(n) > 1e-12f ? glm::normalize(n) : vec3(0, 1, 0);
            mv.color = packColorRGBA8(vec4(x.c, 0.0f));
            mv.surface = x.surf;
            mv.uv = Renderer::packSkinUV(glm::clamp(x.uv, vec2(0.0f), vec2(1.0f)));
            mv.fx = Renderer::packSkin(x.w.a, x.w.b, x.w.wb);
            m.vertices.push_back(mv);
        }
        m.indices = idx;
        return m;
    }
};

// Anillo horizontal con costura detras (pose de enlace: mira a -Z, X a su derecha). La U recorre
// la region de izquierda a derecha con el frente en el centro; v es la fila
template <class Col, class Weight>
std::vector<u32> hring(SkinMesh& m, const vec3& c, float rx, float rz, int n, Col col, Weight weight, const Rect& uvr, float v) {
    std::vector<u32> r;
    for (int i = 0; i <= n; ++i) {
        const float s = float(i) / float(n);
        const float t = kPi + 2.0f * kPi * s;
        const vec3 p = c + vec3(rx * std::sin(t), 0.0f, -rz * std::cos(t));
        r.push_back(m.add(p, col(p), weight(p), uvr.at(s, v)));
    }
    return r;
}

struct Section {
    float y, rx, rz, cz;
};
Section sectionAt(const std::vector<Section>& prof, float y) {
    const bool up = prof.front().y < prof.back().y;
    for (size_t i = 0; i + 1 < prof.size(); ++i) {
        const Section &a = prof[i], &b = prof[i + 1];
        const bool in = up ? (y >= a.y && y <= b.y) : (y <= a.y && y >= b.y);
        if (in) {
            const float t = (y - a.y) / (b.y - a.y);
            return {y, glm::mix(a.rx, b.rx, t), glm::mix(a.rz, b.rz, t), glm::mix(a.cz, b.cz, t)};
        }
    }
    return std::abs(y - prof.front().y) < std::abs(y - prof.back().y) ? prof.front() : prof.back();
}
// Punto de la cara delantera del perfil a altura y, desplazado 'off' hacia fuera
vec3 frontPoint(const std::vector<Section>& prof, float x, float y, float off) {
    const Section s = sectionAt(prof, y);
    const float u = glm::clamp(x / s.rx, -0.98f, 0.98f);
    const vec3 p(x, y, s.cz - s.rz * std::sqrt(1.0f - u * u));
    const vec3 n = glm::normalize(vec3(p.x / (s.rx * s.rx), 0.0f, (p.z - s.cz) / (s.rz * s.rz)));
    return p + n * off;
}

struct Palette {
    vec3 kimono, sleeves, skirt, inner, obi, straw;
    bool messyHair, geta;
};

MeshData buildCharacter(const Palette& c) {
    SkinMesh m;
    const u32 cloth = atlasBits(0.0f), painted = atlasBits(1.0f);
    const vec3 white(1.0f);

    // ---------------- Torso (hasta el cuello) ----------------
    const std::vector<Section> torso = {
        {0.96f, 0.140f, 0.105f, 0.0f},    {1.06f, 0.142f, 0.104f, 0.0f},    {1.16f, 0.146f, 0.106f, -0.004f},
        {1.24f, 0.152f, 0.109f, -0.006f}, {1.31f, 0.160f, 0.112f, -0.006f}, {1.37f, 0.168f, 0.110f, -0.003f},
        {1.415f, 0.160f, 0.100f, 0.0f},   {1.45f, 0.124f, 0.085f, 0.005f},  {1.475f, 0.084f, 0.070f, 0.008f},
        {1.50f, 0.060f, 0.058f, 0.010f}};
    auto torsoW = [](const vec3& p) {
        const float t = glm::smoothstep(1.02f, 1.16f, p.y);
        const float sh = glm::smoothstep(0.10f, 0.18f, std::abs(p.x)) * glm::smoothstep(1.30f, 1.42f, p.y) * 0.4f;
        return mixW({{bP, 1.0f - t}, {bT, t * (1.0f - sh)}, {p.x > 0.0f ? bUAR : bUAL, t * sh}});
    };
    {
        m.surf = cloth;
        std::vector<std::vector<u32>> rings;
        for (const Section& s : torso) {
            const vec3 col = s.y > 1.49f ? c.inner : c.kimono;
            rings.push_back(hring(m, vec3(0, s.y, s.cz), s.rx, s.rz, 18, [&](const vec3&) { return col; }, torsoW, rTorso,
                                  (1.50f - s.y) / 0.54f));
        }
        m.loft(rings);
        const u32 top = m.add(vec3(0.0f, 1.495f, 0.01f), c.inner * 0.4f, one(bT), rTorso.at(0.5f, 0.0f));
        m.fan(rings.back(), top, vec3(0, 1, 0));
    }
    // Pecho al aire en la V; a cada lado la linea blanca del kimono interior y la banda del cuello
    auto xV = [](float y) { return 0.042f * glm::clamp((y - 1.24f) / 0.20f, 0.0f, 1.0f); };
    {
        m.surf = painted;
        std::vector<std::vector<u32>> grid;
        for (int i = 0; i <= 6; ++i) {
            const float y = glm::mix(1.24f, 1.47f, float(i) / 6.0f);
            std::vector<u32> row;
            for (int k = 0; k <= 4; ++k) {
                const float s = float(k) / 4.0f;
                const vec3 p = frontPoint(torso, (s * 2.0f - 1.0f) * xV(y), y, 0.003f);
                row.push_back(m.add(p, white, torsoW(p), rSkin.at(s, float(i) / 6.0f)));
            }
            grid.push_back(row);
        }
        for (int i = 0; i < 6; ++i)
            for (int k = 0; k < 4; ++k) m.quad(grid[i][k], grid[i][k + 1], grid[i + 1][k + 1], grid[i + 1][k], vec3(0, 0, -1));
        auto strip = [&](float sx, float a0, float a1, float off, const vec3& col, const Rect& uvr) {
            std::vector<u32> a, b;
            for (int i = 0; i <= 8; ++i) {
                const float y = glm::mix(1.235f, 1.475f, float(i) / 8.0f);
                const vec3 p0 = frontPoint(torso, (xV(y) + a0) * sx, y, off), p1 = frontPoint(torso, (xV(y) + a1) * sx, y, off);
                a.push_back(m.add(p0, col, torsoW(p0), uvr.at(0.0f, float(i) / 8.0f)));
                b.push_back(m.add(p1, col, torsoW(p1), uvr.at(1.0f, float(i) / 8.0f)));
            }
            for (int i = 0; i < 8; ++i) m.quad(a[i], b[i], b[i + 1], a[i + 1], vec3(0, 0, -1));
        };
        m.surf = cloth;
        for (float sx : {-1.0f, 1.0f}) {
            strip(sx, -0.004f, 0.009f, 0.0065f, c.inner, rInner);    // kimono interior (blanco)
            strip(sx, 0.009f, 0.036f, 0.0095f, c.kimono, rTorso);    // cuello del kimono
        }
    }

    // ---------------- Obi ----------------
    {
        m.surf = cloth;
        auto obiW = [](const vec3& p) { return p.y > 1.04f ? mixW({{bP, 0.5f}, {bT, 0.5f}}) : one(bP); };
        auto col = [&](const vec3&) { return c.obi; };
        const Section prof[] = {{0.950f, 0.150f, 0.115f, 0}, {0.962f, 0.163f, 0.127f, 0}, {1.085f, 0.160f, 0.125f, 0},
                                {1.097f, 0.148f, 0.113f, 0}};
        std::vector<std::vector<u32>> rings;
        for (int i = 0; i < 4; ++i) rings.push_back(hring(m, vec3(0, prof[i].y, 0), prof[i].rx, prof[i].rz, 18, col, obiW, rObi, i / 3.0f));
        m.loft(rings);
        // nudo a la espalda
        m.ellipsoid(vec3(0.03f, 1.03f, 0.128f), vec3(0.060f, 0.030f, 0.020f), 4, 8, c.obi, [](const vec3&) { return one(bP); },
                    [](const vec3& p) { return p; }, [](float th, float al) { return rObi.at(0.5f + al / (2.0f * kPi), th / kPi); });
    }

    // ---------------- Kimono hasta los tobillos, forrado por dentro ----------------
    auto skirtW = [](const vec3& p) {
        const float w = glm::smoothstep(0.0f, 0.45f, (1.0f - p.y) / 0.85f);
        const float s = glm::smoothstep(-0.05f, 0.05f, p.x);
        return mixW({{bP, 1.0f - w}, {kSkirtR, w * s}, {kSkirtL, w * (1.0f - s)}});
    };
    {
        m.surf = cloth;
        const Section prof[] = {{0.99f, 0.155f, 0.120f, 0.0f}, {0.86f, 0.168f, 0.135f, 0.0f}, {0.66f, 0.175f, 0.142f, 0.0f},
                                {0.42f, 0.173f, 0.140f, 0.0f}, {0.20f, 0.166f, 0.135f, 0.0f}, {0.13f, 0.164f, 0.133f, 0.0f}};
        auto col = [&](const vec3&) { return c.skirt; };
        auto lining = [&](const vec3&) { return c.skirt * 0.5f; };
        std::vector<std::vector<u32>> outer, inner;
        for (const Section& s : prof)
            outer.push_back(hring(m, vec3(0, s.y, s.cz), s.rx, s.rz, 18, col, skirtW, rSkirt, (0.99f - s.y) / 0.86f));
        m.loft(outer);
        for (const Section& s : {Section{0.13f, 0.153f, 0.123f, 0.0f}, Section{0.40f, 0.160f, 0.128f, 0.0f},
                                 Section{0.70f, 0.162f, 0.130f, 0.0f}, Section{0.90f, 0.150f, 0.115f, 0.0f}})
            inner.push_back(hring(m, vec3(0, s.y, s.cz), s.rx, s.rz, 18, lining, skirtW, rInner, 0.5f));
        for (size_t i = 0; i + 1 < outer.back().size(); ++i)  // canto del dobladillo: mira abajo
            m.quad(outer.back()[i], outer.back()[i + 1], inner.front()[i + 1], inner.front()[i], vec3(0, -1, 0));
        m.loft(inner, true);
        const u32 ceil = m.add(vec3(0.0f, 0.93f, 0.0f), c.skirt * 0.3f, one(bP), rInner.at(0.5f, 0.5f));
        m.fan(inner.back(), ceil, vec3(0, -1, 0));
    }

    // ---------------- Mangas de campana: caen del hombro y cuelgan del antebrazo ----------------
    for (float sx : {-1.0f, 1.0f}) {
        m.surf = cloth;
        const u32 ua = sx > 0.0f ? bUAR : bUAL, fa = sx > 0.0f ? bFAR : bFAL, sl = sx > 0.0f ? kSleeveR : kSleeveL;
        struct SR {
            float y, cx, cz, rx, rz;
        };
        // la boca de la manga queda a la altura de la muneca; la bolsa cuelga por detras de la mano
        const SR prof[] = {{1.47f, 0.165f, 0.000f, 0.050f, 0.060f}, {1.44f, 0.190f, 0.000f, 0.075f, 0.085f},
                           {1.36f, 0.235f, 0.015f, 0.090f, 0.110f}, {1.24f, 0.265f, 0.035f, 0.100f, 0.145f},
                           {1.10f, 0.290f, 0.055f, 0.108f, 0.175f}, {0.97f, 0.305f, 0.070f, 0.110f, 0.190f},
                           {0.88f, 0.310f, 0.075f, 0.110f, 0.192f}, {0.85f, 0.315f, 0.150f, 0.105f, 0.115f},
                           {0.72f, 0.318f, 0.155f, 0.105f, 0.120f}, {0.62f, 0.316f, 0.150f, 0.100f, 0.115f},
                           {0.585f, 0.314f, 0.145f, 0.075f, 0.085f}};
        auto w = [&](const vec3& p) {
            const float y = p.y;
            if (y > 1.40f) {
                const float t = glm::smoothstep(1.40f, 1.47f, y) * 0.45f;
                return mixW({{ua, 1.0f - t}, {bT, t}});
            }
            if (y > 1.17f) return one(ua);
            if (y > 1.02f) {
                const float t = glm::smoothstep(1.17f, 1.02f, y);
                return mixW({{ua, 1.0f - t}, {fa, t}});
            }
            // de la muneca para abajo manda la bolsa (mas por detras del brazo)
            const float back = glm::smoothstep(-0.02f, 0.14f, p.z);
            float s = glm::smoothstep(1.0f, 0.80f, y) * 0.75f + glm::smoothstep(0.84f, 0.66f, y) * 0.25f;
            s = std::max(s, back * glm::smoothstep(1.02f, 0.90f, y) * 0.5f);
            return mixW({{fa, 1.0f - s}, {sl, s}});
        };
        std::vector<std::vector<u32>> rings;
        for (const SR& s : prof)
            rings.push_back(hring(m, vec3(s.cx * sx, s.y, s.cz), s.rx, s.rz, 16, [&](const vec3&) { return c.sleeves; }, w, rSleeve,
                                  (1.47f - s.y) / 0.94f));
        m.loft(rings);
        const vec3 tp(0.158f * sx, 1.482f, 0.0f), bp(0.312f * sx, 0.572f, 0.140f);
        m.fan(rings.front(), m.add(tp, c.sleeves, w(tp), rSleeve.at(0.5f, 0.0f)), vec3(0, 1, 0));
        m.fan(rings.back(), m.add(bp, c.sleeves, w(bp), rSleeve.at(0.5f, 1.0f)), vec3(0, -1, 0));

        // Mano larga y fina (asoma por la boca de la manga) con el pulgar
        m.surf = painted;
        auto rigid = [&](const vec3&) { return one(fa); };
        auto same = [](const vec3& p) { return p; };
        auto skinUV = [](float th, float al) { return rSkin.at(0.5f + al / (2.0f * kPi), th / kPi); };
        m.ellipsoid(vec3(0.284f * sx, 0.792f, -0.008f), vec3(0.025f, 0.060f, 0.040f), 6, 8, white, rigid, same, skinUV);
        m.ellipsoid(vec3(0.270f * sx, 0.815f, -0.034f), vec3(0.010f, 0.026f, 0.011f), 4, 6, white, rigid, same, skinUV);
    }

    // ---------------- Cuello, cabeza y pelo ----------------
    {
        m.surf = painted;
        auto skin = [&](const vec3&) { return white; };
        auto neckW = [](const vec3& p) {
            const float t = glm::smoothstep(1.47f, 1.57f, p.y);
            return mixW({{bT, 1.0f - t}, {bH, t}});
        };
        std::vector<std::vector<u32>> rings = {hring(m, vec3(0, 1.45f, 0.008f), 0.042f, 0.040f, 10, skin, neckW, rSkin, 0.0f),
                                               hring(m, vec3(0, 1.52f, 0.008f), 0.037f, 0.037f, 10, skin, neckW, rSkin, 0.5f),
                                               hring(m, vec3(0, 1.585f, 0.004f), 0.041f, 0.041f, 10, skin, neckW, rSkin, 1.0f)};
        m.loft(rings);

        // Cabeza: cara algo plana, mandibula marcada y barbilla fina
        const vec3 hc(0.0f, 1.632f, -0.006f), hr(0.091f, 0.116f, 0.102f);
        auto headShape = [&](vec3 p) {
            const float dy = p.y - hc.y;
            const float t = glm::smoothstep(-0.01f, -0.105f, dy);
            p.x *= 1.0f - 0.30f * t;
            if (p.z < hc.z) {
                p.z += 0.10f * (p.z - hc.z) * (1.0f - t) * -0.12f;  // frente y mejillas algo planas
                p.z -= 0.008f * t;                                   // menton adelantado
            }
            return p;
        };
        auto headUV = [](float th, float al) { return rHead.at(headU(al), headV(th)); };
        m.ellipsoid(hc, hr, 10, 20, white, [](const vec3&) { return one(bH); }, headShape, headUV);
        // nariz: un relieve pequeno con la UV de la nariz pintada
        const vec2 noseUV = rHead.at(0.5f, headV(1.62f));
        m.ellipsoid(vec3(0.0f, 1.617f, -0.0985f), vec3(0.0090f, 0.018f, 0.011f), 4, 6, white, [](const vec3&) { return one(bH); },
                    [](const vec3& p) { return p; }, [&](float, float) { return noseUV; });

        if (c.messyHair) {
            // Casquete: sigue el nacimiento del pelo, con volumen; el borde se pega a la piel
            const vec3 vol = hr + vec3(0.042f, 0.036f, 0.042f);
            auto thMax = [](float al) { return glm::radians(60.0f + 68.0f * (1.0f - std::cos(al)) * 0.5f); };
            auto capPoint = [&](float f, float al, float lift) {
                const float th = thMax(al) * f;
                const vec3 r = glm::mix(hr + vec3(0.003f), vol, lift);
                return hc + vec3(r.x * std::sin(th) * std::sin(al), r.y * std::cos(th), -r.z * std::sin(th) * std::cos(al));
            };
            const int N = 6, M = 18;
            std::vector<std::vector<u32>> rings;
            for (int i = 1; i <= N; ++i) {
                std::vector<u32> ring;
                const float f = float(i) / float(N);
                const float lift = i == N ? 0.15f : 1.0f - 0.25f * f * f;
                for (int j = 0; j <= M; ++j) {
                    const float al = -kPi + 2.0f * kPi * float(j) / float(M);
                    ring.push_back(m.add(capPoint(f, al, lift), white, one(bH), rHair.at(float(j) / float(M), 0.30f * f)));
                }
                rings.push_back(ring);
            }
            m.fan(rings.front(), m.add(hc + vec3(0, vol.y, 0), white, one(bH), rHair.at(0.5f, 0.0f)), vec3(0, 1, 0));
            for (size_t k = 0; k + 1 < rings.size(); ++k) {
                for (int j = 0; j < M; ++j) {
                    const vec3 mid = (m.v[rings[k][size_t(j)]].p + m.v[rings[k + 1][size_t(j) + 1]].p) * 0.5f;
                    m.quad(rings[k][size_t(j)], rings[k][size_t(j) + 1], rings[k + 1][size_t(j) + 1], rings[k + 1][size_t(j)], mid - hc);
                }
            }
            // Mechones gruesos: flequillo hasta los ojos, laterales que tapan las orejas, nuca, y
            // algunos de punta arriba (pelo revuelto). Seccion romboidal que se afila hacia la punta
            struct Lock {
                float al, f, len, flick, width, curl;
            };
            const Lock locks[] = {
                // flequillo
                {-0.62f, 0.72f, 0.100f, 0.10f, 0.050f, 0.2f}, {-0.30f, 0.74f, 0.110f, 0.06f, 0.055f, -0.1f},
                {0.02f, 0.74f, 0.105f, 0.05f, 0.055f, 0.15f},  {0.33f, 0.74f, 0.115f, 0.07f, 0.052f, -0.2f},
                {0.64f, 0.72f, 0.095f, 0.12f, 0.050f, 0.1f},
                // laterales (tapan las orejas hasta la mandibula)
                {-1.00f, 0.80f, 0.120f, 0.22f, 0.060f, 0.2f}, {1.00f, 0.80f, 0.120f, 0.22f, 0.060f, -0.2f},
                {-1.38f, 0.84f, 0.115f, 0.30f, 0.060f, -0.2f}, {1.38f, 0.84f, 0.115f, 0.30f, 0.060f, 0.2f},
                {-1.75f, 0.86f, 0.100f, 0.35f, 0.058f, 0.1f},  {1.75f, 0.86f, 0.100f, 0.35f, 0.058f, -0.1f},
                // nuca
                {-2.20f, 0.88f, 0.095f, 0.22f, 0.062f, 0.2f}, {2.20f, 0.88f, 0.095f, 0.22f, 0.062f, -0.2f},
                {-2.70f, 0.90f, 0.100f, 0.18f, 0.062f, 0.0f}, {2.70f, 0.90f, 0.100f, 0.18f, 0.062f, 0.0f},
                {3.14f, 0.90f, 0.105f, 0.15f, 0.066f, 0.1f},
                // de punta: revuelto
                {0.25f, 0.40f, 0.080f, 0.45f, 0.060f, 0.3f}, {-1.20f, 0.50f, 0.085f, 0.40f, 0.062f, -0.3f},
                {1.55f, 0.55f, 0.080f, 0.40f, 0.062f, 0.3f}, {2.60f, 0.45f, 0.085f, 0.42f, 0.064f, -0.2f},
                {-2.40f, 0.40f, 0.080f, 0.45f, 0.062f, 0.2f}, {-0.45f, 0.30f, 0.070f, 0.50f, 0.058f, 0.0f},
            };
            int slot = 0;
            for (const Lock& L : locks) {
                const vec3 root = capPoint(L.f, L.al, 0.85f);
                const vec3 n = glm::normalize(root - hc);
                vec3 down = capPoint(std::min(L.f + 0.1f, 1.05f), L.al, 0.85f) - root;
                down = glm::normalize(down - n * glm::dot(down, n));
                const vec3 side0 = glm::normalize(glm::cross(down, n));
                // la direccion se curva: sale con el casquete y acaba hacia abajo/afuera (flick)
                const vec3 d0 = glm::normalize(down * (1.0f - L.flick) + n * L.flick * 0.9f + side0 * L.curl * 0.3f);
                const vec3 d1 = glm::normalize(down + n * L.flick * 0.5f + side0 * L.curl * 0.6f + vec3(0, -0.4f, 0) * (1.0f - L.flick));
                const int segs = 4;
                const float u0 = float(slot % 8) / 8.0f, u1 = u0 + 1.0f / 8.0f;
                ++slot;
                std::vector<std::vector<u32>> lr;
                vec3 p = root - n * 0.010f;
                for (int sgi = 0; sgi <= segs; ++sgi) {
                    const float t = float(sgi) / float(segs);
                    const vec3 dir = glm::normalize(glm::mix(d0, d1, t));
                    vec3 side = glm::cross(dir, n);
                    side = glm::length(side) > 1e-4f ? glm::normalize(side) : side0;
                    const vec3 up = glm::normalize(glm::cross(side, dir));
                    const float wdt = L.width * 1.8f * (1.0f - t * 0.72f) * (sgi == 0 ? 0.9f : 1.0f);
                    const float v = 0.30f + 0.70f * t;
                    std::vector<u32> ring;
                    const vec3 pts[5] = {p + side * wdt * 0.5f, p + up * wdt * 0.28f, p - side * wdt * 0.5f, p - up * wdt * 0.12f,
                                         p + side * wdt * 0.5f};
                    for (int q = 0; q < 5; ++q)
                        ring.push_back(m.add(pts[q], white, one(bH), rHair.at(glm::mix(u0, u1, float(q) / 4.0f), v)));
                    lr.push_back(ring);
                    p += dir * (L.len / float(segs));
                }
                m.loft(lr);
                const u32 tip = m.add(p, white, one(bH), rHair.at((u0 + u1) * 0.5f, 1.0f));
                const vec3 axis = m.centroid(lr.back());
                for (size_t q = 0; q + 1 < lr.back().size(); ++q) {
                    const vec3 tc = (m.v[lr.back()[q]].p + m.v[lr.back()[q + 1]].p + p) / 3.0f;
                    m.tri(lr.back()[q], lr.back()[q + 1], tip, tc - axis);
                }
            }
        }
    }

    // ---------------- Tobillos, pies y geta ----------------
    for (float sx : {-1.0f, 1.0f}) {
        m.surf = painted;
        const u32 th = sx > 0.0f ? bTHR : bTHL, sh = sx > 0.0f ? bSHR : bSHL, ft = sx > 0.0f ? bFTR : bFTL;
        const float x = 0.10f * sx;
        auto skin = [&](const vec3&) { return white; };
        auto legW = [&](const vec3& p) {
            if (p.y > 0.42f) return mixW({{th, glm::smoothstep(0.42f, 0.52f, p.y)}, {sh, 1.0f - glm::smoothstep(0.42f, 0.52f, p.y)}});
            if (p.y < 0.115f) return mixW({{sh, 0.5f}, {ft, 0.5f}});
            return one(sh);
        };
        std::vector<std::vector<u32>> rings = {
            hring(m, vec3(x, 0.50f, 0.004f), 0.046f, 0.048f, 9, skin, legW, rSkin, 0.0f),
            hring(m, vec3(x, 0.32f, 0.006f), 0.040f, 0.043f, 9, skin, legW, rSkin, 0.3f),
            hring(m, vec3(x, 0.19f, 0.004f), 0.032f, 0.035f, 9, skin, legW, rSkin, 0.6f),
            hring(m, vec3(x, 0.125f, 0.0f), 0.029f, 0.031f, 9, skin, legW, rSkin, 0.8f),
            hring(m, vec3(x, 0.10f, 0.004f), 0.030f, 0.033f, 9, skin, legW, rSkin, 1.0f)};
        m.loft(rings);

        // Pie: secciones verticales del talon a los dedos
        auto footW = [&](const vec3& p) { return p.y > 0.105f && p.z > -0.03f ? mixW({{ft, 0.7f}, {sh, 0.3f}}) : one(ft); };
        struct FS {
            float z, y, ry, rx;
        };
        const FS fp[] = {{0.055f, 0.082f, 0.020f, 0.023f}, {0.032f, 0.085f, 0.030f, 0.031f}, {-0.020f, 0.081f, 0.028f, 0.037f},
                         {-0.085f, 0.072f, 0.016f, 0.041f}, {-0.128f, 0.068f, 0.010f, 0.036f}};
        std::vector<std::vector<u32>> frings;
        for (size_t k = 0; k < 5; ++k) {
            const FS& s = fp[k];
            std::vector<u32> r;
            for (int i = 0; i <= 9; ++i) {
                const float t = 2.0f * kPi * float(i) / 9.0f;
                const vec3 p(x + s.rx * std::sin(t), s.y + s.ry * std::cos(t), s.z);
                r.push_back(m.add(p, white, footW(p), rSkin.at(float(i) / 9.0f, float(k) / 4.0f)));
            }
            frings.push_back(r);
        }
        m.loft(frings);
        m.fan(frings.front(), m.add(vec3(x, 0.082f, 0.064f), white, one(ft), rSkin.at(0.5f, 0.0f)), vec3(0, 0, 1));
        m.fan(frings.back(), m.add(vec3(x, 0.067f, -0.140f), white, one(ft), rSkin.at(0.5f, 1.0f)), vec3(0, 0, -1));

        const mat3 I(1.0f);
        if (c.geta) {
            // Geta: tabla de madera con dos dientes y la tira roja (hanao) entre los dedos
            m.box(vec3(x, 0.0465f, -0.036f), vec3(0.050f, 0.0115f, 0.121f), I, white, one(ft), rWood);
            m.box(vec3(x, 0.0175f, 0.036f), vec3(0.047f, 0.0175f, 0.011f), I, white * 0.8f, one(ft), rWood);
            m.box(vec3(x, 0.0175f, -0.108f), vec3(0.047f, 0.0175f, 0.011f), I, white * 0.8f, one(ft), rWood);
            const vec3 post(x, 0.081f, -0.098f);
            m.beam(vec3(x, 0.058f, -0.098f), post, 0.008f, 0.008f, white, one(ft), rThong);
            m.beam(post, vec3(x + 0.047f, 0.064f, -0.006f), 0.011f, 0.013f, white, one(ft), rThong);
            m.beam(post, vec3(x - 0.047f, 0.064f, -0.006f), 0.011f, 0.013f, white, one(ft), rThong);
        } else {
            // Waraji: suela de paja atada con cordones (color del aspecto, detalle de la madera)
            m.surf = cloth;
            m.box(vec3(x, 0.050f, -0.036f), vec3(0.048f, 0.008f, 0.112f), I, c.straw, one(ft), rInner);
            m.beam(vec3(x + 0.04f, 0.058f, -0.07f), vec3(x - 0.04f, 0.095f, 0.0f), 0.008f, 0.006f, c.straw * 0.8f, one(ft), rInner);
            m.beam(vec3(x - 0.04f, 0.058f, -0.07f), vec3(x + 0.04f, 0.095f, 0.0f), 0.008f, 0.006f, c.straw * 0.8f, one(ft), rInner);
        }
    }
    return m.finish();
}

u64 lookKey(const Look& L) {
    u64 h = 1469598103934665603ull;
    auto mixBytes = [&](const void* p, size_t n) {
        const auto* b = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull;
    };
    for (const vec4* v : {&L.kimono, &L.sleeves, &L.hakama, &L.feet, &L.obi}) mixBytes(v, sizeof(vec3));
    mixBytes(&L.inner, sizeof(vec3));
    const bool flags[2] = {L.messyHair, L.geta};
    mixBytes(flags, sizeof(flags));
    return h;
}
} // namespace

MeshId characterMesh(Renderer& r, const Look& L) {
    static std::unordered_map<u64, MeshId> cache;
    const u64 key = lookKey(L);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    Palette p;
    p.kimono = vec3(L.kimono);
    p.sleeves = vec3(L.sleeves);
    p.skirt = vec3(L.hakama);
    p.inner = L.inner;
    p.obi = vec3(L.obi);
    p.straw = vec3(L.feet);
    p.messyHair = L.messyHair;
    p.geta = L.geta;
    const bool bake = r.bakeOcclusion();
    r.setBakeOcclusion(false);
    char name[40];
    std::snprintf(name, sizeof(name), "character_%zu", cache.size());
    const MeshId id = r.registerMesh(buildCharacter(p), name);
    r.setBakeOcclusion(bake);
    cache[key] = id;
    return id;
}

// ---------------------------------------------------------------------------
// Tela: mangas y faldones como pendulos amortiguados
// ---------------------------------------------------------------------------
namespace {
// Transformacion rigida de un hueso: de la pose de enlace al mundo
struct Rigid {
    quat q;
    dvec3 t;  // posicion de mundo del centro de enlace
    vec3 c;   // centro en la pose de enlace
    dvec3 apply(const vec3& p) const { return t + dvec3(q * (p - c)); }
};
Rigid rigidOf(const SkeletonWorld& s, u32 b) {
    const HumanBoneDef& d = humanBone(b);
    return {glm::normalize(s[b].rotation * glm::inverse(d.bodyRest)), s[b].position, d.center};
}
mat4 boneMatrix(const quat& q, const dvec3& worldOfRest, const vec3& restPoint, const dvec3& origin) {
    // p -> worldOfRest + q * (p - restPoint), relativo a origin
    mat4 m = glm::mat4_cast(q);
    m[3] = vec4(vec3(worldOfRest - origin) - q * restPoint, 1.0f);
    return m;
}
} // namespace

void CharacterCloth::update(const SkeletonWorld& s, float dt, const dvec3& origin, mat4 out[kCharBones]) {
    for (u32 b = 0; b < kHumanBones; ++b) {
        const Rigid r = rigidOf(s, b);
        out[b] = boneMatrix(r.q, r.t, r.c, origin);
    }
    const Rigid pel = rigidOf(s, bP), tor = rigidOf(s, bT);
    struct Cloth {
        quat q;        // giro rigido de la tela (antes del balanceo)
        dvec3 anchor;  // punto de cuelgue en el mundo
        vec3 rest;     // punto de cuelgue en la pose de enlace
        float len, stiff, damp, maxSwing;
    } cl[4];
    for (int k = 0; k < 2; ++k) {
        const float sx = k == 0 ? -1.0f : 1.0f;
        const Rigid fa = rigidOf(s, k == 0 ? bFAL : bFAR);
        const vec3 a0(0.275f * sx, 0.93f, 0.05f);
        cl[k] = {fa.q, fa.apply(a0), a0, 0.32f, 5.0f, 3.0f, 2.0f};
        const Rigid th = rigidOf(s, k == 0 ? bTHL : bTHR);
        quat qp = pel.q, qt = th.q;
        if (glm::dot(qp, qt) < 0.0f) qt = -qt;
        const vec3 s0(0.09f * sx, 1.0f, 0.0f);
        cl[2 + k] = {glm::normalize(glm::slerp(qp, qt, 0.62f)), pel.apply(s0), s0, 0.78f, 160.0f, 9.0f, 0.55f};
    }
    const dvec3 gravity(0.0, -9.8, 0.0);
    const float h = 1.0f / 120.0f;
    const int steps = std::clamp(int(std::ceil(dt / h)), 0, 8);
    for (int k = 0; k < 4; ++k) {
        Cloth& c = cl[k];
        Pendulum& p = m_p[k];
        const dvec3 rigidTip = c.anchor + dvec3(c.q * vec3(0.0f, -c.len, 0.0f));
        if (!m_valid || glm::length(p.tip - rigidTip) > 3.0) p.tip = p.prev = rigidTip;
        for (int i = 0; i < steps; ++i) {
            const dvec3 vel = (p.tip - p.prev) * double(std::exp(-c.damp * h));
            p.prev = p.tip;
            const dvec3 acc = gravity + (rigidTip - p.tip) * double(c.stiff);
            p.tip += vel + acc * double(h * h);
            dvec3 d = p.tip - c.anchor;
            const double l = glm::length(d);
            p.tip = c.anchor + (l > 1e-6 ? d / l : dvec3(0, -1, 0)) * double(c.len);
            // las mangas no se meten en el cuerpo (cilindro vertical alrededor del torso)
            if (k < 2) {
                const dvec3 axis = tor.t;
                dvec3 rel = p.tip - axis;
                rel.y = 0.0;
                const double rl = glm::length(rel);
                if (rl < 0.20 && rl > 1e-6) p.tip += rel / rl * (0.20 - rl);
            }
        }
        // giro de la tela: lleva la direccion rigida a la del pendulo (limitado)
        const vec3 dr = glm::normalize(vec3(rigidTip - c.anchor));
        vec3 dp = glm::normalize(vec3(p.tip - c.anchor));
        const float ang = std::acos(glm::clamp(glm::dot(dr, dp), -1.0f, 1.0f));
        if (ang > c.maxSwing) {
            vec3 axis = glm::cross(dr, dp);
            axis = glm::length(axis) > 1e-5f ? glm::normalize(axis) : vec3(1, 0, 0);
            dp = glm::angleAxis(c.maxSwing, axis) * dr;
            p.tip = c.anchor + dvec3(dp * c.len);
        }
        const quat swing = glm::rotation(dr, dp);
        out[kSleeveL + u32(k)] = boneMatrix(glm::normalize(swing * c.q), c.anchor, c.rest, origin);
    }
    m_valid = true;
}
} // namespace game
