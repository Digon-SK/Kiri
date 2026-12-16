// Mallas de la arquitectura de Edo (1868). Convencion: X a lo largo (cumbrera), Z en profundidad,
// fachada principal hacia +Z, base en y = 0. Texturas de la epoca (128 px) con triplanar en
// espacio del modelo: teja kawara, enlucido de cal, namako-kabe, ishigaki, tablas, celosia, shoji.
#include "EdoCity.h"
#include "MeshHelpers.h"
#include "core/Log.h"
#include <array>
#include <execution>
#include <filesystem>
#include <unordered_map>

namespace game {
namespace {
const vec3 kWood(0.62f, 0.50f, 0.38f), kDark(0.30f, 0.24f, 0.19f), kPlaster(1.0f, 0.99f, 0.96f), kBlack(0.20f, 0.20f, 0.22f);
const vec3 kVermilion(0.80f, 0.20f, 0.08f), kStone(1.0f), kRoofTone(0.95f);

// Pintura por partes (shaders/mesh.vert): el alfa del color de vertice elige que color de la instancia
// recibe cada parte. Muro = rgb de la instancia; madera y tejado = paletas elegidas por bits de la instancia.
constexpr float kPaintAccent = 250.0f / 255.0f, kPaintWall = 251.0f / 255.0f, kPaintFixed = 252.0f / 255.0f, kPaintTrim = 253.0f / 255.0f,
                kPaintRoof = 254.0f / 255.0f;
float paintFor(int tex) {  // capa de textura -> canal de pintura
    if (tex == Tex::Plaster || tex == Tex::Mud) return kPaintWall;
    if (tex == Tex::Boards || tex == Tex::Wood) return kPaintTrim;
    if (tex == Tex::Kawara) return kPaintRoof;
    return kPaintFixed;
}

// Curvatura de los tejados (exagerada a proposito): perfil concavo (sori) y esquinas del alero que
// suben (hane). kSori: 0 = faldon recto, 1 = parabola (casi plano en el alero, empinado en la cumbrera).
constexpr float kSori = 0.72f, kHane = 0.15f;

// Tejado de una sola malla: anillos desde el alero hasta la cumbrera. Cada anillo es el rectangulo
// del alero retranqueado; en la parte a cuatro aguas se retranquea por los cuatro lados, en la parte
// a dos aguas solo de frente (hipFrac: 1 = yosemune, 0 = kirizuma, entre medias = irimoya). Las caras
// casi verticales entre anillos son los hastiales. La cumbrera es un caballete apoyado en los dos
// faldones (sus aristas inferiores estan sobre ellos: no atraviesa nada) con los extremos alzados.
// quality: 2 = cerca (mas anillos y tramos en las aristas, alero con canto y sofito),
//          1 = intermedio, 0 = LOD (dos anillos, sin sofito). Devuelve la altura de la cumbrera.
float roof(MeshBuilder& b, float hx, float hz, float ye, float pitchDeg, float hipFrac, float thick, const vec3& gable,
           int gableTex = Tex::Plaster, const vec3& tone = kRoofTone, int roofTex = Tex::Kawara, int quality = 2) {
    // tejas: paleta de tejados; paja, tablas y cobre conservan su color (tinte de siempre)
    const float rp = roofTex == Tex::Kawara ? kPaintRoof : 0.0f;
    const float t = std::tan(glm::radians(pitchDeg));
    hipFrac = glm::clamp(hipFrac, 0.0f, 1.0f);
    const float H = hz * t * 1.08f;
    const float d = hz * hipFrac;
    // anillos: densos donde la curva cambia (cerca del alero), uno exacto en el quiebro de la irimoya
    std::vector<float> us;
    const int R = quality >= 2 ? std::clamp(int(hz / 1.6f) + 2, 2, 4) : 2;
    for (int i = 0; i <= R; ++i) us.push_back(1.0f - std::pow(1.0f - float(i) / float(R), 1.35f));
    if (hipFrac > 0.02f && hipFrac < 0.98f) {
        us.push_back(hipFrac);
        std::sort(us.begin(), us.end());
        us.erase(std::unique(us.begin(), us.end(), [](float a, float c) { return std::abs(a - c) < 0.06f; }), us.end());
        if (std::find_if(us.begin(), us.end(), [&](float u) { return std::abs(u - hipFrac) < 1e-4f; }) == us.end())
            for (float& u : us) if (std::abs(u - hipFrac) < 0.06f) { u = hipFrac; break; }
    }
    const int Cx = quality >= 2 ? std::clamp(int(std::round(hx / 2.4f)), 2, 6) : 2;
    const int Cz = quality >= 2 ? std::clamp(int(std::round(hz / 3.0f)), 1, 4) : 1;
    const float L = std::min(kHane * std::min(hx, hz) + 0.08f, 1.8f) * (hipFrac > 0.0f ? 1.0f : 0.65f);
    auto prof = [&](float u) { return (1.0f - kSori) * u + kSori * u * u; };
    // punto k del anillo de parametro u (lazo cerrado: frente, derecha, fondo, izquierda)
    const int N = 2 * Cx + 2 * Cz;
    auto point = [&](float u, int k, float drop = 0.0f, bool lift = true) {
        const float zin = u * hz, xin = std::min(zin, d);
        const float ax = std::max(hx - xin, 0.04f), az = std::max(hz - zin, 0.0f);
        k = ((k % N) + N) % N;
        vec3 p;
        float s;  // 0 en el centro de la arista, 1 en la esquina
        bool front = true;
        if (k < Cx) { const float f = float(k) / float(Cx); p = {-ax + 2.0f * ax * f, 0, az}; s = std::abs(2.0f * f - 1.0f); }
        else if (k < Cx + Cz) { const float f = float(k - Cx) / float(Cz); p = {ax, 0, az - 2.0f * az * f}; s = std::abs(2.0f * f - 1.0f); front = false; }
        else if (k < 2 * Cx + Cz) { const float f = float(k - Cx - Cz) / float(Cx); p = {ax - 2.0f * ax * f, 0, -az}; s = std::abs(2.0f * f - 1.0f); }
        else { const float f = float(k - 2 * Cx - Cz) / float(Cz); p = {-ax, 0, -az + 2.0f * az * f}; s = std::abs(2.0f * f - 1.0f); front = false; }
        float y = ye + H * prof(u) - drop;
        if (lift) {
            y += L * std::pow(s, 2.2f) * std::pow(1.0f - u, 1.4f);
            if (front) y += 0.35f * L * s * s * s * u * u;  // la cumbrera tambien se alza en los extremos
        }
        p.y = y;
        return p;
    };
    auto tri = [&](vec3 a, vec3 c, vec3 e, vec3 hint) { b.triangle(a, c, e, hint); };
    auto quad4 = [&](vec3 a, vec3 c, vec3 e, vec3 f, vec3 hint) {
        if (glm::length(e - f) < 1e-4f) { tri(a, c, e, hint); return; }
        if (glm::length(a - c) < 1e-4f) { tri(a, e, f, hint); return; }
        tri(a, c, e, hint);
        tri(a, e, f, hint);
    };
    // faldones y hastiales
    for (size_t i = 0; i + 1 < us.size(); ++i)
        for (int k = 0; k < N; ++k) {
            const vec3 a = point(us[i], k), c = point(us[i], k + 1), e = point(us[i + 1], k + 1), f = point(us[i + 1], k);
            const vec3 mid = (a + c + e + f) * 0.25f;
            vec3 n = glm::cross(c - a, f - a);
            if (glm::length(n) < 1e-6f) n = glm::cross(e - c, f - c);
            const bool gableFace = glm::length(n) > 1e-6f && std::abs(glm::normalize(n).y) < 0.3f;
            if (gableFace) {
                b.surface(gableTex, 2.5f, 0.7f).color(gable).wind(paintFor(gableTex));
                quad4(a, c, e, f, vec3(mid.x > 0.0f ? 1.0f : -1.0f, 0.0f, 0.0f));
            } else {
                b.surface(roofTex, 2.4f, 0.85f).color(tone).wind(rp);
                quad4(a, c, e, f, vec3(mid.x * 0.15f, 1.0f, mid.z * 0.15f));
            }
        }
    // cumbrera: caballete sobre la linea alta, con los extremos alzados (onigawara en la misma malla)
    const float yr = ye + H;
    if (quality > 0) {  // (el LOD no lleva caballete: de lejos lo dibuja la silueta alzada)
        const float slopeTop = H * (1.0f + kSori) / std::max(hz, 0.1f);  // pendiente del faldon en la cumbrera
        const float w = std::clamp(hz * 0.06f, 0.12f, 0.4f), hc = w * 1.3f;
        b.surface(roofTex, 2.4f, 0.4f).color(tone * 0.6f).wind(rp);
        std::vector<vec3> top;
        for (int k = 0; k <= Cx; ++k) top.push_back(point(1.0f, k));
        for (size_t k = 0; k + 1 < top.size(); ++k) {
            vec3 p0 = top[k], p1 = top[k + 1];
            const float e0 = (k == 0) ? hc * 1.2f : 0.0f, e1 = (k + 2 == top.size()) ? hc * 1.2f : 0.0f;
            for (float s : {-1.0f, 1.0f}) {
                const vec3 b0 = p0 + vec3(0, -w * slopeTop, s * w), b1 = p1 + vec3(0, -w * slopeTop, s * w);
                const vec3 t0 = p0 + vec3(0, hc + e0, s * w * 0.6f), t1 = p1 + vec3(0, hc + e1, s * w * 0.6f);
                quad4(b0, b1, t1, t0, vec3(0, 0.3f, s));
            }
            quad4(p0 + vec3(0, hc + e0, w * 0.6f), p1 + vec3(0, hc + e1, w * 0.6f), p1 + vec3(0, hc + e1, -w * 0.6f),
                  p0 + vec3(0, hc + e0, -w * 0.6f), vec3(0, 1, 0));
        }
        for (int e = 0; e < 2; ++e) {  // testeros del caballete
            const vec3 p = e == 0 ? top.front() : top.back();
            const float sx = e == 0 ? -1.0f : 1.0f;
            const vec3 b0 = p + vec3(0, -w * slopeTop, w), b1 = p + vec3(0, -w * slopeTop, -w);
            const vec3 t0 = p + vec3(0, hc * 2.2f, w * 0.6f), t1 = p + vec3(0, hc * 2.2f, -w * 0.6f);
            quad4(b0, b1, t1, t0, vec3(sx, 0, 0));
        }
    }
    // alero: canto (mismo color que el tejado, mas oscuro) y sofito de madera
    if (thick > 0.0f) {
        b.surface(roofTex, 2.4f, 0.5f).color(tone * 0.55f).wind(rp);
        for (int k = 0; k < N; ++k) {
            const vec3 a = point(0.0f, k), c = point(0.0f, k + 1);
            const vec3 mid = (a + c) * 0.5f;
            quad4(a - vec3(0, thick, 0), c - vec3(0, thick, 0), c, a, vec3(mid.x, 0.0f, mid.z));
        }
        if (quality >= 1) {
            b.surface(Tex::Wood, 1.5f, 0.3f).color(kDark).wind(kPaintTrim);
            const float in = std::min(1.2f, 0.3f * std::min(hx, hz));
            auto inner = [&](int k) {  // sofito: del canto a un rectangulo interior plano
                vec3 p = point(0.0f, k);
                p.x = glm::clamp(p.x, -(hx - in), hx - in);
                p.z = glm::clamp(p.z, -(hz - in), hz - in);
                p.y = ye - thick;
                return p;
            };
            for (int k = 0; k < N; ++k)
                quad4(point(0.0f, k) - vec3(0, thick, 0), point(0.0f, k + 1) - vec3(0, thick, 0), inner(k + 1), inner(k), vec3(0, -1, 0));
            const float y = ye - thick;
            quad4({-(hx - in), y, hz - in}, {hx - in, y, hz - in}, {hx - in, y, -(hz - in)}, {-(hx - in), y, -(hz - in)}, vec3(0, -1, 0));
        }
    }
    b.wind(0.0f);
    return yr;
}
// Tejado de LOD (sustituye al prisma): misma silueta curva con dos anillos y sin sofito
void roofLod(MeshBuilder& b, float hx, float hz, float ye, float height, float hipFrac = 0.0f, const vec3& tone = kRoofTone,
             int roofTex = Tex::Kawara, const vec3& gable = kPlaster, int gableTex = Tex::Plaster) {
    roof(b, hx, hz, ye, glm::degrees(std::atan2(height, std::max(hz, 0.1f))), hipFrac, 0.0f, gable, gableTex, tone, roofTex, 0);
}

// Muro con textura: caja con la capa y escala dadas
void wall(MeshBuilder& b, int tex, float tile, float own, const vec3& col, const vec3& c, const vec3& h) {
    b.surface(tex, tile, own).color(col).box(c, h);
}

// Cara de un solo lado orientada hacia 'out'
void faceQ(MeshBuilder& b, vec3 p0, vec3 p1, vec3 p2, vec3 p3, const vec3& out) {
    if (glm::dot(glm::cross(p1 - p0, p2 - p0), out) < 0.0f) std::swap(p1, p3);
    b.quad(p0, p1, p2, p3, false);
}

// Piel de un prisma recto (lo..hi): solo las caras pedidas, con la superficie y el color actuales, y su
// cuerpo macizo registrado (lo que quede dentro no se ve). Sustituye a box() cuando una cara sobra.
enum SkinFace : int { kSkinL = 1, kSkinR = 2, kSkinBack = 4, kSkinFront = 8, kSkinTop = 16, kSkinBottom = 32, kSkinSides = 15 };
void skin(MeshBuilder& b, const vec3& lo, const vec3& hi, int faces) {
    const float x0 = lo.x, x1 = hi.x, y0 = lo.y, y1 = hi.y, z0 = lo.z, z1 = hi.z;
    if (faces & kSkinL) faceQ(b, {x0, y0, z0}, {x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, {-1, 0, 0});
    if (faces & kSkinR) faceQ(b, {x1, y0, z0}, {x1, y0, z1}, {x1, y1, z1}, {x1, y1, z0}, {1, 0, 0});
    if (faces & kSkinBack) faceQ(b, {x0, y0, z0}, {x1, y0, z0}, {x1, y1, z0}, {x0, y1, z0}, {0, 0, -1});
    if (faces & kSkinFront) faceQ(b, {x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}, {0, 0, 1});
    if (faces & kSkinTop) faceQ(b, {x0, y1, z0}, {x1, y1, z0}, {x1, y1, z1}, {x0, y1, z1}, {0, 1, 0});
    if (faces & kSkinBottom) faceQ(b, {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, {0, -1, 0});
    b.solidBox((lo + hi) * 0.5f, (hi - lo) * 0.5f);
}

// Zocalo de piedra bajo la planta: en cuesta el edificio se asienta en lo alto de su solar y el zocalo
// baja hasta el terreno (en llano queda enterrado)
void plinth(MeshBuilder& b, float hx, float hz, float depth = 3.6f) {
    b.surface(Tex::Ishigaki, 3.0f, 0.85f).color(vec3(0.92f)).box({0, -depth * 0.5f + 0.02f, 0}, {hx + 0.08f, depth * 0.5f, hz + 0.08f});
}

// Muralla de piedra (ishigaki) a lo largo de X, cara exterior hacia +Z con el perfil concavo de
// abanico (ogi-no-kobai): la base sale 'batter' metros; la coronacion queda en z = 0, y = h.
void stoneWall(MeshBuilder& b, float len, float h, float batter, float back) {
    const float hl = len * 0.5f;
    b.surface(Tex::Ishigaki, 3.0f, 0.9f).color(kStone);
    const vec2 prof[4] = {{batter, 0.0f}, {batter * 0.42f, h * 0.45f}, {batter * 0.12f, h * 0.78f}, {0.0f, h}};
    for (int i = 0; i < 3; ++i)
        b.quad({-hl, prof[i].y, prof[i].x}, {hl, prof[i].y, prof[i].x}, {hl, prof[i + 1].y, prof[i + 1].x},
               {-hl, prof[i + 1].y, prof[i + 1].x}, false);
    b.quad({-hl, h, 0}, {hl, h, 0}, {hl, h, -back}, {-hl, h, -back}, false);
    for (float s : {-1.0f, 1.0f}) {
        const vec3 n(s, 0, 0);
        for (int i = 0; i < 3; ++i)
            b.triangle({s * hl, 0, -back}, {s * hl, prof[i].y, prof[i].x}, {s * hl, prof[i + 1].y, prof[i + 1].x}, n);
        b.triangle({s * hl, 0, -back}, {s * hl, h, 0}, {s * hl, h, -back}, n);
    }
}

// Cuerpo de un piso: muros de enlucido con zocalo opcional de namako. Piel: el enlucido empieza donde acaba
// el namako (no hay muro escondido detras del zocalo) y el namako lleva su repisa de 4 cm por arriba.
void plasterBody(MeshBuilder& b, float hx, float hz, float y0, float y1, float namako, bool black = false) {
    const float yn = y0 + std::max(namako, 0.0f);
    b.surface(Tex::Plaster, 3.0f, black ? 0.15f : 0.8f).color(black ? kBlack : kPlaster);
    skin(b, {-hx, yn, -hz}, {hx, y1, hz}, kSkinSides | kSkinTop | (namako > 0.0f ? 0 : kSkinBottom));
    if (namako > 0.0f) {
        const float o = 0.04f;
        b.surface(Tex::Namako, 1.2f, 0.9f).color(vec3(1.0f));
        skin(b, {-hx - o, y0, -hz - o}, {hx + o, yn, hz + o}, kSkinSides | kSkinBottom);
        // repisa: anillo entre el namako y el enlucido
        faceQ(b, {-hx - o, yn, hz}, {hx + o, yn, hz}, {hx + o, yn, hz + o}, {-hx - o, yn, hz + o}, {0, 1, 0});
        faceQ(b, {-hx - o, yn, -hz - o}, {hx + o, yn, -hz - o}, {hx + o, yn, -hz}, {-hx - o, yn, -hz}, {0, 1, 0});
        faceQ(b, {hx, yn, -hz}, {hx + o, yn, -hz}, {hx + o, yn, hz}, {hx, yn, hz}, {0, 1, 0});
        faceQ(b, {-hx - o, yn, -hz}, {-hx, yn, -hz}, {-hx, yn, hz}, {-hx - o, yn, hz}, {0, 1, 0});
    }
}

// Ventanas con barrotes (renji-mado) en la cara +Z y -Z
void barredWindows(MeshBuilder& b, float hx, float hz, float y, int n, float w = 1.2f, float h = 0.8f) {
    b.surface(Tex::Lattice, 1.0f, 0.9f).color(vec3(0.9f));
    for (int i = 0; i < n; ++i) {
        const float x = -hx + (float(i) + 0.5f) * (2.0f * hx / float(n));
        for (float s : {-1.0f, 1.0f}) b.box({x, y, s * (hz + 0.03f)}, {w * 0.5f, h * 0.5f, 0.05f});
    }
}

// Frente de tienda en la misma malla: noren de tres a cinco panos colgados del dintel (barra apoyada en
// los pilares) y un letrero vertical clavado al pilar derecho. cx/hw: tramo abierto; z = cara de la fachada.
void shopFront(MeshBuilder& b, float cx, float hw, float z, float hx) {
    const int n = std::clamp(int(hw * 2.0f / 1.05f), 2, 5);
    const float pw = hw * 2.0f / float(n);
    b.surface(Tex::Cloth, 1.0f, 0.3f).color(vec3(0.92f)).wind(kPaintAccent);
    for (int i = 0; i < n; ++i) b.box({cx - hw + pw * (float(i) + 0.5f), 2.42f, z + 0.06f}, {pw * 0.47f, 0.42f, 0.015f});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark).wind(kPaintTrim);
    b.box({cx, 2.86f, z + 0.06f}, {hw + 0.05f, 0.03f, 0.03f});
    // tate-kanban: tabla clara con marco negro, perpendicular a la calle, del pilar hacia fuera
    b.surface(Tex::Wood, 1.5f, 0.6f).color(vec3(0.85f, 0.75f, 0.55f)).wind(kPaintFixed);
    b.box({hx - 0.12f, 2.0f, z + 0.42f}, {0.03f, 0.62f, 0.3f});
    b.surface(-1).color(vec3(0.07f)).wind(kPaintFixed);
    b.box({hx - 0.12f, 2.0f, z + 0.42f}, {0.035f, 0.66f, 0.04f});
    b.box({hx - 0.12f, 2.66f, z + 0.42f}, {0.035f, 0.03f, 0.33f});
    b.wind(0.0f);
}

// Machiya: casa-tienda de dos plantas bajas (tsushi-nikai) con celosia koshi abajo, alero
// intermedio (hisashi), segunda planta retranqueada con ventana de listones (mushiko-mado).
void machiya(MeshBuilder& b, float W, int variant, bool lod) {
    const float hx = W * 0.5f, D = 10.0f, hz = D * 0.5f;
    const bool black = variant == 2, oneFloor = variant == 3;
    const float wallTop = oneFloor ? 3.3f : 5.2f;
    plinth(b, hx, hz);
    if (lod) {
        wall(b, Tex::Boards, 2.5f, 0.7f, black ? kBlack : kWood, {0, wallTop * 0.5f, 0}, {hx, wallTop * 0.5f, hz});
        roofLod(b, hx + 0.1f, hz + 0.6f, wallTop, (hz + 0.6f) * 0.42f, 0.0f, kRoofTone, oneFloor ? Tex::Boards : Tex::Kawara,
                black ? kBlack : kPlaster);
        return;
    }
    // planta baja: piel de tablas en los costados y detras, hasta el forjado (la planta alta apoya sin
    // rendija); delante solo la franja que asoma entre la celosia y el dintel
    const float xw = hx - 0.02f, zf1 = hz - 0.4f, yF = oneFloor ? 3.0f : 3.05f;
    b.surface(Tex::Boards, 2.5f, 0.8f).color(kWood);
    skin(b, {-xw, 0.24f, -hz}, {xw, yF, zf1}, kSkinL | kSkinR | kSkinBack | (oneFloor ? kSkinTop : 0));
    faceQ(b, {-xw, 2.5f, zf1}, {xw, 2.5f, zf1}, {xw, 2.86f, zf1}, {-xw, 2.86f, zf1}, {0, 0, 1});
    wall(b, Tex::Rock, 1.0f, 0.4f, vec3(0.55f), {0, 0.12f, 0}, {hx, 0.12f, hz});  // zocalo de piedra
    if (variant == 1 || variant == 2) {
        // tienda abierta: interior oscuro, celosia a un lado y, en la misma malla, el noren colgado del
        // dintel (color de tela por oficio: canal de acento) y un letrero vertical (kanban) en el pilar
        b.surface(-1).color(vec3(0.06f, 0.05f, 0.045f)).box({-hx * 0.25f, 1.4f, hz - 0.45f}, {hx * 0.62f, 1.25f, 0.1f});
        wall(b, Tex::Lattice, 1.2f, 0.9f, vec3(1.0f), {hx * 0.66f, 1.35f, hz - 0.2f}, {hx * 0.3f, 1.2f, 0.06f});
        shopFront(b, -hx * 0.25f, hx * 0.62f, hz, hx);
    } else {
        wall(b, Tex::Lattice, 1.2f, 0.9f, vec3(1.0f), {0, 1.35f, hz - 0.2f}, {hx - 0.25f, 1.2f, 0.06f});
    }
    // pilares de esquina y dintel
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    for (float s : {-1.0f, 1.0f}) b.box({s * (hx - 0.12f), 1.5f, hz - 0.12f}, {0.12f, 1.5f, 0.12f});
    b.box({0, 2.92f, hz - 0.15f}, {hx, 0.1f, 0.15f});
    if (oneFloor) {
        roof(b, hx + 0.02f, hz + 0.8f, 3.1f, 21.0f, 0.0f, 0.18f, kWood, Tex::Boards);
        return;
    }
    // hisashi (alero intermedio) sobre la calle
    b.surface(Tex::Kawara, 2.4f, 0.85f).color(kRoofTone);
    b.quad({-hx, 2.75f, hz + 1.2f}, {hx, 2.75f, hz + 1.2f}, {hx, 3.47f, hz - 0.7f}, {-hx, 3.47f, hz - 0.7f}, false);
    b.surface(Tex::Wood, 1.5f, 0.3f).color(kDark);
    b.quad({-hx, 2.62f, hz + 1.2f}, {-hx, 2.62f, hz - 0.2f}, {hx, 2.62f, hz - 0.2f}, {hx, 2.62f, hz + 1.2f}, false);
    b.quad({-hx, 2.62f, hz + 1.2f}, {hx, 2.62f, hz + 1.2f}, {hx, 2.75f, hz + 1.2f}, {-hx, 2.75f, hz + 1.2f}, false);
    // segunda planta baja: enlucido (blanco o negro en las dozo-zukuri) y mushiko-mado. Piel sin suelo (apoya
    // en la planta baja) ni techo (lo cubre el tejado)
    const float z2 = hz - 0.7f;
    b.surface(Tex::Plaster, 3.0f, black ? 0.15f : 0.8f).color(black ? kBlack : kPlaster);
    skin(b, {-xw, yF, -hz}, {xw, 5.25f, z2}, kSkinSides);
    b.surface(Tex::Lattice, 0.7f, 0.9f).color(vec3(0.75f));
    const int nWin = W > 6.0f ? 2 : 1;
    for (int i = 0; i < nWin; ++i) {
        const float x = nWin == 1 ? 0.0f : (i == 0 ? -hx * 0.45f : hx * 0.45f);
        b.box({x, 4.2f, z2 + 0.02f}, {std::min(1.3f, hx * 0.38f), 0.42f, 0.06f});
    }
    if (variant == 1) {  // udatsu: alas cortafuegos de enlucido en los costados
        for (float s : {-1.0f, 1.0f}) {
            wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {s * (hx - 0.15f), 4.6f, hz - 1.6f}, {0.15f, 1.5f, 1.2f});
            b.surface(Tex::Kawara, 2.4f, 0.5f).color(kRoofTone * 0.6f).box({s * (hx - 0.15f), 6.2f, hz - 1.6f}, {0.3f, 0.12f, 1.35f});
        }
    }
    const float ridge = roof(b, hx + 0.02f, hz + (black ? 0.8f : 0.6f), 5.2f, black ? 26.0f : 22.0f, 0.0f, black ? 0.35f : 0.2f,
                             black ? kBlack : kPlaster);
    (void)ridge;  // la cumbrera alzada ya va soldada al tejado
}

// Kura: almacen ignifugo de dos plantas, enlucido blanco con namako abajo y tejado pesado
void kura(MeshBuilder& b, bool lod) {
    const float hx = 2.8f, hz = 3.8f;
    plinth(b, hx + 0.1f, hz + 0.1f);
    if (lod) {
        wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 3.3f, 0}, {hx, 3.3f, hz});
        b.pushTRS({0, 6.6f, 0}, ry(kPi * 0.5f));
        roofLod(b, hz + 0.5f, hx + 0.5f, 0.0f, 1.8f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        return;
    }
    wall(b, Tex::Ishigaki, 3.0f, 0.8f, kStone, {0, 0.25f, 0}, {hx + 0.15f, 0.25f, hz + 0.15f});
    plasterBody(b, hx, hz, 0.5f, 6.6f, 1.6f);
    // puerta de doble hoja maciza y ventanas con contraventanas gruesas
    wall(b, Tex::Plaster, 3.0f, 0.3f, vec3(0.55f), {0, 1.6f, hz + 0.12f}, {0.9f, 1.1f, 0.12f});
    b.surface(-1).color(vec3(0.08f)).box({0, 1.55f, hz + 0.25f}, {0.7f, 0.95f, 0.02f});
    for (float s : {-1.0f, 1.0f}) {
        wall(b, Tex::Plaster, 3.0f, 0.5f, vec3(0.7f), {0, 4.6f, s * (hz + 0.08f)}, {0.55f, 0.5f, 0.1f});
        b.surface(-1).color(vec3(0.07f)).box({0, 4.6f, s * (hz + 0.12f)}, {0.38f, 0.35f, 0.02f});
    }
    // tejado: kura con cumbrera en Z (fachada en el hastial)
    b.pushTRS({0, 0, 0}, ry(kPi * 0.5f));
    roof(b, hz + 0.5f, hx + 0.55f, 6.6f, 30.0f, 0.0f, 0.4f, kPlaster);
    b.pop();
}

// Nagaya: casas de vecinos en hilera, de un piso, tablas y puertas de papel cada 2,7 m
void nagaya(MeshBuilder& b, bool lod) {
    const float hx = 9.0f, hz = 2.5f;
    plinth(b, hx, hz, 2.0f);
    if (lod) {
        wall(b, Tex::Boards, 2.5f, 0.7f, kWood, {0, 1.3f, 0}, {hx, 1.3f, hz});
        b.pushTRS({0, 2.6f, 0});
        roofLod(b, hx, hz + 0.5f, 0.0f, 1.1f, 0.0f, vec3(0.55f, 0.5f, 0.45f), Tex::Boards);
        b.pop();
        return;
    }
    wall(b, Tex::Boards, 2.5f, 0.8f, kWood, {0, 1.3f, 0}, {hx, 1.3f, hz});
    for (int i = 0; i < 6; ++i) {
        const float x = -hx + 1.5f + float(i) * 3.0f;
        wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {x, 1.0f, hz + 0.03f}, {0.6f, 0.9f, 0.03f});
        b.surface(-1).color(vec3(0.12f)).box({x + 1.0f, 1.9f, hz + 0.03f}, {0.3f, 0.25f, 0.03f});
    }
    roof(b, hx + 0.3f, hz + 0.5f, 2.6f, 22.0f, 0.0f, 0.12f, kWood, Tex::Boards, vec3(0.62f, 0.58f, 0.52f));
}

// Dobei: tapia de tierra enlucida con zocalo de piedra y caperuza de teja (12 m)
void dobei(MeshBuilder& b, float len, bool castle, bool lod) {
    const float hl = len * 0.5f;
    wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 1.3f, 0}, {hl, 1.0f, 0.3f});
    if (lod) {
        b.pushTRS({0, 2.3f, 0});
        roofLod(b, hl, 0.6f, 0.0f, 0.35f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        return;
    }
    wall(b, castle ? Tex::Ishigaki : Tex::Namako, castle ? 3.0f : 1.2f, 0.9f, vec3(1.0f), {0, 0.3f, 0}, {hl + 0.02f, 0.3f, 0.34f});
    if (castle) {  // troneras (sama): triangulos y cuadrados oscuros
        b.surface(-1).color(vec3(0.05f));
        for (float x = -hl + 1.0f; x < hl; x += 2.0f)
            for (float s : {-1.0f, 1.0f}) b.box({x, 1.5f, s * 0.31f}, {0.14f, 0.14f, 0.01f});
    }
    roof(b, hl, 0.62f, 2.3f, 30.0f, 0.0f, 0.08f, kPlaster, Tex::Plaster, kRoofTone, Tex::Kawara, 1);  // tejadillo: 2 anillos bastan
}

// Nagaya-mon: casa larga del perimetro de una residencia de daimyo; 'gate' abre una puerta
void nagayaMon(MeshBuilder& b, bool gate, bool lod) {
    const float hx = 10.0f, hz = 3.0f;
    if (lod) {
        plasterBody(b, hx, hz, 0.0f, 5.0f, 0.0f);
        b.pushTRS({0, 5.0f, 0});
        roofLod(b, hx + 0.4f, hz + 0.6f, 0.0f, 1.6f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        return;
    }
    if (!gate) {
        plasterBody(b, hx, hz, 0.0f, 5.0f, 1.8f);
        barredWindows(b, hx, hz, 2.8f, 5);
    } else {  // dos cuerpos y un portalon de madera con tejadillo propio
        for (float s : {-1.0f, 1.0f}) {
            b.pushTRS({s * 6.0f, 0, 0});
            plasterBody(b, 4.0f, hz, 0.0f, 5.0f, 1.8f);
            barredWindows(b, 4.0f, hz, 2.8f, 2);
            b.pop();
        }
        wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 4.6f, 0}, {2.0f, 0.4f, hz});
        b.surface(Tex::Boards, 2.5f, 0.8f).color(kDark * 1.4f);
        for (float s : {-1.0f, 1.0f}) b.box({s * 1.05f, 2.0f, hz - 0.4f}, {0.95f, 2.0f, 0.08f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float s : {-1.0f, 1.0f}) b.box({s * 2.05f, 2.1f, hz - 0.3f}, {0.18f, 2.1f, 0.25f});
        b.box({0, 4.15f, hz - 0.3f}, {2.3f, 0.12f, 0.3f});
    }
    roof(b, hx + 0.5f, hz + 0.7f, 5.0f, 24.0f, 1.0f, 0.2f, kPlaster);
}

// Goten: salon principal con suelo elevado, paneles shoji, engawa y gran tejado irimoya
void goten(MeshBuilder& b, bool lod) {
    const float hx = 12.0f, hz = 8.0f;
    if (lod) {
        wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {0, 2.2f, 0}, {hx, 2.2f, hz});
        b.pushTRS({0, 4.0f, 0});
        roofLod(b, hx + 1.5f, hz + 1.5f, 0.0f, 4.5f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        return;
    }
    wall(b, Tex::Ishigaki, 3.0f, 0.8f, kStone, {0, 0.4f, 0}, {hx + 1.6f, 0.4f, hz + 1.6f});
    wall(b, Tex::Wood, 1.5f, 0.6f, kWood, {0, 0.95f, 0}, {hx + 1.4f, 0.15f, hz + 1.4f});  // engawa
    wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {0, 2.4f, 0}, {hx, 1.4f, hz});
    wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 3.95f, 0}, {hx, 0.25f, hz});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    for (float x = -hx; x <= hx + 0.01f; x += hx / 4.0f)
        for (float s : {-1.0f, 1.0f}) b.box({x, 2.5f, s * hz}, {0.13f, 1.5f, 0.13f});
    roof(b, hx + 2.2f, hz + 2.2f, 4.2f, 30.0f, 0.55f, 0.35f, kPlaster);
}

// Torre de varios pisos (yagura): cuerpos de enlucido con faldones a cuatro aguas y remate irimoya
void yagura(MeshBuilder& b, int floors, float hx, float hz, float floorH, bool chidori) {
    float y = 0.0f;
    for (int k = 0; k < floors; ++k) {
        const float sx = hx * (1.0f - 0.2f * float(k)), sz = hz * (1.0f - 0.2f * float(k));
        plasterBody(b, sx, sz, y, y + floorH, k == 0 ? 1.2f : 0.0f);
        barredWindows(b, sx, sz, y + floorH * 0.55f, std::max(2, int(sx / 2.2f)), 0.9f, 0.7f);
        y += floorH;
        if (k + 1 < floors) {
            roof(b, sx + 1.3f, sz + 1.3f, y + 0.4f, 28.0f, 1.0f, 0.3f, kPlaster);
            if (chidori && k == floors - 2) {  // chidori-hafu: hastiales triangulares en el faldon
                b.surface(Tex::Plaster, 3.0f, 0.8f).color(kPlaster);
                const float zz = sz + 0.8f, w = sx * 0.35f;
                for (float s : {-1.0f, 1.0f})
                    b.triangle({-w, y + 0.6f, s * zz}, {w, y + 0.6f, s * zz}, {0, y + 2.2f, s * zz}, {0, 0, s});
            }
            y += 0.6f;
        } else {
            roof(b, sx + 1.4f, sz + 1.4f, y + 0.3f, 30.0f, 0.5f, 0.35f, kPlaster);
        }
    }
}

// Pagoda de cinco pisos bermellon (Senso-ji, Kan'ei-ji)
void pagoda5(MeshBuilder& b) {
    b.surface(Tex::Ishigaki, 3.0f, 0.8f).color(kStone).box({0, 0.5f, 0}, {5.4f, 0.5f, 5.4f});
    float y = 1.0f;
    for (int k = 0; k < 5; ++k) {
        const float w = 3.3f - float(k) * 0.32f, h = 3.4f - float(k) * 0.2f;
        wall(b, Tex::Wood, 0.6f, 0.15f, kPlaster * 0.9f, {0, y + h * 0.5f, 0}, {w - 0.08f, h * 0.5f, w - 0.08f});
        b.surface(Tex::Wood, 1.5f, 0.2f).color(kVermilion);
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j)
                if (i != 0 || j != 0) b.box({float(i) * w, y + h * 0.5f, float(j) * w}, {0.17f, h * 0.5f, 0.17f});
        b.box({0, y + h - 0.18f, 0}, {w + 0.05f, 0.18f, w + 0.05f});
        for (int s = 0; s < 4; ++s)
            b.pushTRS({0, 0, 0}, ry(float(s) * kPi * 0.5f)).color(kVermilion * 0.6f).box({0, y + h * 0.45f, w}, {w * 0.3f, h * 0.32f, 0.05f}).pop();
        b.surface(Tex::Wood, 1.5f, 0.2f).color(kVermilion * 0.8f).box({0, y + h + 0.25f, 0}, {w + 0.8f, 0.25f, w + 0.8f});
        roof(b, w + 2.4f, w + 2.4f, y + h + 0.75f, 24.0f, 1.0f, 0.3f, kPlaster, Tex::Plaster, vec3(0.8f));
        y += h + 2.4f;
    }
    b.surface(Tex::Rock, 1.0f, 0.1f).color(vec3(0.28f, 0.24f, 0.16f));
    b.cylinder(y - 0.6f, y + 0.3f, 0.9f, 0.7f, 6, true);
    b.cylinder(y + 0.3f, y + 8.0f, 0.14f, 0.1f, 6, false);
    for (int i = 0; i < 9; ++i) b.cylinder(y + 1.0f + float(i) * 0.6f, y + 1.12f + float(i) * 0.6f, 0.55f, 0.55f, 8, true);
}

// Puente de madera en arco (taikobashi bajo) a lo largo de X: tablero con la cara superior en
// y = 0 en los extremos y 'rise' en el centro; pilas de madera y barandilla (con giboshi)
void woodBridge(MeshBuilder& b, float span, float width, float rise, int piers, bool giboshi) {
    const int seg = std::max(6, int(span / 4.0f));
    const float hl = span * 0.5f, hw = width * 0.5f;
    auto yAt = [&](float x) { const float u = x / hl; return rise * (1.0f - u * u); };
    for (int i = 0; i < seg; ++i) {
        const float x0 = -hl + span * float(i) / float(seg), x1 = -hl + span * float(i + 1) / float(seg);
        const float y0 = yAt(x0), y1 = yAt(x1);
        b.surface(Tex::Boards, 2.5f, 0.7f).color(kWood * 1.1f);
        b.quad({x0, y0, -hw}, {x0, y0, hw}, {x1, y1, hw}, {x1, y1, -hw}, false);  // tablero
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        b.quad({x0, y0 - 0.5f, hw}, {x1, y1 - 0.5f, hw}, {x1, y1, hw}, {x0, y0, hw}, false);
        b.quad({x1, y1 - 0.5f, -hw}, {x0, y0 - 0.5f, -hw}, {x0, y0, -hw}, {x1, y1, -hw}, false);
        b.quad({x0, y0 - 0.5f, -hw}, {x1, y1 - 0.5f, -hw}, {x1, y1 - 0.5f, hw}, {x0, y0 - 0.5f, hw}, false);
        for (float s : {-1.0f, 1.0f}) {  // pasamanos
            const vec3 a(x0, y0 + 1.05f, s * (hw - 0.1f)), c(x1, y1 + 1.05f, s * (hw - 0.1f));
            limb(b, a, c, 0.07f, 0.07f, 4);
            limb(b, a - vec3(0, 0.55f, 0), c - vec3(0, 0.55f, 0), 0.05f, 0.05f, 4);
        }
    }
    const int posts = seg / 2 + 1;
    for (int i = 0; i <= posts; ++i) {
        const float x = -hl + span * float(i) / float(posts);
        for (float s : {-1.0f, 1.0f}) {
            b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
            b.box({x, yAt(x) + 0.6f, s * (hw - 0.1f)}, {0.1f, 0.6f, 0.1f});
            if (giboshi && (i == 0 || i == posts || i == posts / 2)) {  // remate de bronce en cebolla
                b.surface(Tex::Rock, 1.0f, 0.1f).color(vec3(0.30f, 0.34f, 0.26f));
                b.flat(false).sphere({x, yAt(x) + 1.35f, s * (hw - 0.1f)}, {0.2f, 0.28f, 0.2f}, 0, 0.0f).flat(true);
            }
        }
    }
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark * 0.8f);
    for (int i = 1; i <= piers; ++i) {
        const float x = -hl + span * float(i) / float(piers + 1);
        for (float z = -hw + 0.6f; z <= hw - 0.5f; z += std::max(1.2f, (width - 1.2f) / 3.0f))
            b.pushTRS({x, -6.0f, z}).cylinder(0.0f, yAt(x) + 5.5f, 0.22f, 0.2f, 6, false).pop();
        b.box({x, yAt(x) - 0.7f, 0}, {0.2f, 0.15f, hw});
    }
}

// Casa-tienda de tres plantas: planta baja de tienda, segunda con balcon y un mirador (boro) encima
void machiya3(MeshBuilder& b, bool lod) {
    const float hx = 3.6f, hz = 5.0f;
    plinth(b, hx, hz);
    if (lod) {
        wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 2.9f, 0}, {hx, 2.9f, hz});
        b.pushTRS({0, 5.8f, 0});
        roofLod(b, hx + 0.5f, hz + 0.5f, 0.0f, 1.6f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 7.2f, -0.5f}, {hx * 0.6f, 1.4f, hz * 0.5f});
        b.pushTRS({0, 8.6f, -0.5f});
        roofLod(b, hx * 0.6f + 0.6f, hz * 0.5f + 0.6f, 0.0f, 1.3f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        return;
    }
    {  // planta baja: piel de tablas hasta la planta alta (sin rendija); delante, tienda abierta y franja alta
        const float xw = hx - 0.02f, zf1 = hz - 0.4f;
        b.surface(Tex::Boards, 2.5f, 0.8f).color(kWood);
        skin(b, {-xw, 0.24f, -hz}, {xw, 3.1f, zf1}, kSkinL | kSkinR | kSkinBack);
        faceQ(b, {-xw, 0.24f, zf1}, {xw, 0.24f, zf1}, {xw, 2.86f, zf1}, {-xw, 2.86f, zf1}, {0, 0, 1});
    }
    wall(b, Tex::Rock, 1.0f, 0.4f, vec3(0.55f), {0, 0.12f, 0}, {hx, 0.12f, hz});
    b.surface(-1).color(vec3(0.06f, 0.05f, 0.045f)).box({0, 1.4f, hz - 0.45f}, {hx * 0.7f, 1.25f, 0.1f});
    shopFront(b, 0.0f, hx * 0.7f, hz, hx);
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    for (float s : {-1.0f, 1.0f}) b.box({s * (hx - 0.12f), 2.9f, hz - 0.12f}, {0.12f, 2.9f, 0.12f});
    b.box({0, 2.92f, hz - 0.15f}, {hx, 0.1f, 0.15f});
    // hisashi y segunda planta de altura completa, con balcon de madera sobre la calle
    b.surface(Tex::Kawara, 2.4f, 0.85f).color(kRoofTone);
    b.quad({-hx, 2.75f, hz + 1.1f}, {hx, 2.75f, hz + 1.1f}, {hx, 3.3f, hz - 0.3f}, {-hx, 3.3f, hz - 0.3f}, false);
    b.surface(Tex::Plaster, 3.0f, 0.8f).color(kPlaster);
    skin(b, {-(hx - 0.02f), 3.1f, -hz}, {hx - 0.02f, 5.9f, hz - 0.6f}, kSkinSides);
    wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {0, 4.4f, hz - 0.58f}, {hx - 0.5f, 0.9f, 0.04f});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    b.box({0, 3.42f, hz + 0.2f}, {hx, 0.06f, 0.5f});           // suelo del balcon
    b.box({0, 4.25f, hz + 0.66f}, {hx, 0.05f, 0.04f});         // baranda
    for (float x = -hx + 0.1f; x <= hx; x += 0.45f) b.box({x, 3.85f, hz + 0.66f}, {0.03f, 0.4f, 0.03f});
    roof(b, hx + 0.3f, hz + 0.9f, 5.9f, 24.0f, 1.0f, 0.22f, kPlaster);  // faldon a cuatro aguas
    // mirador de la tercera planta
    b.pushTRS({0, 5.9f, -0.6f});
    wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 1.2f, 0}, {hx * 0.62f, 1.2f, hz * 0.5f});
    b.surface(Tex::Lattice, 0.7f, 0.9f).color(vec3(0.75f)).box({0, 1.3f, hz * 0.5f + 0.02f}, {hx * 0.45f, 0.45f, 0.05f});
    roof(b, hx * 0.62f + 0.6f, hz * 0.5f + 0.6f, 2.4f, 28.0f, 0.4f, 0.2f, kPlaster);
    b.pop();
}

// Posada (hatago): dos plantas, entrada de tierra con noren y un balcon corrido con barandilla
void hatago(MeshBuilder& b, bool lod) {
    const float hx = 6.0f, hz = 5.0f;
    plinth(b, hx, hz);
    if (lod) {
        wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {0, 2.9f, 0}, {hx, 2.9f, hz});
        b.pushTRS({0, 5.8f, 0});
        roofLod(b, hx + 0.8f, hz + 0.8f, 0.0f, 2.2f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        return;
    }
    {  // planta baja: piel de tablas hasta la planta alta; delante, la franja sobre la entrada y los shoji
        const float xw = hx - 0.02f, zf1 = hz - 0.4f;
        b.surface(Tex::Boards, 2.5f, 0.8f).color(kWood);
        skin(b, {-xw, 0.24f, -hz}, {xw, 3.2f, zf1}, kSkinL | kSkinR | kSkinBack);
        faceQ(b, {-xw, 0.24f, zf1}, {xw, 0.24f, zf1}, {xw, 3.0f, zf1}, {-xw, 3.0f, zf1}, {0, 0, 1});
    }
    wall(b, Tex::Rock, 1.0f, 0.4f, vec3(0.55f), {0, 0.12f, 0}, {hx, 0.12f, hz});
    b.surface(-1).color(vec3(0.07f, 0.06f, 0.05f)).box({-hx * 0.45f, 1.4f, hz - 0.35f}, {1.6f, 1.25f, 0.1f});  // doma
    wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {hx * 0.3f, 1.4f, hz - 0.22f}, {hx * 0.62f, 1.1f, 0.05f});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    for (float x = -hx + 0.12f; x <= hx; x += hx / 3.0f) b.box({x, 1.5f, hz - 0.12f}, {0.12f, 1.5f, 0.12f});
    b.surface(Tex::Kawara, 2.4f, 0.85f).color(kRoofTone);
    b.quad({-hx, 2.7f, hz + 1.0f}, {hx, 2.7f, hz + 1.0f}, {hx, 3.25f, hz - 0.3f}, {-hx, 3.25f, hz - 0.3f}, false);
    // segunda planta: shoji detras del balcon corrido, que vuela 1,1 m sobre la calle
    b.surface(Tex::Plaster, 3.0f, 0.8f).color(kPlaster);
    skin(b, {-(hx - 0.02f), 3.2f, -hz}, {hx - 0.02f, 6.0f, hz - 0.8f}, kSkinSides);
    wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {0, 4.5f, hz - 0.78f}, {hx - 0.4f, 1.0f, 0.04f});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kWood * 0.75f);
    b.box({0, 3.45f, hz + 0.3f}, {hx + 0.2f, 0.07f, 0.8f});
    b.box({0, 4.25f, hz + 1.05f}, {hx + 0.2f, 0.05f, 0.05f});
    b.box({0, 3.7f, hz + 1.05f}, {hx + 0.2f, 0.18f, 0.03f});
    for (float x = -hx; x <= hx + 0.01f; x += 0.6f) b.box({x, 3.85f, hz + 1.05f}, {0.03f, 0.4f, 0.03f});
    for (float x = -hx + 0.1f; x <= hx; x += hx / 3.0f) b.box({x, 4.6f, hz + 1.05f}, {0.07f, 1.2f, 0.07f});
    roof(b, hx + 0.5f, hz + 1.4f, 6.1f, 25.0f, 0.5f, 0.25f, kPlaster);
}

// Casa de te de paja: pilares, cuerpo abierto delante y tejado de paja grueso a cuatro aguas
void chaya(MeshBuilder& b, bool lod) {
    const float hx = 4.0f, hz = 3.2f;
    plinth(b, hx, hz, 2.5f);
    const vec3 thatch(0.78f, 0.68f, 0.5f);
    if (lod) {
        wall(b, Tex::Boards, 2.5f, 0.7f, kWood, {0, 1.2f, -0.6f}, {hx, 1.2f, hz - 0.6f});
        b.pushTRS({0, 2.4f, 0});
        roofLod(b, hx + 0.9f, hz + 0.9f, 0.0f, 2.6f, 0.0f, thatch, Tex::DryGrass);
        b.pop();
        return;
    }
    wall(b, Tex::Wood, 1.5f, 0.6f, kWood, {0, 0.25f, 0}, {hx, 0.08f, hz});  // tarima
    wall(b, Tex::Boards, 2.5f, 0.8f, kWood, {0, 1.3f, -hz + 0.6f}, {hx - 0.05f, 1.15f, 0.5f});
    wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {-hx + 0.08f, 1.3f, -0.4f}, {0.04f, 1.0f, hz - 0.8f});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    for (float x : {-hx + 0.15f, 0.0f, hx - 0.15f})
        for (float z : {-hz + 0.15f, hz - 0.15f}) b.box({x, 1.25f, z}, {0.1f, 1.25f, 0.1f});
    b.surface(Tex::Cloth, 1.0f, 0.3f).color(vec3(0.75f, 0.18f, 0.12f)).box({0, 0.4f, hz - 0.8f}, {hx - 0.6f, 0.04f, 0.6f});  // tapiz rojo
    // paja: dos faldones gruesos (con canto visible) y cumbrera atada
    const float ye = 2.35f;
    roof(b, hx + 0.9f, hz + 0.9f, ye, 38.0f, 0.6f, 0.45f, kWood, Tex::Boards, thatch, Tex::DryGrass);
}

// Casa pobre de tablas con tejado de tablillas sujetas con piedras
void itabuki(MeshBuilder& b, bool lod) {
    const float hx = 3.2f, hz = 3.6f;
    plinth(b, hx, hz, 2.5f);
    if (lod) {
        wall(b, Tex::Boards, 2.5f, 0.7f, kWood * 0.8f, {0, 1.3f, 0}, {hx, 1.3f, hz});
        b.pushTRS({0, 2.6f, 0});
        roofLod(b, hx + 0.5f, hz + 0.5f, 0.0f, 1.1f, 0.0f, kWood * 0.6f, Tex::Boards);
        b.pop();
        return;
    }
    wall(b, Tex::Boards, 2.5f, 0.85f, kWood * 0.8f, {0, 1.3f, 0}, {hx, 1.3f, hz});
    b.surface(Tex::Shoji, 1.2f, 0.9f).color(vec3(0.85f)).box({-hx * 0.4f, 1.0f, hz + 0.03f}, {0.7f, 0.95f, 0.04f});
    b.surface(Tex::Lattice, 1.0f, 0.9f).color(vec3(0.8f)).box({hx * 0.45f, 1.5f, hz + 0.03f}, {0.6f, 0.4f, 0.05f});
    const vec3 shingle = kWood * 0.62f;
    const float ridge = roof(b, hx + 0.45f, hz + 0.6f, 2.6f, 17.0f, 0.0f, 0.1f, kWood * 0.7f, Tex::Boards, shingle, Tex::Boards);
    // piedras y listones sobre el tejado
    b.surface(Tex::Rock, 1.0f, 0.5f).color(vec3(0.6f));
    const float t = std::tan(glm::radians(17.0f));
    for (float s : {-1.0f, 1.0f})
        for (float x = -hx; x <= hx; x += 1.1f) {
            const float z = s * (hz + 0.6f) * 0.5f;
            b.box({x + 0.2f * s, 2.6f + (hz + 0.6f - std::abs(z)) * t + 0.12f, z}, {0.18f, 0.12f, 0.16f});
        }
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    for (float s : {-1.0f, 1.0f}) b.box({0, 2.6f + (hz + 0.6f) * 0.5f * t + 0.05f, s * (hz + 0.6f) * 0.5f}, {hx + 0.4f, 0.04f, 0.06f});
    (void)ridge;
}

// Casa de muro de barro ocre (tsuchikabe), planta y media con ventanitas y tejado a cuatro aguas bajo
void tsuchikabe(MeshBuilder& b, bool lod) {
    const float hx = 3.5f, hz = 4.0f;
    const vec3 ochre(0.78f, 0.6f, 0.42f);
    plinth(b, hx, hz);
    if (lod) {
        wall(b, Tex::Mud, 2.0f, 0.7f, ochre, {0, 2.0f, 0}, {hx, 2.0f, hz});
        b.pushTRS({0, 4.0f, 0});
        roofLod(b, hx + 0.6f, hz + 0.6f, 0.0f, 1.4f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        return;
    }
    wall(b, Tex::Rock, 1.0f, 0.4f, vec3(0.5f), {0, 0.2f, 0}, {hx + 0.05f, 0.2f, hz + 0.05f});
    wall(b, Tex::Mud, 2.0f, 0.85f, ochre, {0, 2.2f, 0}, {hx, 1.8f, hz});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    for (float sx : {-1.0f, 1.0f})
        for (float sz : {-1.0f, 1.0f}) b.box({sx * (hx - 0.1f), 2.0f, sz * (hz - 0.1f)}, {0.12f, 2.0f, 0.12f});
    b.box({0, 3.95f, hz}, {hx, 0.1f, 0.08f});
    b.box({0, 1.25f, hz + 0.03f}, {0.75f, 1.05f, 0.04f});  // puerta de madera
    barredWindows(b, hx, hz, 3.0f, 2, 0.7f, 0.5f);
    roof(b, hx + 0.7f, hz + 0.7f, 4.05f, 22.0f, 1.0f, 0.2f, ochre);
}

// Almacen negro de tres plantas (enlucido de laca negra), con cumbrera monumental
void kuroKura(MeshBuilder& b, bool lod) {
    const float hx = 2.8f, hz = 3.8f, H = 9.6f;
    plinth(b, hx + 0.1f, hz + 0.1f);
    if (lod) {
        wall(b, Tex::Plaster, 3.0f, 0.15f, kBlack, {0, H * 0.5f, 0}, {hx, H * 0.5f, hz});
        b.pushTRS({0, H, 0}, ry(kPi * 0.5f));
        roofLod(b, hz + 0.5f, hx + 0.5f, 0.0f, 1.8f, 0.0f, kRoofTone, Tex::Kawara);
        b.pop();
        return;
    }
    wall(b, Tex::Ishigaki, 3.0f, 0.8f, kStone, {0, 0.25f, 0}, {hx + 0.15f, 0.25f, hz + 0.15f});
    plasterBody(b, hx, hz, 0.5f, H, 1.4f, true);
    for (float y : {3.4f, 6.4f}) wall(b, Tex::Plaster, 3.0f, 0.15f, kBlack * 0.8f, {0, y, 0}, {hx + 0.12f, 0.1f, hz + 0.12f});  // impostas
    wall(b, Tex::Plaster, 3.0f, 0.3f, vec3(0.3f), {0, 1.6f, hz + 0.12f}, {0.9f, 1.1f, 0.12f});
    for (float y : {4.8f, 7.8f})
        for (float s : {-1.0f, 1.0f}) {
            wall(b, Tex::Plaster, 3.0f, 0.3f, vec3(0.35f), {0, y, s * (hz + 0.08f)}, {0.55f, 0.5f, 0.1f});
            b.surface(-1).color(vec3(0.05f)).box({0, y, s * (hz + 0.12f)}, {0.38f, 0.35f, 0.02f});
        }
    b.pushTRS({0, 0, 0}, ry(kPi * 0.5f));
    const float ridge = roof(b, hz + 0.5f, hx + 0.55f, H, 30.0f, 0.0f, 0.4f, kBlack);
    b.surface(Tex::Plaster, 3.0f, 0.15f).color(kBlack).box({0, ridge + 0.4f, 0}, {hz + 0.2f, 0.3f, 0.3f});
    b.pop();
}

// Campanario (shoro): base de piedra, cuatro pilares inclinados, campana de bronce y tejado irimoya
void shoro(MeshBuilder& b) {
    wall(b, Tex::Ishigaki, 3.0f, 0.8f, kStone, {0, 0.6f, 0}, {3.2f, 0.6f, 3.2f});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
    for (float sx : {-1.0f, 1.0f})
        for (float sz : {-1.0f, 1.0f}) b.pushTRS({sx * 2.2f, 1.2f, sz * 2.2f}, rz(-sx * 0.05f) * rx(sz * 0.05f)).box({0, 2.2f, 0}, {0.16f, 2.2f, 0.16f}).pop();
    b.box({0, 4.6f, 0}, {2.5f, 0.12f, 0.15f});
    b.surface(Tex::Rock, 1.0f, 0.3f).color(vec3(0.35f, 0.42f, 0.36f));  // bronce verdoso
    b.pushTRS({0, 2.4f, 0}).cylinder(0.0f, 2.0f, 0.75f, 0.62f, 10).pop();
    b.sphere({0, 4.35f, 0}, {0.62f, 0.3f, 0.62f}, 1);
    roof(b, 3.4f, 3.4f, 5.0f, 32.0f, 0.5f, 0.3f, kWood, Tex::Boards);
}

// Salon de templo con tejado de cobre (verdete): planta cuadrada, engawa y gran irimoya
void copperHall(MeshBuilder& b) {
    const float hx = 8.0f, hz = 7.0f;
    plinth(b, hx + 1.2f, hz + 1.2f);
    wall(b, Tex::Ishigaki, 3.0f, 0.8f, kStone, {0, 0.4f, 0}, {hx + 1.2f, 0.4f, hz + 1.2f});
    wall(b, Tex::Wood, 1.5f, 0.6f, kWood, {0, 0.9f, 0}, {hx + 1.0f, 0.12f, hz + 1.0f});
    wall(b, Tex::Boards, 2.5f, 0.8f, kWood * 0.9f, {0, 2.9f, -0.3f}, {hx, 1.9f, hz - 0.3f});
    wall(b, Tex::Lattice, 1.2f, 0.9f, vec3(1.0f), {0, 2.4f, hz - 0.28f}, {hx - 1.0f, 1.4f, 0.05f});
    b.surface(Tex::Wood, 1.5f, 0.4f).color(kVermilion * 0.9f);
    for (float x = -hx; x <= hx + 0.01f; x += hx / 2.0f)
        for (float s : {-1.0f, 1.0f}) b.box({x, 2.9f, s * hz}, {0.18f, 1.9f, 0.18f});
    for (int i = 0; i < 4; ++i) b.surface(Tex::Limestone, 1.0f, 0.6f).color(vec3(0.8f)).box({0, 0.12f + 0.2f * float(i), hz + 1.9f - 0.35f * float(i)}, {2.5f, 0.1f, 0.2f});
    const vec3 copper(0.42f, 0.66f, 0.58f);
    roof(b, hx + 2.6f, hz + 2.6f, 5.0f, 34.0f, 0.55f, 0.4f, kWood, Tex::Boards, copper, Tex::Boards);
}

// Palacio: gran salon sobre un podio de granito, columnas lacadas, muros blancos y una cubierta doble de
// tejas negras con remates dorados. Fachada hacia +Z; escalones del podio delante.
void palace(MeshBuilder& b) {
    const float hx = 21.0f, hz = 12.0f;
    // podio y escalones
    wall(b, Tex::Limestone, 2.0f, 0.75f, vec3(0.9f), {0, 0.45f - 1.0f, 0}, {hx + 4.0f, 1.45f, hz + 3.5f});
    for (int i = 0; i < 4; ++i)
        wall(b, Tex::Limestone, 2.0f, 0.75f, vec3(0.85f), {0, 0.11f + 0.225f * float(i) - 0.5f, hz + 3.5f + 1.6f - 0.45f * float(i)}, {7.0f, 0.5f, 0.25f});
    // galeria (engawa) y cuerpo
    wall(b, Tex::Wood, 1.5f, 0.6f, kWood * 0.8f, {0, 1.05f, 0}, {hx + 2.0f, 0.15f, hz + 2.0f});
    wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 4.6f, 0}, {hx - 0.2f, 3.4f, hz - 0.2f});
    wall(b, Tex::Shoji, 1.2f, 0.9f, vec3(1.0f), {0, 3.0f, hz - 0.16f}, {hx - 1.0f, 1.8f, 0.05f});
    wall(b, Tex::Lattice, 1.0f, 0.9f, vec3(0.6f), {0, 6.3f, hz - 0.16f}, {hx - 1.0f, 0.7f, 0.05f});
    b.surface(Tex::Wood, 1.5f, 0.3f).color(kBlack * 1.1f);
    for (float x = -hx; x <= hx + 0.01f; x += hx / 5.0f)
        for (float s : {-1.0f, 1.0f}) b.box({x, 4.6f, s * hz}, {0.3f, 3.5f, 0.3f});
    for (float s : {-1.0f, 1.0f}) b.box({s * hx, 4.6f, 0}, {0.3f, 3.5f, 0.3f});
    b.box({0, 8.0f, hz}, {hx + 0.3f, 0.22f, 0.3f});
    b.box({0, 1.9f, hz}, {hx + 0.3f, 0.1f, 0.25f});
    // baranda de la galeria
    b.surface(Tex::Wood, 1.5f, 0.3f).color(kVermilion * 0.85f);
    for (float s : {-1.0f, 1.0f}) b.box({s * (hx * 0.5f + 4.5f), 1.75f, hz + 2.0f}, {hx * 0.5f - 2.5f, 0.05f, 0.05f});
    // faldon inferior (mokoshi) y cubierta principal irimoya, muy volada
    roof(b, hx + 3.2f, hz + 3.2f, 8.4f, 24.0f, 1.0f, 0.45f, kPlaster, Tex::Plaster, vec3(0.55f));
    b.pushTRS({0, 8.6f, 0});
    wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 1.4f, 0}, {hx - 2.5f, 1.4f, hz - 2.5f});
    const float ridge = roof(b, hx + 1.5f, hz + 1.5f, 3.4f, 33.0f, 0.5f, 0.5f, kBlack * 1.6f, Tex::Lattice, vec3(0.55f));
    // remates dorados de la cumbrera y pinaculo central
    b.surface(Tex::Wood, 1.5f, 0.15f).matFX(Fx::Gold).color(vec3(0.95f, 0.78f, 0.3f));
    for (float s : {-1.0f, 1.0f}) b.box({s * (hx - 3.2f), ridge + 1.0f, 0}, {0.35f, 0.9f, 0.45f});
    b.box({0, ridge + 0.5f, 0}, {0.5f, 0.5f, 0.5f});
    b.matFX(0);
    b.pop();
}

// Puerta del palacio: dos torreones de enlucido con zocalo de piedra y una gran cubierta que los une
void palaceGate(MeshBuilder& b) {
    for (float s : {-1.0f, 1.0f}) {
        wall(b, Tex::Ishigaki, 3.0f, 0.8f, kStone, {s * 7.6f, 0.6f, 0}, {1.7f, 0.6f, 2.7f});
        wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {s * 7.6f, 3.8f, 0}, {1.6f, 2.6f, 2.6f});
        b.surface(Tex::Wood, 1.5f, 0.3f).color(kBlack * 1.2f).box({s * 6.1f, 3.8f, 2.3f}, {0.3f, 3.8f, 0.3f});
    }
    b.surface(Tex::Wood, 1.5f, 0.3f).color(kBlack * 1.2f);
    b.box({0, 6.6f, 2.3f}, {7.0f, 0.3f, 0.3f});
    b.box({0, 6.6f, -2.3f}, {7.0f, 0.3f, 0.3f});
    b.surface(Tex::Boards, 2.5f, 0.6f).color(kWood * 0.7f).box({0, 7.0f, 0}, {9.2f, 0.15f, 2.8f});
    const float ridge = roof(b, 11.0f, 4.6f, 7.6f, 30.0f, 0.45f, 0.4f, kBlack * 1.6f, Tex::Lattice, vec3(0.55f));
    b.surface(Tex::Wood, 1.5f, 0.15f).matFX(Fx::Gold).color(vec3(0.95f, 0.78f, 0.3f));
    for (float s : {-1.0f, 1.0f}) b.box({s * 7.2f, ridge + 0.7f, 0}, {0.25f, 0.6f, 0.3f});
    b.matFX(0);
}
} // namespace

MeshId buildStairs(Renderer& r, float run, float rise, float halfW, int flights, float landing, float parapet, bool grand) {
    MeshBuilder b;
    const float rf = rise / float(flights);
    const int n = std::max(2, int(std::round(rf / (grand ? 0.26f : 0.19f))));
    const float tread = run / float(n), riser = rf / float(n);
    const int stepTex = grand ? Tex::Limestone : Tex::Rock;
    const vec3 stepCol = grand ? vec3(0.92f) : vec3(0.7f);
    const float slope = std::atan2(rf, run);
    float x = 0.0f, y = 0.0f;
    auto cheek = [&](float x0, float y0, float len, float dy, float s) {  // muro lateral inclinado
        const float a = std::atan2(dy, len), l = std::sqrt(len * len + dy * dy);
        const float zc = s * (halfW + (parapet > 0.0f ? 0.35f : 0.2f));
        const float hw = parapet > 0.0f ? 0.35f : 0.2f;
        const float top = parapet > 0.0f ? parapet : 0.22f;
        b.pushTRS({x0 + len * 0.5f, y0 + dy * 0.5f, zc}, rz(a));
        b.surface(parapet > 0.0f ? Tex::Ishigaki : Tex::Rock, 3.0f, 0.85f).color(grand ? vec3(0.95f) : vec3(0.72f));
        b.box({0, (top - 1.6f) * 0.5f, 0}, {l * 0.5f + (parapet > 0.0f ? 0.35f : 0.0f), (top + 1.6f) * 0.5f, hw});
        if (parapet > 0.0f) b.surface(Tex::Limestone, 2.0f, 0.7f).color(vec3(0.8f)).box({0, top + 0.08f, 0}, {l * 0.5f + 0.4f, 0.08f, hw + 0.08f});
        b.pop();
    };
    // cara de una sola cara orientada hacia 'out' (nada de dobles caras: solo se ve desde fuera)
    auto face = [&](vec3 p0, vec3 p1, vec3 p2, vec3 p3, vec3 out) {
        if (glm::dot(glm::cross(p1 - p0, p2 - p0), out) < 0.0f) std::swap(p1, p3);
        b.quad(p0, p1, p2, p3, false);
    };
    // muro lateral macizo (escalinata monumental): de y = -1 hasta la linea de peldanos + pretil.
    // Solo su piel: cara exterior, cara interior por encima de los peldanos, albardilla y goterón.
    auto sideWall = [&](float x0, float y0, float x1, float y1, float s) {
        const float zi = s * halfW, zo = s * (halfW + 0.9f), zl = zo + s * 0.08f, top = parapet;
        const vec3 outZ(0, 0, s), inZ(0, 0, -s), up(0, 1, 0);
        b.surface(Tex::Ishigaki, 3.0f, 0.85f).color(vec3(0.95f));
        face({x0, -1.0f, zo}, {x1, -1.0f, zo}, {x1, y1 + top - 0.18f, zo}, {x0, y0 + top - 0.18f, zo}, outZ);
        face({x0, y0, zi}, {x1, y1, zi}, {x1, y1 + top, zi}, {x0, y0 + top, zi}, inZ);
        b.surface(Tex::Limestone, 2.0f, 0.7f).color(vec3(0.82f));
        face({x0, y0 + top, zi}, {x1, y1 + top, zi}, {x1, y1 + top, zl}, {x0, y0 + top, zl}, up);
        face({x0, y0 + top - 0.18f, zl}, {x1, y1 + top - 0.18f, zl}, {x1, y1 + top, zl}, {x0, y0 + top, zl}, outZ);
        face({x0, y0 + top - 0.18f, zo}, {x1, y1 + top - 0.18f, zo}, {x1, y1 + top - 0.18f, zl}, {x0, y0 + top - 0.18f, zl},
             vec3(0, -1, 0));
    };
    // Peldanos: un solo perfil en diente de sierra (huella + tabica por peldano). Los costados quedan
    // tapados por los muros laterales o las zancas; por debajo, el suelo.
    const float foot = grand ? -1.0f : -0.6f;
    for (int f = 0; f < flights; ++f) {
        b.surface(stepTex, 1.5f, 0.75f).color(stepCol);
        for (int i = 0; i < n; ++i) {
            const float top = y + riser * float(i + 1), x0 = x + tread * float(i), x1 = x0 + tread;
            const float lo = i == 0 ? y + foot : top - riser;  // la primera tabica baja hasta el suelo
            face({x0, lo, -halfW}, {x0, lo, halfW}, {x0, top, halfW}, {x0, top, -halfW}, vec3(-1, 0, 0));
            face({x0, top, -halfW}, {x0, top, halfW}, {x1, top, halfW}, {x1, top, -halfW}, vec3(0, 1, 0));
        }
        for (float s : {-1.0f, 1.0f}) {
            if (grand) sideWall(x, y, x + run, y + rf, s);
            else cheek(x, y, run, rf, s);
        }
        x += run;
        y += rf;
        if (f + 1 < flights) {
            b.surface(stepTex, 1.5f, 0.75f).color(stepCol * 0.95f);
            face({x, y, -halfW}, {x, y, halfW}, {x + landing, y, halfW}, {x + landing, y, -halfW}, vec3(0, 1, 0));
            for (float s : {-1.0f, 1.0f}) {
                if (grand) sideWall(x, y, x + landing, y, s);
                else cheek(x, y, landing, 0.0f, s);
            }
            x += landing;
        }
    }
    if (grand)  // cabeceras de los muros laterales, al pie y arriba
        for (float s : {-1.0f, 1.0f}) {
            b.surface(Tex::Ishigaki, 3.0f, 0.85f).color(vec3(0.95f));
            face({0, -1.0f, s * halfW}, {0, -1.0f, s * (halfW + 0.9f)}, {0, parapet, s * (halfW + 0.9f)}, {0, parapet, s * halfW},
                 vec3(-1, 0, 0));
            face({x, y - 1.0f, s * halfW}, {x, y - 1.0f, s * (halfW + 0.9f)}, {x, y + parapet, s * (halfW + 0.9f)},
                 {x, y + parapet, s * halfW}, vec3(1, 0, 0));
        }
    (void)slope;
    int culled = 0;
    MeshData d = b.buildClosed(-1e30f, &culled);
    HZ_INFO("Edo: escalera %s: %zu triangulos (%d enterrados fuera)", grand ? "monumental" : "de barrio", d.indices.size() / 3, culled);
    return r.registerMesh(std::move(d), grand ? "edo_grand_stairs" : "edo_stairs");
}

namespace {
// canales de pintura por vertice (ver buildEdoMeshes)
void markPaint(MeshData& d) {
    for (MeshVertex& v : d.vertices) {
        if ((v.color >> 24) != 0u) continue;
        const float a = paintFor(int(v.surface & 255u));
        v.color = (v.color & 0x00FFFFFFu) | (u32(a * 255.0f + 0.5f) << 24);
    }
}

// Corta cada triangulo por los planos x = quiebro interior del perfil y sube cada vertice lo que marca el
// perfil en su x: el tramo sigue la cuesta como una sola pieza. La base (y <= 0) se hunde 0,8 m mas.
void shearToGround(MeshData& d, const std::vector<vec2>& prof) {
    const int n = int(prof.size());
    if (n < 2) return;
    auto offAt = [&](float x) {
        if (x <= prof[0].x) return prof[0].y;
        for (int i = 1; i < n; ++i)
            if (x <= prof[size_t(i)].x)
                return glm::mix(prof[size_t(i - 1)].y, prof[size_t(i)].y, (x - prof[size_t(i - 1)].x) / std::max(prof[size_t(i)].x - prof[size_t(i - 1)].x, 1e-4f));
        return prof.back().y;
    };
    MeshData out;
    using Poly = std::vector<MeshVertex>;
    auto lerpV = [](const MeshVertex& a, const MeshVertex& b, float t) {
        MeshVertex v = a;
        v.position = glm::mix(a.position, b.position, t);
        v.normal = glm::normalize(glm::mix(a.normal, b.normal, t));
        return v;
    };
    for (size_t t = 0; t + 2 < d.indices.size(); t += 3) {
        Poly rem{d.vertices[d.indices[t]], d.vertices[d.indices[t + 1]], d.vertices[d.indices[t + 2]]};
        std::vector<Poly> pieces;
        for (int k = 1; k < n - 1 && rem.size() >= 3; ++k) {
            const float px = prof[size_t(k)].x;
            Poly left, right;
            for (size_t i = 0; i < rem.size(); ++i) {
                const MeshVertex &p = rem[i], &q = rem[(i + 1) % rem.size()];
                const float dp = p.position.x - px, dq = q.position.x - px;
                (dp <= 0.0f ? left : right).push_back(p);
                if ((dp <= 0.0f) != (dq <= 0.0f)) {
                    const MeshVertex x = lerpV(p, q, dp / (dp - dq));
                    left.push_back(x);
                    right.push_back(x);
                }
            }
            if (left.size() >= 3) pieces.push_back(std::move(left));
            rem = std::move(right);
        }
        if (rem.size() >= 3) pieces.push_back(std::move(rem));
        for (const Poly& p : pieces)
            for (size_t i = 2; i < p.size(); ++i)
                for (const MeshVertex* v : {&p[0], &p[i - 1], &p[i]}) {
                    out.indices.push_back(u32(out.vertices.size()));
                    out.vertices.push_back(*v);
                }
    }
    for (MeshVertex& v : out.vertices) {
        if (v.position.y <= 1e-3f) v.position.y -= 0.8f;
        v.position.y += offAt(v.position.x);
    }
    d = std::move(out);
}
} // namespace

// Visibilidad desde fuera: triangulos que nadie puede ver. Desde varios puntos de cada cara se lanzan
// rayos por su hemisferio; la cara se ve si alguno llega a aire libre: sale de la caja de la malla sin
// chocar, o baja hasta el suelo (y = 0) sin chocar y desde ahi, a 0,5 m de altura, algun rayo horizontal
// sale de la caja (bajo un puente, dentro del paso de una puerta). Las tarjetas recortadas no tapan.
static std::vector<char> hiddenTris(const MeshData& d) {
    const size_t nt = d.indices.size() / 3;
    std::vector<vec3> A(nt), B(nt), C(nt), lo(nt), hi(nt);
    std::vector<char> card(nt), hidden(nt, 0);
    for (size_t t = 0; t < nt; ++t) {
        A[t] = d.vertices[d.indices[t * 3]].position, B[t] = d.vertices[d.indices[t * 3 + 1]].position, C[t] = d.vertices[d.indices[t * 3 + 2]].position;
        lo[t] = glm::min(A[t], glm::min(B[t], C[t])), hi[t] = glm::max(A[t], glm::max(B[t], C[t]));
        card[t] = char((d.vertices[d.indices[t * 3]].surface >> 24) & 1u);
    }
    vec3 bmn(1e30f), bmx(-1e30f);
    for (const MeshVertex& v : d.vertices) bmn = glm::min(bmn, v.position), bmx = glm::max(bmx, v.position);
    bmn -= 0.5f, bmx += 0.5f;
    auto exitT = [&](const vec3& o, const vec3& dir) {
        float tx = 1e30f;
        for (int k = 0; k < 3; ++k)
            if (std::abs(dir[k]) > 1e-6f) tx = std::min(tx, ((dir[k] > 0.0f ? bmx[k] : bmn[k]) - o[k]) / dir[k]);
        return tx;
    };
    std::vector<vec3> dirs;
    const int nd = 160;
    for (int i = 0; i < nd; ++i) {  // esfera de Fibonacci
        const float y = 1.0f - 2.0f * (float(i) + 0.5f) / float(nd), r = std::sqrt(std::max(0.0f, 1.0f - y * y));
        const float a = float(i) * 2.39996323f;
        dirs.push_back({std::cos(a) * r, y, std::sin(a) * r});
    }
    // primer choque a distancia < tmax (con descarte rapido por caja del triangulo)
    auto hit = [&](const vec3& o, const vec3& dir, size_t self, float tmax) {
        const vec3 inv(1.0f / (std::abs(dir.x) > 1e-9f ? dir.x : 1e-9f), 1.0f / (std::abs(dir.y) > 1e-9f ? dir.y : 1e-9f),
                       1.0f / (std::abs(dir.z) > 1e-9f ? dir.z : 1e-9f));
        for (size_t t = 0; t < nt; ++t) {
            if (t == self || card[t]) continue;
            const vec3 t0 = (lo[t] - 1e-3f - o) * inv, t1 = (hi[t] + 1e-3f - o) * inv;
            const vec3 tn = glm::min(t0, t1), tf = glm::max(t0, t1);
            const float a = std::max({tn.x, tn.y, tn.z, 0.0f}), bb = std::min({tf.x, tf.y, tf.z, tmax});
            if (a > bb) continue;
            const vec3 e1 = B[t] - A[t], e2 = C[t] - A[t], p = glm::cross(dir, e2);
            const float det = glm::dot(e1, p);
            if (std::abs(det) < 1e-10f) continue;
            const float id = 1.0f / det;
            const vec3 s = o - A[t];
            const float u = glm::dot(s, p) * id;
            if (u < 0.0f || u > 1.0f) continue;
            const vec3 q = glm::cross(s, e1);
            const float v = glm::dot(dir, q) * id;
            if (v < 0.0f || u + v > 1.0f) continue;
            const float th = glm::dot(e2, q) * id;
            if (th > 1e-4f && th < tmax) return true;
        }
        return false;
    };
    auto escapes = [&](const vec3& o, const vec3& dir, size_t self) {
        const float tx = exitT(o, dir);
        if (dir.y < 0.0f && o.y > 0.5f) {
            const float tg = (0.5f - o.y) / dir.y;  // llega a 0,5 m del suelo antes de salir de la caja
            if (tg < tx) {
                if (hit(o, dir, self, tg)) return false;
                const vec3 g = o + dir * tg;
                for (int k = 0; k < 8; ++k) {
                    const float a = float(k) * kPi * 0.25f;
                    const vec3 h(std::cos(a), 0.0f, std::sin(a));
                    if (!hit(g, h, size_t(-1), exitT(g, h))) return true;
                }
                return false;
            }
        } else if (dir.y < 0.0f && o.y >= 0.0f && -o.y / dir.y < tx) {
            return false;  // cara a ras de suelo mirando abajo: da contra el suelo
        }
        return !hit(o, dir, self, tx);
    };
    auto test = [&](size_t t) {
        if (card[t]) return;
        vec3 n = glm::cross(B[t] - A[t], C[t] - A[t]);
        const float area = glm::length(n) * 0.5f;
        if (area < 1e-12f) return;
        n = glm::normalize(n);
        // puntos de muestra: rejilla baricentrica con un punto cada ~15 cm de la arista mas larga (una franja
        // estrecha visible entre dos piezas no se escapa), un pelo hacia dentro
        const float edge = std::max({glm::length(B[t] - A[t]), glm::length(C[t] - B[t]), glm::length(A[t] - C[t])});
        const int g = std::clamp(int(std::ceil(edge / 0.15f)), 2, 24);
        const vec3 cen = (A[t] + B[t] + C[t]) / 3.0f;
        for (int i = 0; i <= g; ++i)
            for (int j = 0; j <= g - i; ++j) {
                const float u = float(i) / float(g), v = float(j) / float(g);
                const vec3 p = glm::mix(cen, A[t] + (B[t] - A[t]) * u + (C[t] - A[t]) * v, 0.9f) + n * 0.003f;
                for (const vec3& dir : dirs)
                    if (glm::dot(dir, n) > 0.02f && escapes(p, dir, t)) return;
            }
        hidden[t] = 1;
    };
    std::vector<size_t> ids(nt);
    for (size_t t = 0; t < nt; ++t) ids[t] = t;
    std::for_each(std::execution::par, ids.begin(), ids.end(), test);
    return hidden;
}

MeshData buildWallRun(WallRunKind kind, float len, const std::vector<vec2>& yOff, bool lod, vec3 stone) {
    MeshBuilder b;
    if (kind == WallRunKind::Stone) stoneWall(b, len, stone.x, stone.y, stone.z);
    else dobei(b, len, kind == WallRunKind::CastleDobei, lod);
    MeshData d = b.buildClosed(kind == WallRunKind::Stone ? -1e30f : 0.0f);
    markPaint(d);
    if (!yOff.empty()) shearToGround(d, yOff);
    return d;
}

MeshData buildQuayRun(const std::vector<vec2>& pts, const std::vector<vec2>& front, float h, float batter) {
    MeshBuilder b;
    b.surface(Tex::Ishigaki, 3.0f, 0.9f).color(kStone);
    const vec2 prof[4] = {{batter, 0.0f}, {batter * 0.42f, h * 0.45f}, {batter * 0.12f, h * 0.78f}, {0.0f, h}};
    const float back = 1.0f;
    auto P = [&](size_t i, vec2 pr) { const vec2 q = pts[i] + front[i] * pr.x; return vec3(q.x, pr.y, q.y); };
    auto face = [&](vec3 p0, vec3 p1, vec3 p2, vec3 p3, vec3 out) {
        if (glm::dot(glm::cross(p1 - p0, p2 - p0), out) < 0.0f) std::swap(p1, p3);
        b.quad(p0, p1, p2, p3, false);
    };
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const vec2 f = glm::normalize(front[i] + front[i + 1]);
        for (int k = 0; k < 3; ++k)
            face(P(i, prof[k]), P(i + 1, prof[k]), P(i + 1, prof[k + 1]), P(i, prof[k + 1]), vec3(f.x, 0.3f, f.y));
        face(P(i, {0, h}), P(i + 1, {0, h}), P(i + 1, {-back, h}), P(i, {-back, h}), vec3(0, 1, 0));
    }
    for (size_t e : {size_t(0), pts.size() - 1}) {  // cabeceras
        const vec2 t = pts.size() > 1 ? glm::normalize(e == 0 ? pts[0] - pts[1] : pts[e] - pts[e - 1]) : vec2(1, 0);
        const vec3 out(t.x, 0, t.y);
        for (int k = 0; k < 3; ++k) b.triangle(P(e, {-back, 0}), P(e, prof[k]), P(e, prof[k + 1]), out);
        b.triangle(P(e, {-back, 0}), P(e, {0, h}), P(e, {-back, h}), out);
    }
    MeshData d = b.buildClosed();
    markPaint(d);
    return d;
}

EdoMeshes buildEdoMeshes(Renderer& r, float honWallH) {
    EdoMeshes m{};
    // Canales de pintura (shaders/mesh.vert): cada vertice rigido (alfa 0) se marca segun su textura:
    // enlucido y barro = muro, tablas y madera = madera, tejas = tejado, el resto fijo. Solo cuentan en
    // las instancias pintadas (casas de la ciudad); el resto se tine como siempre.
    // Cada malla se guarda solo con lo que se ve desde fuera (MeshBuilder::buildClosed): fuera las caras
    // enterradas en otra pieza maciza y las bases apoyadas en el suelo (y = 0 es el suelo de la malla).
    int culledTotal = 0, keptTotal = 0;
    // Despues, la prueba de visibilidad (hiddenTris) quita lo que ninguna mirada desde fuera alcanza: techos
    // de un piso bajo el siguiente, traseras de celosias, interiores de cajas que no se tocan... Es cara, asi
    // que su resultado se guarda en cache/edo_vis.bin por huella de la malla (se recalcula si la malla cambia).
    int hiddenTotal = 0;
    const bool vis = !std::getenv("HZ_EDO_NOVIS");
    std::unordered_map<u64, std::vector<char>> visCache, visUsed;
    const char* kVisCache = "cache/edo_vis.bin";
    if (FILE* f = std::fopen(kVisCache, "rb")) {
        u64 key = 0;
        u32 n = 0;
        while (std::fread(&key, 8, 1, f) == 1 && std::fread(&n, 4, 1, f) == 1) {
            std::vector<char> m(n);
            if (n && std::fread(m.data(), 1, n, f) != n) break;
            visCache[key] = std::move(m);
        }
        std::fclose(f);
    }
    auto meshKey = [](const MeshData& d) {
        u64 h = 1469598103934665603ull;
        auto mix = [&](const void* p, size_t n) {
            const unsigned char* c = static_cast<const unsigned char*>(p);
            for (size_t i = 0; i < n; ++i) h = (h ^ c[i]) * 1099511628211ull;
        };
        for (u32 i : d.indices) mix(&d.vertices[i].position, sizeof(vec3)), mix(&d.vertices[i].surface, 4);
        return h;
    };
    auto reg = [&](MeshBuilder& b, const char* name) {
        int culled = 0;
        MeshData d = b.buildClosed(0.0f, &culled);
        markPaint(d);
        int nh = 0;
        if (vis) {
            const u64 key = meshKey(d);
            const auto it = visCache.find(key);
            const std::vector<char> h = it != visCache.end() && it->second.size() == d.indices.size() / 3 ? it->second : hiddenTris(d);
            visUsed[key] = h;
            if (const char* dir = std::getenv("HZ_EDO_DUMP")) {  // que se quita (para revisar)
                static bool firstH = true;
                if (FILE* g = std::fopen((std::string(dir) + "/edo_hidden.txt").c_str(), firstH ? "w" : "a")) {
                    for (size_t t = 0; t < h.size(); ++t) {
                        if (!h[t]) continue;
                        const MeshVertex& v0 = d.vertices[d.indices[t * 3]];
                        const vec3 c = (v0.position + d.vertices[d.indices[t * 3 + 1]].position + d.vertices[d.indices[t * 3 + 2]].position) / 3.0f;
                        std::fprintf(g, "%s %u %.2f %.2f %.2f n %.2f %.2f %.2f\n", name, v0.surface & 255u, c.x, c.y, c.z, v0.normal.x, v0.normal.y,
                                     v0.normal.z);
                    }
                    std::fclose(g);
                }
                firstH = false;
            }
            MeshData out;
            std::vector<u32> remap(d.vertices.size(), ~0u);
            for (size_t t = 0; t < h.size(); ++t) {
                if (h[t]) { ++nh; continue; }
                for (int k = 0; k < 3; ++k) {
                    const u32 i0 = d.indices[t * 3 + size_t(k)];
                    if (remap[i0] == ~0u) remap[i0] = u32(out.vertices.size()), out.vertices.push_back(d.vertices[i0]);
                    out.indices.push_back(remap[i0]);
                }
            }
            d = std::move(out);
        }
        culledTotal += culled;
        hiddenTotal += nh;
        keptTotal += int(d.indices.size() / 3);
        if (const char* dir = std::getenv("HZ_EDO_DUMP")) {  // triangulos por malla (para repartir el presupuesto)
            static bool first = true;
            if (FILE* f = std::fopen((std::string(dir) + "/edo_meshes.txt").c_str(), first ? "w" : "a")) {
                std::fprintf(f, "%s %zu -%d oculto %d\n", name, d.indices.size() / 3, culled, nh);
                std::fclose(f);
            }
            first = false;
        }
        return r.registerMesh(std::move(d), name);
    };
    const float widths[4] = {5.4f, 7.2f, 9.0f, 5.4f};
    for (int v = 0; v < 4; ++v) {
        MeshBuilder b, l;
        machiya(b, widths[v], v, false);
        machiya(l, widths[v], v, true);
        m.machiya[v] = reg(b, "edo_machiya");
        m.machiyaLod[v] = reg(l, "edo_machiya_lod");
    }
    { MeshBuilder b, l; kura(b, false); kura(l, true); m.kura = reg(b, "edo_kura"); m.kuraLod = reg(l, "edo_kura_lod"); }
    { MeshBuilder b, l; nagaya(b, false); nagaya(l, true); m.nagaya = reg(b, "edo_nagaya"); m.nagayaLod = reg(l, "edo_nagaya_lod"); }
    { MeshBuilder b, l; dobei(b, 12.0f, false, false); dobei(l, 12.0f, false, true); m.dobei = reg(b, "edo_dobei"); m.dobeiLod = reg(l, "edo_dobei_lod"); }
    { MeshBuilder b; dobei(b, 12.0f, true, false); m.castleDobei = reg(b, "edo_castle_dobei"); }
    {
        MeshBuilder b, l, g;
        nagayaMon(b, false, false);
        nagayaMon(l, false, true);
        nagayaMon(g, true, false);
        m.nagayaMon = reg(b, "edo_nagayamon");
        m.nagayaMonLod = reg(l, "edo_nagayamon_lod");
        m.yashikiGate = reg(g, "edo_yashiki_gate");
    }
    { MeshBuilder b, l; goten(b, false); goten(l, true); m.goten = reg(b, "edo_goten"); m.gotenLod = reg(l, "edo_goten_lod"); }
    // Murallas: honmaru (11,8 m), recinto interior (5,8 m) y muelles de canal / contraescarpa (3,8 m)
    { MeshBuilder b; stoneWall(b, 12.4f, honWallH, honWallH * 0.26f, 3.0f); m.wallHonmaru = reg(b, "edo_wall_honmaru"); }
    {
        auto two = [&](void (*fn)(MeshBuilder&, bool), MeshId& hi, MeshId& lo, const char* name) {
            MeshBuilder b, l;
            fn(b, false);
            fn(l, true);
            hi = reg(b, name);
            lo = reg(l, name);
        };
        two(machiya3, m.machiya3, m.machiya3Lod, "edo_machiya3");
        two(hatago, m.hatago, m.hatagoLod, "edo_hatago");
        two(chaya, m.chaya, m.chayaLod, "edo_chaya");
        two(kuroKura, m.kuroKura, m.kuroKuraLod, "edo_kurokura");
        two(itabuki, m.itabuki, m.itabukiLod, "edo_itabuki");
        two(tsuchikabe, m.tsuchikabe, m.tsuchikabeLod, "edo_tsuchikabe");
        { MeshBuilder b; shoro(b); m.shoro = reg(b, "edo_shoro"); }
        { MeshBuilder b; copperHall(b); m.copperHall = reg(b, "edo_copper_hall"); }
        { MeshBuilder b; palace(b); m.palace = reg(b, "edo_palace"); }
        { MeshBuilder b; palaceGate(b); m.palaceGate = reg(b, "edo_palace_gate"); }
    }
    { MeshBuilder b; stoneWall(b, 12.4f, 5.8f, 2.0f, 2.0f); m.wallInner = reg(b, "edo_wall_inner"); }
    { MeshBuilder b; stoneWall(b, 12.4f, 3.8f, 0.4f, 1.0f); m.wallBank = reg(b, "edo_wall_bank"); }
    { MeshBuilder b; yagura(b, 2, 5.0f, 4.5f, 4.0f, false); m.yagura2 = reg(b, "edo_yagura2"); }
    { MeshBuilder b; yagura(b, 3, 7.0f, 6.0f, 4.2f, true); m.fujimi = reg(b, "edo_fujimi_yagura"); }
    {  // tamon-yagura: yagura larga de un piso sobre la muralla (24 m)
        MeshBuilder b;
        plasterBody(b, 12.0f, 3.5f, 0.0f, 4.2f, 1.2f);
        barredWindows(b, 12.0f, 3.5f, 2.6f, 6, 0.9f, 0.7f);
        roof(b, 12.8f, 4.5f, 4.4f, 26.0f, 1.0f, 0.25f, kPlaster);
        m.tamon = reg(b, "edo_tamon");
    }
    {  // puerta watari-yagura de un masugata: cuerpo sobre el paso, portalon abierto de 6 m
        MeshBuilder b;
        for (float s : {-1.0f, 1.0f}) {
            b.pushTRS({s * 8.5f, 0, 0});
            wall(b, Tex::Ishigaki, 3.0f, 0.9f, kStone, {0, 2.6f, 0}, {5.0f, 2.6f, 4.5f});
            b.pop();
        }
        b.surface(Tex::Wood, 1.5f, 0.5f).color(kDark);
        for (float s : {-1.0f, 1.0f}) {
            b.box({s * 3.3f, 2.6f, 3.6f}, {0.3f, 2.6f, 0.3f});
            b.pushTRS({s * 3.0f, 0, 3.4f}, ry(s * 1.2f)).surface(Tex::Boards, 2.5f, 0.8f).color(kDark * 1.3f).box({s * 1.5f, 2.4f, 0}, {1.5f, 2.4f, 0.1f}).pop();
        }
        b.pushTRS({0, 5.2f, 0});
        plasterBody(b, 13.5f, 4.5f, 0.0f, 4.0f, 0.0f);
        barredWindows(b, 13.5f, 4.5f, 2.2f, 7, 0.9f, 0.7f);
        roof(b, 14.6f, 5.6f, 4.3f, 28.0f, 0.5f, 0.3f, kPlaster);
        b.pop();
        m.castleGate = reg(b, "edo_castle_gate");
    }
    {  // koraimon: puerta exterior de dos pilares con tejadillo
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.5f).color(kDark);
        for (float s : {-1.0f, 1.0f}) {
            b.box({s * 2.8f, 2.6f, 0}, {0.28f, 2.6f, 0.4f});
            b.box({s * 2.8f, 1.8f, -1.6f}, {0.18f, 1.8f, 0.18f});
            b.box({s * 2.8f, 3.2f, -0.8f}, {0.12f, 0.12f, 0.8f});
        }
        b.box({0, 5.0f, 0}, {3.4f, 0.22f, 0.3f});
        b.pushTRS({0, 0, 0}).surface(Tex::Boards, 2.5f, 0.8f).color(kDark * 1.3f);
        for (float s : {-1.0f, 1.0f}) b.pushTRS({s * 2.5f, 0, 0}, ry(-s * 1.3f)).box({-s * 1.25f, 2.3f, 0}, {1.25f, 2.3f, 0.08f}).pop();
        b.pop();
        roof(b, 4.0f, 1.3f, 5.3f, 30.0f, 0.0f, 0.15f, kDark, Tex::Wood);
        m.koraimon = reg(b, "edo_koraimon");
    }
    {  // tenshudai: base de piedra del torreon (vacia desde 1657), 40 x 34 x 10 m
        MeshBuilder b;
        b.pushTRS({0, 0, 17.0f});
        stoneWall(b, 40.0f, 10.5f, 2.0f, 0.0f);
        b.pop();
        b.pushTRS({0, 0, -17.0f}, ry(kPi));
        stoneWall(b, 40.0f, 10.5f, 2.0f, 0.0f);
        b.pop();
        for (float s : {-1.0f, 1.0f}) {
            b.pushTRS({s * 20.0f, 0, 0}, ry(s * kPi * 0.5f));
            stoneWall(b, 34.0f, 10.5f, 2.0f, 0.0f);
            b.pop();
        }
        b.surface(Tex::Street, 4.0f, 0.8f).color(vec3(0.9f)).box({0, 10.4f, 0}, {20.0f, 0.1f, 17.0f});
        m.tenshudai = reg(b, "edo_tenshudai");
    }
    {  // Hondo de Senso-ji: pilares bermellon, muros blancos y un tejado enorme
        MeshBuilder b;
        wall(b, Tex::Ishigaki, 3.0f, 0.8f, kStone, {0, 0.6f, 0}, {19.0f, 0.6f, 15.0f});
        wall(b, Tex::Wood, 1.5f, 0.5f, kWood, {0, 1.4f, 0}, {18.0f, 0.2f, 14.0f});
        wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 4.6f, 0}, {14.0f, 3.0f, 10.5f});
        b.surface(Tex::Wood, 1.5f, 0.2f).color(kVermilion);
        for (float x = -16.0f; x <= 16.01f; x += 4.0f)
            for (float s : {-1.0f, 1.0f}) b.box({x, 4.6f, s * 12.5f}, {0.3f, 3.0f, 0.3f});
        for (float z = -8.0f; z <= 8.01f; z += 4.0f)
            for (float s : {-1.0f, 1.0f}) b.box({s * 16.0f, 4.6f, z}, {0.3f, 3.0f, 0.3f});
        b.box({0, 7.8f, 0}, {16.6f, 0.4f, 13.1f});
        b.surface(Tex::Wood, 1.5f, 0.2f).color(kVermilion * 0.5f).box({0, 4.2f, 10.6f}, {4.0f, 2.6f, 0.1f});
        for (int i = 0; i < 8; ++i)  // escalinata
            wall(b, Tex::Wood, 1.5f, 0.4f, kWood, {0, 0.1f + float(i) * 0.18f, 17.8f - float(i) * 0.45f}, {5.0f, 0.1f + float(i) * 0.09f, 0.3f});
        roof(b, 20.5f, 16.5f, 8.6f, 33.0f, 0.5f, 0.6f, kPlaster);
        m.hondo = reg(b, "edo_hondo");
    }
    {  // Kaminarimon: puerta de pilares bermellon con el gran farol rojo
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.2f).color(kVermilion);
        for (float x : {-5.5f, -2.0f, 2.0f, 5.5f})
            for (float z : {-2.2f, 2.2f}) b.box({x, 3.2f, z}, {0.28f, 3.2f, 0.28f});
        b.box({0, 6.6f, 0}, {6.2f, 0.35f, 2.8f});
        for (float s : {-1.0f, 1.0f})  // nichos de los guardianes
            wall(b, Tex::Lattice, 1.2f, 0.9f, vec3(0.9f, 0.5f, 0.4f), {s * 3.75f, 2.6f, 0}, {1.4f, 2.6f, 1.9f});
        roof(b, 7.6f, 4.2f, 7.0f, 30.0f, 0.0f, 0.3f, kVermilion, Tex::Wood);
        b.surface(Tex::Cloth, 1.0f, 0.2f).color(vec3(0.75f, 0.06f, 0.04f));
        b.flat(false).cylinder(2.0f, 5.9f, 1.45f, 1.45f, 12, true).flat(true);
        b.surface(-1).color(vec3(0.08f)).cylinder(1.8f, 2.0f, 1.2f, 1.2f, 12, true).cylinder(5.9f, 6.2f, 1.2f, 1.2f, 12, true);
        m.kaminarimon = reg(b, "edo_kaminarimon");
    }
    {  // Sanmon (Hozomon, Zojo-ji): puerta de dos pisos bermellon
        MeshBuilder b;
        wall(b, Tex::Ishigaki, 3.0f, 0.8f, kStone, {0, 0.4f, 0}, {12.5f, 0.4f, 5.5f});
        b.surface(Tex::Wood, 1.5f, 0.2f).color(kVermilion);
        for (float x = -11.0f; x <= 11.01f; x += 5.5f)
            for (float z : {-4.0f, 4.0f}) b.box({x, 3.8f, z}, {0.35f, 3.4f, 0.35f});
        b.box({0, 7.3f, 0}, {12.0f, 0.3f, 4.6f});
        roof(b, 13.5f, 6.5f, 7.6f, 26.0f, 1.0f, 0.35f, kPlaster);
        b.pushTRS({0, 8.4f, 0});
        b.surface(Tex::Wood, 1.5f, 0.2f).color(kVermilion);
        for (float x = -10.0f; x <= 10.01f; x += 5.0f)
            for (float z : {-3.6f, 3.6f}) b.box({x, 2.6f, z}, {0.3f, 2.6f, 0.3f});
        wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 2.6f, 0}, {9.6f, 2.4f, 3.3f});
        roof(b, 13.0f, 6.2f, 5.6f, 30.0f, 0.5f, 0.4f, kPlaster);
        b.pop();
        m.sanmon = reg(b, "edo_sanmon");
    }
    { MeshBuilder b; pagoda5(b); m.pagoda5 = reg(b, "edo_pagoda5"); }
    {  // puesto de Nakamise: tiendecita de un piso abierta a la calle
        MeshBuilder b;
        wall(b, Tex::Boards, 2.5f, 0.8f, kWood, {0, 1.3f, -0.6f}, {2.4f, 1.3f, 1.4f});
        b.surface(-1).color(vec3(0.08f)).box({0, 1.2f, 0.82f}, {2.1f, 1.0f, 0.02f});
        b.surface(Tex::Cloth, 1.0f, 0.3f).color(vec3(0.6f, 0.12f, 0.08f)).box({0, 2.3f, 0.86f}, {2.2f, 0.28f, 0.02f});
        wall(b, Tex::Wood, 1.5f, 0.5f, kWood, {0, 0.7f, 1.2f}, {2.2f, 0.06f, 0.4f});
        roof(b, 2.5f, 2.4f, 2.7f, 22.0f, 0.0f, 0.12f, kWood, Tex::Boards);
        m.stall = reg(b, "edo_stall");
    }
    // puentes a la medida de la ciudad compacta: canales de 14 m y rio de 36 m
    { MeshBuilder b; woodBridge(b, 24.0f, 5.0f, 1.3f, 1, false); m.bridgeCanal = reg(b, "edo_bridge"); }
    { MeshBuilder b; woodBridge(b, 28.0f, 8.0f, 2.2f, 2, true); m.nihonbashi = reg(b, "edo_nihonbashi"); }
    { MeshBuilder b; woodBridge(b, 60.0f, 7.0f, 2.8f, 5, false); m.ryogoku = reg(b, "edo_ryogoku"); }
    {  // hinomi-yagura: torre de vigia contra incendios con campana (hansho)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float sx : {-1.0f, 1.0f})
            for (float sz : {-1.0f, 1.0f}) limb(b, {sx * 1.3f, 0, sz * 1.3f}, {sx * 0.8f, 10.5f, sz * 0.8f}, 0.13f, 0.11f, 5, true);
        for (float y : {3.0f, 6.0f, 9.0f}) {
            const float w = 1.3f - 0.5f * (y / 10.5f);
            for (int s = 0; s < 4; ++s) {
                b.pushTRS({0, 0, 0}, ry(float(s) * kPi * 0.5f));
                limb(b, {-w, y, w}, {w, y, w}, 0.06f, 0.06f, 4);
                limb(b, {-w, y - 2.8f, w + 0.2f}, {w, y, w}, 0.04f, 0.04f, 4);
                b.pop();
            }
        }
        wall(b, Tex::Boards, 2.5f, 0.8f, kWood, {0, 10.5f, 0}, {1.3f, 0.1f, 1.3f});
        for (int s = 0; s < 4; ++s) b.pushTRS({0, 0, 0}, ry(float(s) * kPi * 0.5f)).box({0, 11.1f, 1.25f}, {1.3f, 0.5f, 0.04f}).pop();
        b.surface(-1).color(vec3(0.22f, 0.2f, 0.15f)).flat(false).cylinder(11.7f, 12.4f, 0.28f, 0.22f, 8, true).flat(true);
        roof(b, 1.5f, 1.5f, 13.4f, 35.0f, 1.0f, 0.12f, kWood, Tex::Wood, vec3(0.6f, 0.56f, 0.5f));
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float sx : {-1.0f, 1.0f}) limb(b, {sx * 0.8f, 10.5f, 0.8f}, {sx * 0.8f, 13.4f, 0.8f}, 0.06f, 0.06f, 4);
        for (float sx : {-1.0f, 1.0f}) limb(b, {sx * 0.8f, 10.5f, -0.8f}, {sx * 0.8f, 13.4f, -0.8f}, 0.06f, 0.06f, 4);
        m.firetower = reg(b, "edo_hinomi_yagura");
    }
    {  // kido: puerta de barrio (se cerraba de noche)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float s : {-1.0f, 1.0f}) b.box({s * 2.4f, 1.8f, 0}, {0.15f, 1.8f, 0.15f});
        b.box({0, 3.5f, 0}, {2.8f, 0.12f, 0.15f});
        b.surface(Tex::Lattice, 1.2f, 0.9f).color(vec3(1.0f));
        for (float s : {-1.0f, 1.0f}) b.box({s * 3.4f, 1.4f, 0}, {0.9f, 1.4f, 0.05f});
        roof(b, 2.9f, 0.5f, 3.65f, 30.0f, 0.0f, 0.06f, kDark, Tex::Wood);
        m.kido = reg(b, "edo_kido");
    }
    {  // pozo con tejadillo
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.5f).color(kWood).cylinder(0.0f, 0.8f, 0.7f, 0.7f, 8, true);
        b.surface(-1).color(vec3(0.03f)).cylinder(0.8f, 0.82f, 0.6f, 0.6f, 8, true);
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float s : {-1.0f, 1.0f}) b.box({s * 0.8f, 1.2f, 0}, {0.07f, 1.2f, 0.07f});
        roof(b, 1.1f, 0.8f, 2.3f, 30.0f, 0.0f, 0.06f, kDark, Tex::Wood, vec3(0.6f, 0.56f, 0.5f));
        m.well = reg(b, "edo_well");
    }
    // ------------------------------------------------------------------ ciudad jugable
    {  // tenshu: torreon de cinco pisos sobre su base (hito visible desde toda la ciudad)
        MeshBuilder b;
        b.pushTRS({0, 0, 0});
        yagura(b, 5, 15.0f, 12.5f, 5.2f, true);
        b.pop();
        b.surface(Tex::Wood, 1.5f, 0.2f).color(vec3(0.85f, 0.7f, 0.25f));  // shachihoko dorados
        for (float s : {-1.0f, 1.0f}) b.box({s * 5.6f, 33.2f, 0}, {0.25f, 0.7f, 0.2f});
        m.tenshu = reg(b, "edo_tenshu");
    }
    {  // torii bermellon pequeno (tuneles de torii, santuarios de barrio)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.2f).color(kVermilion);
        for (float s : {-1.0f, 1.0f}) limb(b, {s * 1.2f, 0, 0}, {s * 1.15f, 3.3f, 0}, 0.13f, 0.11f, 8);
        b.box({0, 2.75f, 0}, {1.45f, 0.09f, 0.1f});
        b.surface(-1).color(vec3(0.08f)).box({0, 3.42f, 0}, {1.75f, 0.13f, 0.17f});
        b.surface(Tex::Wood, 1.5f, 0.2f).color(vec3(0.08f)).box({0, 0.15f, 0}, {1.35f, 0.15f, 0.15f});
        m.torii = reg(b, "edo_torii");
    }
    {  // noren: tres panos de tela bajo el dintel (color por oficio en la instancia)
        MeshBuilder b;
        b.surface(Tex::Cloth, 1.0f, 0.3f).color(vec3(0.92f));
        for (int i = 0; i < 3; ++i) b.box({-1.05f + float(i) * 1.05f, 2.38f, 0}, {0.5f, 0.45f, 0.02f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        limb(b, {-1.7f, 2.86f, 0}, {1.7f, 2.86f, 0}, 0.03f, 0.03f, 4);
        m.noren = reg(b, "edo_noren");
    }
    {  // kanban de pie: caja-letrero con tejadillo (andon-kanban), color por oficio
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark).box({0, 0.1f, 0}, {0.35f, 0.1f, 0.25f});
        b.surface(Tex::Shoji, 1.2f, 0.4f).color(vec3(0.95f)).box({0, 1.0f, 0}, {0.28f, 0.8f, 0.2f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark).box({0, 1.85f, 0}, {0.36f, 0.06f, 0.28f});
        b.surface(-1).color(vec3(0.1f)).box({0, 1.1f, 0.205f}, {0.06f, 0.55f, 0.005f});  // trazo del nombre
        m.kanban = reg(b, "edo_kanban");
    }
    {  // letrero de tejado: tabla grande con marco sobre el hisashi
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.6f).color(vec3(0.85f, 0.75f, 0.55f)).box({0, 0, 0}, {1.4f, 0.45f, 0.05f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kBlack);
        b.box({0, 0.48f, 0}, {1.5f, 0.05f, 0.08f}).box({0, -0.48f, 0}, {1.5f, 0.05f, 0.08f});
        for (float x : {-0.9f, -0.3f, 0.3f, 0.9f}) b.surface(-1).color(vec3(0.08f)).box({x, 0, 0.055f}, {0.18f, 0.28f, 0.005f});
        m.signBoard = reg(b, "edo_sign");
    }
    {  // sugidama: bola de ramas de cedro de las sakaya (tiendas de sake)
        MeshBuilder b;
        b.surface(Tex::Needles, 0.6f, 0.6f).color(vec3(0.55f, 0.62f, 0.35f)).sphere({0, 0, 0}, vec3(0.45f), 1, 0.12f);
        b.surface(-1).color(kDark).box({0, 0.5f, 0}, {0.02f, 0.1f, 0.02f});
        m.sugidama = reg(b, "edo_sugidama");
    }
    {  // barriles de sake apilados (komodaru: envueltos en esterilla) - 3 abajo, 2 arriba, 1
        MeshBuilder b;
        b.surface(Tex::DryGrass, 0.8f, 0.5f).color(vec3(0.85f, 0.78f, 0.6f));
        auto taru = [&](vec3 c) { b.pushTRS(c, rz(kPi * 0.5f)).cylinder(-0.38f, 0.38f, 0.32f, 0.32f, 8, true).pop(); };
        for (int i = 0; i < 3; ++i) taru({-0.66f + 0.66f * float(i), 0.32f, 0});
        for (int i = 0; i < 2; ++i) taru({-0.33f + 0.66f * float(i), 0.88f, 0});
        taru({0, 1.44f, 0});
        b.surface(-1).color(vec3(0.7f, 0.1f, 0.06f));
        for (int i = 0; i < 3; ++i) b.box({-0.66f + 0.66f * float(i), 0.32f, 0.33f}, {0.14f, 0.14f, 0.005f});
        m.barrels = reg(b, "edo_barrels");
    }
    {  // tenbo-oke: piramide de cubos contra incendios sobre una tarima
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.5f).color(kWood).box({0, 0.35f, 0}, {0.55f, 0.35f, 0.55f});
        b.surface(Tex::Wood, 1.0f, 0.3f).color(vec3(0.8f, 0.55f, 0.3f));
        const vec2 lay[3] = {{-0.25f, -0.25f}, {0.25f, -0.25f}, {0.0f, 0.2f}};
        for (int k = 0; k < 3; ++k) b.pushTRS({lay[k].x, 0.7f, lay[k].y}).cylinder(0.0f, 0.3f, 0.16f, 0.2f, 8, true).pop();
        b.pushTRS({0, 1.0f, 0}).cylinder(0.0f, 0.3f, 0.16f, 0.2f, 8, true).pop();
        b.surface(-1).color(vec3(0.1f));
        m.buckets = reg(b, "edo_buckets");
    }
    {  // shogi: banco de casa de te con tela roja (mo-sen)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kWood);
        for (float sx : {-0.8f, 0.8f})
            for (float sz : {-0.3f, 0.3f}) b.box({sx, 0.22f, sz}, {0.04f, 0.22f, 0.04f});
        b.box({0, 0.46f, 0}, {0.95f, 0.04f, 0.38f});
        b.surface(Tex::Cloth, 1.0f, 0.2f).color(vec3(0.78f, 0.12f, 0.08f)).box({0, 0.51f, 0}, {0.92f, 0.012f, 0.4f});
        m.bench = reg(b, "edo_bench");
    }
    {  // nodate-gasa: gran sombrilla roja de papel
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kWood).flat(false).cylinder(0.0f, 2.6f, 0.04f, 0.035f, 6, true);
        b.surface(Tex::Cloth, 1.0f, 0.2f).color(vec3(0.82f, 0.15f, 0.1f)).cylinder(2.1f, 2.75f, 1.6f, 0.05f, 16, false);
        b.color(vec3(0.5f, 0.08f, 0.05f)).cylinder(2.08f, 2.1f, 1.6f, 1.6f, 16, false).flat(true);
        m.parasol = reg(b, "edo_parasol");
    }
    {  // yatai: puesto ambulante de comida (soba, tempura, sushi) con tejadillo y farol
        MeshBuilder b;
        wall(b, Tex::Boards, 2.5f, 0.7f, kWood, {0, 0.5f, 0}, {1.0f, 0.5f, 0.55f});
        wall(b, Tex::Wood, 1.5f, 0.5f, kWood * 1.1f, {0, 1.03f, 0.1f}, {1.1f, 0.04f, 0.65f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float s : {-1.0f, 1.0f}) b.box({s * 0.95f, 1.6f, -0.45f}, {0.04f, 0.6f, 0.04f});
        roof(b, 1.25f, 0.85f, 2.2f, 18.0f, 0.0f, 0.06f, kWood, Tex::Boards);
        b.surface(Tex::Cloth, 1.0f, 0.2f).color(vec3(0.15f, 0.18f, 0.32f)).box({0, 1.95f, 0.7f}, {1.0f, 0.2f, 0.01f});
        b.surface(Tex::Shoji, 1.0f, 0.2f).color(vec3(1.0f, 0.85f, 0.6f)).flat(false).cylinder(1.4f, 1.85f, 0.16f, 0.16f, 8, true).flat(true);
        b.surface(-1).color(vec3(0.15f)).box({-0.6f, 1.12f, 0.3f}, {0.2f, 0.05f, 0.15f}).box({0.5f, 1.15f, 0.25f}, {0.12f, 0.08f, 0.12f});
        m.yatai = reg(b, "edo_yatai");
    }
    {  // misemono-goya: barraca de espectaculos de tela a rayas con estandartes
        MeshBuilder b;
        b.surface(Tex::Cloth, 1.0f, 0.2f);
        for (int i = 0; i < 8; ++i) {
            b.color(i % 2 ? vec3(0.9f, 0.88f, 0.8f) : vec3(0.2f, 0.25f, 0.45f));
            const float x = -6.0f + 1.5f * float(i) + 0.75f;
            b.box({x, 2.2f, 4.0f}, {0.75f, 2.2f, 0.03f}).box({x, 2.2f, -4.0f}, {0.75f, 2.2f, 0.03f});
        }
        b.color(vec3(0.85f, 0.82f, 0.72f)).box({-6.0f, 2.2f, 0}, {0.03f, 2.2f, 4.0f}).box({6.0f, 2.2f, 0}, {0.03f, 2.2f, 4.0f});
        b.surface(-1).color(vec3(0.05f)).box({0, 1.4f, 4.04f}, {1.4f, 1.4f, 0.01f});
        b.surface(Tex::Cloth, 1.0f, 0.2f).color(vec3(0.8f, 0.75f, 0.6f)).pushTRS({0, 4.4f, 0}).gable({6.4f, 0, 4.4f}, 1.8f).pop();
        b.surface(Tex::Wood, 1.0f, 0.3f).color(vec3(0.9f, 0.85f, 0.7f));
        for (float x : {-4.5f, -1.5f, 1.5f, 4.5f}) b.box({x, 5.2f, 4.1f}, {1.2f, 0.7f, 0.04f});  // carteles pintados
        b.surface(-1);
        for (float x : {-4.5f, -1.5f, 1.5f, 4.5f}) b.color(vec3(0.6f, 0.2f + 0.1f * x, 0.15f)).box({x, 5.2f, 4.15f}, {0.8f, 0.45f, 0.01f});
        m.tent = reg(b, "edo_misemono");
    }
    {  // shibai-goya: teatro de kabuki con torre del tambor (yagura) y paneles de carteles
        MeshBuilder b;
        plasterBody(b, 14.0f, 11.0f, 0.0f, 8.5f, 0.0f);
        wall(b, Tex::Boards, 2.5f, 0.8f, kWood, {0, 2.0f, 11.05f}, {14.0f, 2.0f, 0.06f});
        b.surface(-1).color(vec3(0.05f)).box({0, 1.6f, 11.15f}, {2.5f, 1.6f, 0.02f});
        b.surface(Tex::Wood, 1.0f, 0.3f);  // carteles de los actores (ita-banzuke) en la fachada
        for (int i = 0; i < 10; ++i) {
            const float x = -12.6f + 2.8f * float(i);
            if (std::abs(x) < 3.0f) continue;
            b.color(vec3(0.9f, 0.86f, 0.75f)).box({x, 5.4f, 11.12f}, {1.2f, 1.5f, 0.04f});
            b.surface(-1).color(i % 3 == 0 ? vec3(0.65f, 0.12f, 0.1f) : i % 3 == 1 ? vec3(0.12f, 0.2f, 0.45f) : vec3(0.15f, 0.4f, 0.2f))
                .box({x, 5.6f, 11.17f}, {0.8f, 0.9f, 0.01f}).surface(Tex::Wood, 1.0f, 0.3f);
        }
        b.surface(Tex::Wood, 1.5f, 0.3f).color(kDark).box({0, 3.9f, 11.4f}, {14.2f, 0.12f, 0.5f});
        roof(b, 14.8f, 11.8f, 8.5f, 24.0f, 0.0f, 0.3f, kWood, Tex::Boards);
        // yagura del tambor sobre la entrada: cubo con tela de rayas y lanzas
        b.pushTRS({0, 10.2f, 8.5f});
        b.surface(Tex::Cloth, 1.0f, 0.2f);
        for (int i = 0; i < 6; ++i) {
            b.color(i % 2 ? vec3(0.95f, 0.92f, 0.85f) : vec3(0.12f, 0.12f, 0.14f));
            const float x = -1.5f + 0.5f * float(i) + 0.25f;
            for (float s : {-1.0f, 1.0f}) b.box({x, 0.9f, s * 1.5f}, {0.25f, 0.9f, 0.02f});
        }
        b.color(vec3(0.9f)).box({-1.5f, 0.9f, 0}, {0.02f, 0.9f, 1.5f}).box({1.5f, 0.9f, 0}, {0.02f, 0.9f, 1.5f});
        b.surface(Tex::Wood, 1.5f, 0.3f).color(kDark).box({0, 1.85f, 0}, {1.7f, 0.06f, 1.7f});
        for (int i = 0; i < 5; ++i) limb(b, {-1.2f + 0.6f * float(i), 1.9f, 0}, {-1.2f + 0.6f * float(i), 3.4f, 0}, 0.03f, 0.01f, 4);
        b.pop();
        m.theatre = reg(b, "edo_theatre");
    }
    {  // nobori: estandarte vertical de tela en su mastil (color por instancia)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        limb(b, {0, 0, 0}, {0, 6.0f, 0}, 0.05f, 0.035f, 5);
        limb(b, {0, 5.8f, 0}, {0.7f, 5.8f, 0}, 0.02f, 0.02f, 4);
        b.surface(Tex::Cloth, 1.0f, 0.2f).matFX(Fx::Banner).color(vec3(0.95f), 0.6f).box({0.36f, 3.6f, 0}, {0.33f, 2.2f, 0.01f});
        b.surface(-1).color(vec3(0.1f), 0.6f).box({0.36f, 3.9f, 0.012f}, {0.08f, 1.4f, 0.002f});
        m.nobori = reg(b, "edo_nobori");
    }
    {  // hokora: santuario de barrio en miniatura sobre zocalo de piedra
        MeshBuilder b;
        wall(b, Tex::Ishigaki, 1.5f, 0.6f, kStone, {0, 0.35f, 0}, {0.75f, 0.35f, 0.65f});
        wall(b, Tex::Wood, 1.5f, 0.4f, kWood, {0, 1.15f, 0}, {0.5f, 0.45f, 0.4f});
        b.surface(-1).color(vec3(0.05f)).box({0, 1.1f, 0.41f}, {0.3f, 0.35f, 0.01f});
        b.surface(Tex::Cloth, 1.0f, 0.2f).color(vec3(0.85f, 0.15f, 0.1f)).box({0, 1.55f, 0.43f}, {0.4f, 0.06f, 0.01f});
        roof(b, 0.7f, 0.6f, 1.6f, 32.0f, 0.0f, 0.06f, kWood, Tex::Wood, vec3(0.5f, 0.48f, 0.44f));
        b.surface(Tex::Limestone, 1.0f, 0.4f).color(vec3(0.8f));
        for (float s : {-1.0f, 1.0f}) b.box({s * 0.55f, 0.95f, 0.75f}, {0.12f, 0.25f, 0.15f});  // kitsune
        m.hokora = reg(b, "edo_hokora");
    }
    {  // kosatsu: tablon de edictos con tejadillo sobre zocalo de piedra y empalizada
        MeshBuilder b;
        wall(b, Tex::Ishigaki, 2.0f, 0.6f, kStone, {0, 0.4f, 0}, {3.4f, 0.4f, 1.2f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float s : {-1.0f, 1.0f}) b.box({s * 3.0f, 2.2f, 0}, {0.12f, 1.8f, 0.12f});
        b.surface(Tex::Wood, 1.0f, 0.5f).color(vec3(0.82f, 0.74f, 0.58f));
        for (int i = 0; i < 6; ++i) b.box({-2.4f + 0.96f * float(i), 2.3f, 0.05f}, {0.42f, 0.9f, 0.04f});
        b.surface(-1).color(vec3(0.1f));
        for (int i = 0; i < 6; ++i) b.box({-2.4f + 0.96f * float(i), 2.4f, 0.095f}, {0.25f, 0.65f, 0.004f});
        roof(b, 3.5f, 0.8f, 3.4f, 28.0f, 0.0f, 0.08f, kDark, Tex::Wood);
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kWood);
        for (float x = -3.3f; x <= 3.31f; x += 0.55f) b.box({x, 0.65f, 1.6f}, {0.04f, 0.65f, 0.04f});
        b.box({0, 1.2f, 1.6f}, {3.4f, 0.04f, 0.04f});
        m.kosatsu = reg(b, "edo_kosatsu");
    }
    {  // yanagi: sauce llorón de los canales
        MeshBuilder b;
        b.surface(Tex::Bark, 1.0f, 0.4f).color(vec3(0.45f, 0.4f, 0.33f));
        curvedLimb(b, {0, 0, 0}, {0.4f, 2.5f, 0.1f}, {0.1f, 4.6f, 0}, 0.3f, 0.16f, 4, 7);
        for (int k = 0; k < 5; ++k) {
            const float a = float(k) * 1.26f;
            curvedLimb(b, {0.1f, 4.3f, 0}, {std::cos(a) * 1.4f, 5.6f, std::sin(a) * 1.4f}, {std::cos(a) * 2.5f, 5.4f, std::sin(a) * 2.5f}, 0.1f, 0.03f, 3, 5);
        }
        b.surface(Tex::Leaves, 0.8f, 0.5f);
        for (int i = 0; i < 90; ++i) {
            const float a = hashf(u32(i) * 7u + 1u) * 6.2832f, r = 0.6f + 2.4f * std::sqrt(hashf(u32(i) * 7u + 2u));
            const float top = 5.0f + 0.8f * hashf(u32(i) * 7u + 3u) - r * 0.15f, len = 2.4f + 2.2f * hashf(u32(i) * 7u + 4u);
            const vec3 c(std::cos(a) * r, top - len * 0.5f, std::sin(a) * r);
            const vec3 g = vec3(0.42f, 0.55f, 0.22f) * (0.8f + 0.35f * hashf(u32(i) * 7u + 5u));
            b.color(g, 1.0f).pushTRS(c, ry(a)).box({0, 0, 0}, {0.16f, len * 0.5f, 0.02f}).pop();
        }
        m.willow = reg(b, "edo_yanagi");
    }
    {  // balsa de troncos flotando en los estanques de madera (kiba)
        MeshBuilder b;
        b.surface(Tex::Bark, 1.0f, 0.4f);
        for (int i = 0; i < 7; ++i) {
            const float r = 0.28f + 0.08f * hashf(u32(i) + 40u);
            b.color(vec3(0.55f, 0.45f, 0.35f) * (0.85f + 0.3f * hashf(u32(i) + 50u)));
            b.pushTRS({-1.9f + 0.62f * float(i), 0.0f, (hashf(u32(i) + 60u) - 0.5f) * 1.2f}, rx(kPi * 0.5f)).cylinder(-4.0f, 4.0f, r, r, 7, true).pop();
        }
        m.logs = reg(b, "edo_logs");
    }
    {  // pila de madera de obra apoyada en un bastidor (almacenes de madera)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.5f).color(kDark);
        limb(b, {-3.0f, 0, -0.8f}, {-3.0f, 4.6f, -0.8f}, 0.1f, 0.1f, 5);
        limb(b, {3.0f, 0, -0.8f}, {3.0f, 4.6f, -0.8f}, 0.1f, 0.1f, 5);
        limb(b, {-3.0f, 4.4f, -0.8f}, {3.0f, 4.4f, -0.8f}, 0.08f, 0.08f, 5);
        b.surface(Tex::Wood, 1.5f, 0.6f);
        for (int i = 0; i < 26; ++i) {
            const float x = -2.8f + 0.22f * float(i);
            b.color(vec3(0.8f, 0.68f, 0.5f) * (0.85f + 0.3f * hashf(u32(i) + 70u)));
            limb(b, {x, 0, 0.3f + 0.2f * hashf(u32(i) + 80u)}, {x + 0.05f, 4.4f + 0.6f * hashf(u32(i) + 90u), -0.6f}, 0.08f, 0.07f, 4);
        }
        m.lumber = reg(b, "edo_lumber");
    }
    {  // bastidor de tintoreros: mastiles altos con telas largas tendidas (color por instancia)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.5f).color(kDark);
        for (float x : {-3.0f, 3.0f}) limb(b, {x, 0, 0}, {x, 9.0f, 0}, 0.09f, 0.07f, 5);
        limb(b, {-3.2f, 8.8f, 0}, {3.2f, 8.8f, 0}, 0.06f, 0.06f, 5);
        b.surface(Tex::Cloth, 1.0f, 0.3f);
        for (int i = 0; i < 5; ++i) {
            const float x = -2.4f + 1.2f * float(i);
            b.color(i % 2 ? vec3(0.95f) : vec3(0.75f), 0.8f).box({x, 5.0f, 0}, {0.42f, 3.8f, 0.01f});
        }
        m.dyeRack = reg(b, "edo_dye_rack");
    }
    {  // cementerio de templo: lapidas y sotoba
        MeshBuilder b;
        b.surface(Tex::Limestone, 1.0f, 0.5f);
        for (int i = 0; i < 12; ++i) {
            const float x = -4.0f + 2.2f * float(i % 5) + 0.4f * hashf(u32(i) + 100u), z = -2.0f + 2.0f * float(i / 5);
            const float hgt = 0.9f + 0.5f * hashf(u32(i) + 110u);
            b.color(vec3(0.62f, 0.62f, 0.6f) * (0.8f + 0.3f * hashf(u32(i) + 120u)));
            b.box({x, 0.15f, z}, {0.45f, 0.15f, 0.4f}).box({x, 0.3f + hgt * 0.5f, z}, {0.22f, hgt * 0.5f, 0.2f});
        }
        b.surface(Tex::Wood, 1.5f, 0.4f).color(vec3(0.75f, 0.7f, 0.6f));
        for (int i = 0; i < 6; ++i) b.box({-3.8f + 1.6f * float(i), 1.0f, 3.2f}, {0.05f, 1.0f, 0.01f});
        m.graves = reg(b, "edo_graves");
    }
    {  // nave del mercado de pescado: cubierta sobre postes con tinas y cestas
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.5f).color(kDark);
        for (float x : {-5.6f, 0.0f, 5.6f})
            for (float z : {-2.3f, 2.3f}) b.box({x, 1.4f, z}, {0.1f, 1.4f, 0.1f});
        roof(b, 6.2f, 3.2f, 2.8f, 16.0f, 0.0f, 0.1f, kWood, Tex::Boards);
        wall(b, Tex::Boards, 2.5f, 0.6f, kWood, {0, 0.45f, 0}, {5.4f, 0.05f, 1.6f});
        for (int i = 0; i < 6; ++i) {
            const float x = -4.6f + 1.85f * float(i);
            b.surface(Tex::Wood, 1.0f, 0.3f).color(vec3(0.7f, 0.55f, 0.35f)).pushTRS({x, 0.5f, -0.6f}).flat(false).cylinder(0.0f, 0.3f, 0.45f, 0.5f, 10, true).flat(true).pop();
            b.surface(-1).color(i % 2 ? vec3(0.55f, 0.58f, 0.62f) : vec3(0.75f, 0.35f, 0.3f)).box({x, 0.83f, -0.6f}, {0.38f, 0.04f, 0.38f});
            b.surface(Tex::DryGrass, 0.8f, 0.4f).color(vec3(0.75f, 0.65f, 0.45f)).pushTRS({x, 0.5f, 0.8f}).cylinder(0.0f, 0.35f, 0.3f, 0.4f, 8, true).pop();
        }
        m.fishShed = reg(b, "edo_fish_shed");
    }
    {  // joyato: faro de piedra en el muelle
        MeshBuilder b;
        wall(b, Tex::Ishigaki, 2.0f, 0.6f, kStone, {0, 1.0f, 0}, {2.2f, 1.0f, 2.2f});
        b.surface(Tex::Limestone, 1.0f, 0.5f).color(vec3(0.7f));
        b.cylinder(2.0f, 6.5f, 1.1f, 0.75f, 8, true);
        wall(b, Tex::Shoji, 1.0f, 0.3f, vec3(1.0f, 0.9f, 0.7f), {0, 7.3f, 0}, {0.8f, 0.8f, 0.8f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float sx : {-1.0f, 1.0f})
            for (float sz : {-1.0f, 1.0f}) b.box({sx * 0.8f, 7.3f, sz * 0.8f}, {0.08f, 0.8f, 0.08f});
        roof(b, 1.2f, 1.2f, 8.2f, 35.0f, 1.0f, 0.1f, kWood, Tex::Wood, vec3(0.5f, 0.48f, 0.44f));
        m.lighthouse = reg(b, "edo_joyato");
    }
    {  // embarcadero de madera (12 m hacia +Z) sobre pilotes
        MeshBuilder b;
        wall(b, Tex::Boards, 2.5f, 0.7f, kWood, {0, 3.0f, 6.0f}, {1.6f, 0.1f, 6.0f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        for (float z = 0.5f; z < 12.0f; z += 2.8f)
            for (float s : {-1.0f, 1.0f}) b.box({s * 1.5f, 0.5f, z}, {0.12f, 2.6f, 0.12f});
        m.pier = reg(b, "edo_pier");
    }
    {  // fardos de arroz (tawara) apilados en el muelle
        MeshBuilder b;
        b.surface(Tex::DryGrass, 0.8f, 0.5f).color(vec3(0.88f, 0.8f, 0.58f));
        for (int r = 0; r < 3; ++r)
            for (int i = 0; i < 4 - r; ++i)
                b.pushTRS({-1.05f + 0.7f * float(i) + 0.35f * float(r), 0.3f + 0.5f * float(r), 0}, rz(kPi * 0.5f)).cylinder(-0.7f, 0.7f, 0.3f, 0.3f, 8, true).pop();
        m.rice = reg(b, "edo_tawara");
    }
    {  // farol de papel rojo en un poste (calles de ocio, puertas de teatros)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark);
        limb(b, {0, 0, 0}, {0, 2.6f, 0}, 0.05f, 0.04f, 5);
        limb(b, {0, 2.5f, 0}, {0.5f, 2.5f, 0}, 0.025f, 0.025f, 4);
        b.surface(Tex::Shoji, 1.0f, 0.3f).color(vec3(0.95f, 0.25f, 0.15f), 0.4f).flat(false).sphere({0.5f, 2.05f, 0}, {0.26f, 0.38f, 0.26f}, 1).flat(true);
        b.surface(-1).color(vec3(0.08f)).box({0.5f, 2.45f, 0}, {0.15f, 0.04f, 0.15f}).box({0.5f, 1.66f, 0}, {0.15f, 0.03f, 0.15f});
        m.chochin = reg(b, "edo_chochin");
        MeshBuilder g;  // el papel encendido (de noche, emisivo, encima del farol)
        g.color(vec3(1.0f, 0.5f, 0.3f), 0.4f).flat(false).sphere({0.5f, 2.05f, 0}, {0.275f, 0.395f, 0.275f}, 1).flat(true);
        m.chochinGlow = reg(g, "edo_chochin_glow");
    }
    {  // tsuji-andon: farol de papel en lo alto de un poste, en cruces, cuestas y rellanos de escalera
        MeshBuilder b;
        b.surface(Tex::Rock, 0.8f, 0.6f).color(vec3(0.55f)).box({0, 0.12f, 0}, {0.22f, 0.12f, 0.22f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark).box({0, 0.85f, 0}, {0.065f, 0.62f, 0.065f});
        b.box({0, 1.5f, 0}, {0.29f, 0.03f, 0.29f});
        for (float x : {-0.21f, 0.21f})
            for (float z : {-0.21f, 0.21f}) b.box({x, 1.83f, z}, {0.025f, 0.31f, 0.025f});
        b.surface(Tex::Shoji, 1.0f, 0.3f).color(vec3(0.95f, 0.92f, 0.82f)).box({0, 1.83f, 0}, {0.2f, 0.3f, 0.2f});
        b.surface(Tex::Wood, 1.5f, 0.4f).color(kDark).box({0, 2.16f, 0}, {0.3f, 0.03f, 0.3f});
        b.cylinder(2.19f, 2.42f, 0.38f, 0.05f, 4);
        m.andon = reg(b, "edo_andon");
        MeshBuilder g;
        g.color(vec3(1.0f, 0.85f, 0.6f), 0.4f).box({0, 1.83f, 0}, {0.205f, 0.305f, 0.205f});
        m.andonGlow = reg(g, "edo_andon_glow");
    }
    {  // sento: casa de banos con entrada de karahafu (tejado curvo) y chimenea
        MeshBuilder b;
        wall(b, Tex::Boards, 2.5f, 0.8f, kWood, {0, 2.3f, 0}, {7.0f, 2.3f, 6.0f});
        wall(b, Tex::Plaster, 3.0f, 0.8f, kPlaster, {0, 5.2f, 0}, {6.8f, 0.6f, 5.8f});
        roof(b, 7.6f, 6.8f, 5.8f, 24.0f, 0.5f, 0.25f, kPlaster);
        b.surface(-1).color(vec3(0.05f)).box({0, 1.3f, 6.02f}, {1.6f, 1.3f, 0.02f});
        b.surface(Tex::Cloth, 1.0f, 0.3f).color(vec3(0.15f, 0.2f, 0.45f)).box({-0.8f, 2.2f, 6.06f}, {0.75f, 0.5f, 0.02f});
        b.color(vec3(0.6f, 0.12f, 0.1f)).box({0.8f, 2.2f, 6.06f}, {0.75f, 0.5f, 0.02f});
        b.surface(Tex::Kawara, 2.4f, 0.8f).color(kRoofTone);  // karahafu: tejadillo curvo sobre la puerta
        for (int i = 0; i < 6; ++i) {
            const float a0 = kPi * float(i) / 6.0f, a1 = kPi * float(i + 1) / 6.0f;
            const float x0 = -2.4f * std::cos(a0), x1 = -2.4f * std::cos(a1), y0 = 3.2f + 0.9f * std::sin(a0), y1 = 3.2f + 0.9f * std::sin(a1);
            b.quad({x0, y0, 7.4f}, {x1, y1, 7.4f}, {x1, y1, 5.8f}, {x0, y0, 5.8f}, true);
        }
        b.surface(Tex::Brick, 1.0f, 0.4f).color(vec3(0.5f, 0.45f, 0.4f)).box({5.5f, 7.0f, -4.5f}, {0.5f, 3.5f, 0.5f});
        m.sento = reg(b, "edo_sento");
    }
    HZ_INFO("Edo: mallas con %d triangulos visibles; quitados %d enterrados o apoyados en el suelo y %d que no se ven desde fuera",
            keptTotal, culledTotal, hiddenTotal);
    if (vis && visUsed.size() != visCache.size() || [&] {
            for (const auto& [k, v] : visUsed)
                if (!visCache.count(k)) return true;
            return false;
        }()) {
        std::filesystem::create_directories("cache");
        if (FILE* f = std::fopen(kVisCache, "wb")) {
            for (const auto& [k, v] : visUsed) {
                const u32 n = u32(v.size());
                std::fwrite(&k, 8, 1, f), std::fwrite(&n, 4, 1, f);
                if (n) std::fwrite(v.data(), 1, n, f);
            }
            std::fclose(f);
        }
    }
    return m;
}
} // namespace game
