#include "JapanLandmarks.h"
#include "MeshHelpers.h"
#include "CosmoTree.h"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace game {

namespace {
vec2 perpL(vec2 d) { return vec2(-d.y, d.x); }
// giro sobre Y que lleva el eje X local a la direccion d (xz)
float yawOf(vec2 d) { return std::atan2(-d.y, d.x); }

// Agua de un estanque elipsoidal: caja ajustada a la elipse girada (+ margen de orilla)
WaterBody basinWater(const LmBasin& b, float depth, vec3 tint) {
    const float c = std::cos(b.rotation), s = std::sin(b.rotation);
    const float hx = std::sqrt(b.radii.x * b.radii.x * c * c + b.radii.y * b.radii.y * s * s) + 3.0f;
    const float hz = std::sqrt(b.radii.x * b.radii.x * s * s + b.radii.y * b.radii.y * c * c) + 3.0f;
    WaterBody w;
    w.min = b.center - vec2(hx, hz);
    w.max = b.center + vec2(hx, hz);
    w.level = b.level;
    w.depth = depth;
    w.tint = tint;
    return w;
}
} // namespace

// =====================================================================================
// Planificacion (coordenadas del mapa horneado: x = este, z = sur; 1 m de mundo ~ 40 m reales)
// =====================================================================================
JapanLandmarks planJapanLandmarks(const TerrainGenerator& gen) {
    JapanLandmarks out;
    auto set = std::make_shared<LandmarkSet>();
    out.set = set;
    auto H0 = [&](vec2 p) { return gen.height(p.x, p.y); };
    // altura con los parajes anadidos hasta ahora (para encadenar: terraza sobre un circo...)
    auto H = [&](vec2 p) {
        const float b = H0(p);
        float h;
        return set->apply(p.x, p.y, b, 0.0f, h) ? h : b;
    };

    // ---------------- Monte Fuji: lenguas de nieve por los barrancos ----------------
    const vec2 fuji(3805.0f, 4492.0f);
    set->add(LmSnowStreaks{fuji, 650.0f, 70.0f, 0.0f});

    // ---------------- Shibazakura (Motosu): campo de flores con estanque frente al Fuji ----------------
    {
        const vec2 field(3292.0f, 3906.0f);
        const vec2 toFuji = glm::normalize(fuji - field);
        const float level = H0(field);
        set->add(LmFlatten{field, 120.0f, 90.0f, level, 0.2f});
        LmBasin pond;
        pond.center = field + toFuji * 82.0f;
        pond.radii = vec2(38.0f, 15.0f);
        pond.rotation = std::atan2(toFuji.y, toFuji.x) + kPi * 0.5f;
        pond.level = level - 0.5f;
        pond.depth = 1.6f;
        pond.bankSlope = 0.12f;
        set->add(pond);
        set->addWater(basinWater(pond, 1.8f, vec3(0.05f, 0.15f, 0.17f)));
        set->addZone({field, 128.0f, kLmPhlox});
    }

    // ---------------- Momiji: orilla norte del Kawaguchiko ----------------
    set->addZone({vec2(3910.0f, 4025.0f), 150.0f, kLmMomiji});

    // ---------------- Garganta de Takachiho ----------------
    {
        const vec2 T(-12600.0f, 11890.0f);
        // meseta de lava: el rio corre a nivel constante, asi que primero se allana el terreno
        const float plateau = 136.0f;
        set->add(LmFlatten{T, 250.0f, 170.0f, plateau, 0.25f});
        LmChannel g;
        const vec2 offs[] = {{-215, -85}, {-150, -42}, {-70, -30}, {0, 0}, {70, 38}, {148, 44}, {215, 85}};
        for (vec2 o : offs) g.points.push_back(T + o);
        g.halfTop = 11.0f;
        g.halfFloor = 7.0f;
        g.floor = plateau - 30.0f;
        g.wallNoise = 2.5f;
        g.taper = 55.0f;
        set->add(g);
        WaterBody w;
        w.min = vec2(1e30f);
        w.max = vec2(-1e30f);
        for (vec2 p : g.points) {
            w.min = glm::min(w.min, p - vec2(g.halfTop + 6.0f));
            w.max = glm::max(w.max, p + vec2(g.halfTop + 6.0f));
        }
        w.level = g.floor + 1.0f;
        w.depth = 2.6f;
        w.tint = vec3(0.02f, 0.20f, 0.13f);  // verde esmeralda
        set->addWater(w);

        // Cascada Manai: cae desde el borde sur de la meseta al rio
        {
            const vec2 a = T + offs[2], b = T + offs[3];
            const vec2 d = glm::normalize(b - a), n = perpL(d);
            Waterfall f;
            f.dir = -n;
            f.lip = (a + b) * 0.5f + n * (g.halfTop + 2.0f);
            f.width = 4.5f;
            f.pool = w.level;
            out.falls.push_back(f);
        }
        // Puente de piedra en arco sobre la garganta
        {
            const vec2 a = T + offs[4], b = T + offs[5];
            const vec2 d = glm::normalize(b - a);
            out.props.push_back({LmPropKind::Bridge, (a + b) * 0.5f, vec2(0.0f), yawOf(perpL(d))});
        }
        // Barcas de remos en el agua
        for (int i : {1, 2, 3}) {
            const vec2 a = T + offs[i], b = T + offs[i + 1];
            const vec2 d = glm::normalize(b - a);
            const vec2 p = glm::mix(a, b, i == 2 ? 0.75f : 0.4f) + perpL(d) * (i == 1 ? 2.0f : -1.5f);
            out.props.push_back({LmPropKind::Boat, p, vec2(0.0f), yawOf(d) + (i == 3 ? 0.25f : -0.15f), w.level});
        }
        set->addZone({T, 300.0f, kLmGorge});
    }

    // ---------------- Nachi: pagoda de tres pisos frente a la gran cascada ----------------
    {
        const vec2 C(-2802.0f, 9233.0f);
        const vec2 open = glm::normalize(vec2(0.234f, 0.972f));  // el anfiteatro mira al sur, a la pagoda
        LmBowl bw;
        bw.center = C;
        bw.radius = 80.0f;
        bw.falloff = 260.0f;
        bw.rimVar = 0.18f;
        bw.floor = 22.0f;
        bw.rim = 130.0f;
        bw.openDir = open;
        bw.openHalfAngle = 0.55f;
        bw.wallExp = 5.0f;
        bw.jag = 0.08f;
        bw.outletSlope = 0.25f;
        set->add(bw);
        // poza al pie de la cascada
        LmBasin pool;
        pool.center = C - open * (bw.radius * 0.6f);
        pool.radii = vec2(15.0f, 11.0f);
        pool.rotation = std::atan2(open.y, open.x) + kPi * 0.5f;
        pool.level = H(pool.center) + 0.4f;
        pool.depth = 2.0f;
        pool.bankSlope = 6.0f;  // orilla corta: la caja del estanque no debe recortar la pared
        set->add(pool);
        set->addWater(basinWater(pool, 2.2f, vec3(0.04f, 0.15f, 0.13f)));
        Waterfall f;
        f.dir = open;
        f.lip = C - open * (bw.radius * 0.985f);
        f.width = 11.0f;
        f.pool = pool.level;
        out.falls.push_back(f);
        // torii frente a la poza (santuario de la cascada)
        out.props.push_back({LmPropKind::Torii, pool.center + open * 24.0f, vec2(0.0f), yawOf(perpL(open))});
        // terraza de la pagoda en la colina de enfrente
        const vec2 P = C + open * 200.0f;
        const float tl = H(P);
        set->add(LmFlatten{P, 15.0f, 14.0f, tl, 0.0f});
        out.props.push_back({LmPropKind::Pagoda, P, vec2(0.0f), yawOf(perpL(open))});
        // escalinata de piedra bajando de la terraza hacia el valle, con faroles
        const vec2 s0 = P - open * 14.0f, s1 = P - open * 52.0f;
        out.props.push_back({LmPropKind::Stairs, s0, s1, 0.0f});
        for (float t : {0.15f, 0.5f, 0.85f})
            for (float side : {-1.0f, 1.0f})
                out.props.push_back({LmPropKind::Lantern, glm::mix(s0, s1, t) + perpL(open) * (side * 2.6f), vec2(0.0f), 0.0f});
        set->addZone({P, 170.0f, kLmNachi});
        // vista despejada desde el mirador del recorrido hasta la pagoda
        for (float t = 0.0f; t <= 75.0f; t += 10.0f) {
            const vec2 q = P + open * t;
            out.clears.push_back({dvec3(q.x, 0.0, q.y), 9.0f});
        }
    }

    // ---------------- Circo de Senjojiki (Alpes Centrales) ----------------
    {
        const vec2 C(1900.0f, 3367.0f);
        LmBowl c;
        c.center = C;
        c.radius = 230.0f;
        c.falloff = 260.0f;
        c.floor = H0(C);
        c.rim = c.floor + 175.0f;
        c.openDir = glm::normalize(vec2(-1.0f, 0.1f));
        c.openHalfAngle = 0.5f;
        c.wallExp = 2.4f;
        c.jag = 0.13f;
        c.rimVar = 0.32f;
        c.outletSlope = 0.08f;
        set->add(c);
        set->add(LmSnowStreaks{C, 420.0f, 45.0f, 115.0f});
        set->addZone({C, 215.0f, kLmCirque});
    }

    // ---------------- Dunas de Tottori ----------------
    {
        LmDunes d;
        d.center = vec2(-6157.0f, 4040.0f);
        d.axis = glm::normalize(vec2(1.0f, -0.23f));  // la costa; tierra adentro = sur
        d.halfLength = 470.0f;
        d.inland = 240.0f;
        d.ridgeOffset = 120.0f;
        d.ridgeHeight = 32.0f;
        d.base = 2.5f;
        set->add(d);
        set->addZone({d.center + perpL(d.axis) * 200.0f, 560.0f, kLmDunes});
    }

    // ---------------- Daisekirin-zan (Okinawa): meseta de caliza sobre el mar ----------------
    {
        const vec2 K(-17080.0f, 23080.0f);
        set->add(LmFlatten{K, 130.0f, 90.0f, 16.0f, 1.0f});
        set->addZone({K, 175.0f, kLmKarst});
        out.karstCenter = K;
        // anillo de pasarelas de madera serpenteando entre los pinaculos
        const int n = 18;
        for (int i = 0; i < n; ++i) {
            const float a = float(i) / float(n) * 2.0f * kPi;
            const float r = 58.0f + 12.0f * std::sin(a * 3.0f + 0.7f) + 6.0f * std::sin(a * 5.0f);
            out.walkway.push_back(K + vec2(std::cos(a), std::sin(a)) * r);
        }
    }
    return out;
}

// =====================================================================================
// Mallas
// =====================================================================================
LandmarkMeshes buildLandmarkMeshes(Renderer& r) {
    LandmarkMeshes m{};
    const vec3 vermilion(0.80f, 0.17f, 0.07f), white(0.86f, 0.84f, 0.78f), roof(0.13f, 0.12f, 0.12f), wood(0.30f, 0.20f, 0.14f);
    const vec3 stone(0.52f, 0.51f, 0.47f), bronze(0.28f, 0.24f, 0.16f);
    {  // Pagoda de tres pisos (sanjunoto) bermellon: cuerpos que se estrechan, aleros enormes
        MeshBuilder b;
        b.surface(Tex::Rock, 0.5f, 0.3f).color(stone).box({0, 0.35f, 0}, {5.6f, 0.7f, 5.6f});
        b.box({0, -0.6f, 0}, {6.0f, 0.5f, 6.0f});
        for (int k = 0; k < 3; ++k) {
            const float y0 = 1.05f + float(k) * 6.3f;
            const float w = 3.5f - float(k) * 0.45f;
            const float hgt = 3.6f - float(k) * 0.3f;
            // cuerpo: muros blancos entre pilares bermellon y puertas oscuras
            b.surface(Tex::Wood, 0.6f, 0.15f).color(white).box({0, y0 + hgt * 0.5f, 0}, {w - 0.08f, hgt * 0.5f, w - 0.08f});
            b.color(vermilion);
            for (int i = -1; i <= 1; ++i)
                for (int j = -1; j <= 1; ++j) {
                    if (i == 0 && j == 0) continue;
                    b.pushTRS({float(i) * w, y0, float(j) * w}).cylinder(0.0f, hgt, 0.2f, 0.18f, 6, false).pop();
                }
            b.box({0, y0 + hgt - 0.2f, 0}, {w + 0.06f, 0.2f, w + 0.06f});    // dintel
            b.box({0, y0 + 0.15f, 0}, {w + 0.06f, 0.15f, w + 0.06f});        // zocalo
            for (int s = 0; s < 4; ++s) {                                     // puertas
                const quat q = ry(float(s) * kPi * 0.5f);
                b.pushTRS({0, 0, 0}, q).color(vermilion * 0.6f).box({0, y0 + hgt * 0.45f, w - 0.02f}, {w * 0.32f, hgt * 0.33f, 0.06f}).pop();
            }
            // ménsulas (tokyo) en voladizo y alero
            b.color(vermilion * 0.85f).box({0, y0 + hgt + 0.3f, 0}, {w + 0.9f, 0.3f, w + 0.9f});
            b.color(white).box({0, y0 + hgt + 0.62f, 0}, {w + 1.6f, 0.06f, w + 1.6f});
            const float e0 = (w + 3.0f) * 1.4142f, e1 = (w + 2.7f) * 1.4142f, e2 = (w * 0.55f) * 1.4142f;
            b.surface(Tex::Brick, 2.0f, 0.0f).color(roof * 0.7f);
            b.pushTRS({0, 0, 0}, ry(kPi * 0.25f));
            b.cylinder(y0 + hgt + 0.68f, y0 + hgt + 1.0f, e0, e1, 4, true);   // borde del alero
            b.cylinder(y0 + hgt + 1.0f, y0 + hgt + 2.15f, e1, e2, 4, true);    // faldon del tejado
            b.pop();
            // puntas del alero levantadas (sorizane)
            for (int s = 0; s < 4; ++s) {
                const float a = float(s) * kPi * 0.5f + kPi * 0.25f;
                const vec3 dir(std::cos(a), 0.0f, std::sin(a));
                b.pushTRS(dir * (e0 * 0.97f) + vec3(0, y0 + hgt + 1.0f, 0), glm::angleAxis(-a, vec3(0, 1, 0)) * rz(0.35f));
                b.box({0, 0, 0}, {0.7f, 0.12f, 0.35f});
                b.pop();
            }
        }
        // sorin: mastil de bronce con nueve anillos y joya
        const float top = 1.05f + 2.0f * 6.3f + 3.0f + 2.15f;
        b.surface(Tex::Rock, 1.0f, 0.1f).color(bronze);
        b.cylinder(top - 0.3f, top + 0.5f, 0.9f, 0.7f, 6, true);
        b.cylinder(top + 0.5f, top + 7.5f, 0.14f, 0.1f, 6, false);
        for (int i = 0; i < 9; ++i) b.cylinder(top + 1.2f + float(i) * 0.55f, top + 1.32f + float(i) * 0.55f, 0.55f - float(i) * 0.02f, 0.55f - float(i) * 0.02f, 8, true);
        b.flat(false).sphere({0, top + 7.8f, 0}, {0.3f, 0.45f, 0.3f}, 0, 0.0f);
        b.flat(true);
        m.pagoda = r.registerMesh(b.build(), "pagoda");
    }
    {  // Puente de piedra en arco (luz 32 m, eje X), tablero con la cara superior en y = 0
        MeshBuilder b;
        b.surface(Tex::Rock, 0.4f, 0.35f).color(stone).jitter(0.04f, 77);
        b.box({0, -0.4f, 0}, {21.0f, 0.4f, 2.3f});
        for (float z : {-2.05f, 2.05f}) b.box({0, 0.45f, z}, {21.0f, 0.45f, 0.22f});   // pretiles
        const int n = 18;
        const float span = 16.0f, rise = 13.0f;
        for (int i = 0; i < n; ++i) {
            const float a0 = kPi * float(i) / float(n), a1 = kPi * float(i + 1) / float(n);
            const vec3 p0(span * std::cos(a0), -0.8f - rise + rise * std::sin(a0), 0), p1(span * std::cos(a1), -0.8f - rise + rise * std::sin(a1), 0);
            const vec3 c = (p0 + p1) * 0.5f, d = p1 - p0;
            b.pushTRS(c, rz(std::atan2(d.y, d.x))).box({0, 0, 0}, {glm::length(d) * 0.5f + 0.1f, 0.75f, 2.1f}).pop();
            // timpano: relleno entre el arco y el tablero
            const float fillTop = -0.8f, fillBot = c.y + 0.6f;
            if (fillTop - fillBot > 0.3f)
                b.color(stone * 0.88f).box({c.x, (fillTop + fillBot) * 0.5f, 0}, {glm::length(d) * 0.5f, (fillTop - fillBot) * 0.5f, 1.9f}).color(stone);
        }
        // estribos que se clavan en las paredes
        for (float x : {-18.5f, 18.5f}) b.box({x, -8.0f, 0}, {3.0f, 7.5f, 2.4f});
        b.jitter(0.0f);
        b.surface(Tex::Moss, 1.0f, 0.4f).color(srgb(0.35f, 0.48f, 0.26f));
        for (float x : {-12.0f, -5.0f, 6.0f, 13.0f}) b.box({x, 0.92f, 2.05f}, {1.2f, 0.05f, 0.25f});
        m.bridge = r.registerMesh(b.build(), "stone_bridge");
    }
    {  // Barca de remos (5 m, eje X)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.0f, 0.3f).color(wood);
        taperBox(b, -0.35f, 0.25f, vec2(1.9f, 0.45f), vec2(2.3f, 0.7f));
        b.pushTRS({2.45f, 0.05f, 0}, ry(kPi * 0.25f)).box({0, 0, 0}, {0.45f, 0.3f, 0.45f}).pop();
        b.pushTRS({-2.45f, 0.05f, 0}, ry(kPi * 0.25f)).box({0, 0, 0}, {0.45f, 0.3f, 0.45f}).pop();
        b.color(wood * 0.5f).box({0, 0.2f, 0}, {2.0f, 0.06f, 0.55f});
        b.color(wood * 1.3f).box({0.6f, 0.32f, 0}, {0.18f, 0.04f, 0.66f}).box({-0.9f, 0.32f, 0}, {0.18f, 0.04f, 0.66f});
        b.color(wood * 1.2f).pushTRS({0.6f, 0.35f, 0.75f}, rz(-0.3f)).box({0, 0, 0}, {1.4f, 0.03f, 0.05f}).pop();
        m.boat = r.registerMesh(b.build(), "rowboat");
    }
    {  // Pasarela: tramo unitario a lo largo de X (se escala con la longitud) + poste con baranda
        MeshBuilder b;
        b.surface(Tex::Wood, 1.0f, 0.3f).color(srgb(0.55f, 0.42f, 0.30f));
        b.box({0, -0.06f, 0}, {0.5f, 0.06f, 0.8f});
        b.color(srgb(0.45f, 0.34f, 0.24f));
        for (float z : {-0.78f, 0.78f}) b.box({0, 0.95f, z}, {0.5f, 0.04f, 0.04f}).box({0, 0.5f, z}, {0.5f, 0.025f, 0.025f});
        m.walkDeck = r.registerMesh(b.build(), "walk_deck");
        MeshBuilder p;
        p.surface(Tex::Wood, 1.0f, 0.3f).color(srgb(0.42f, 0.32f, 0.22f));
        for (float z : {-0.78f, 0.78f}) p.box({0, -1.4f, z}, {0.07f, 2.4f, 0.07f});
        p.box({0, -0.2f, 0}, {0.07f, 0.07f, 0.85f});
        m.walkPost = r.registerMesh(p.build(), "walk_post");
    }
    {  // Peldano de piedra (1 x 1 x 1, se escala)
        MeshBuilder b;
        b.surface(Tex::Rock, 0.5f, 0.3f).color(stone).jitter(0.03f, 5).box({0, -0.5f, 0}, {0.5f, 0.5f, 0.5f});
        m.step = r.registerMesh(b.build(), "stone_step");
    }
    {  // Torre de caliza (Daisekirin): agujas dentadas a trozos desplazados, vetas oscuras y matas
        auto spire = [](MeshBuilder& b, u32 seed, float h, float r0, int pieces) {
            const vec3 lime = srgb(0.74f, 0.74f, 0.70f), dark = srgb(0.40f, 0.41f, 0.40f);
            vec3 base(0.0f, -0.8f, 0.0f);
            float r = r0;
            for (int k = 0; k < pieces; ++k) {
                const float t = float(k) / float(pieces);
                const float ph = h / float(pieces) * (0.8f + 0.5f * hashf(seed + u32(k) * 7u));
                const float rTop = std::max(0.08f, r * (0.55f + 0.3f * hashf(seed + u32(k) * 11u)));
                // vetas: los trozos alternan caliza clara y gris de lluvia
                b.surface(Tex::Limestone, 0.9f, 0.5f).color(glm::mix(lime, dark, 0.15f + 0.45f * hashf(seed + u32(k) * 13u) * t)).jitter(0.28f * r0, seed + u32(k));
                const quat q = rz((hashf(seed + u32(k) * 17u) - 0.5f) * 0.35f) * rx((hashf(seed + u32(k) * 19u) - 0.5f) * 0.35f) *
                               ry(hashf(seed + u32(k) * 23u) * 6.28f);
                b.pushTRS(base, q).cylinder(0.0f, ph + 0.3f, r, rTop, 5 + int(hashf(seed + u32(k)) * 3.0f), k == pieces - 1).pop();
                base += q * vec3(0.0f, ph, 0.0f);
                r = rTop * 1.08f;
                // matas en las repisas
                if (k > 0 && k < pieces - 1 && hashf(seed + u32(k) * 29u) < 0.6f) {
                    b.jitter(0.0f);
                    cardCrown(b, base + vec3(r * 0.6f, -0.1f, 0.0f), vec3(0.7f, 0.35f, 0.6f), 5, Tex::LeafCard, srgb(0.14f, 0.32f, 0.12f),
                              srgb(0.32f, 0.52f, 0.20f), 0.4f, seed * 3u + u32(k), 0.8f);
                }
            }
            b.jitter(0.0f);
        };
        MeshBuilder b;
        spire(b, 91u, 11.0f, 2.2f, 5);
        b.pushTRS({1.7f, 0.0f, 1.0f}, ry(0.7f));
        spire(b, 133u, 6.5f, 1.3f, 4);
        b.pop();
        b.pushTRS({-1.5f, 0.0f, -1.2f}, ry(2.1f));
        spire(b, 177u, 4.5f, 1.1f, 3);
        b.pop();
        b.surface(Tex::Moss, 1.0f, 0.5f).color(srgb(0.30f, 0.46f, 0.22f)).flat(false);
        b.sphere({0.0f, 0.0f, 0.0f}, {3.2f, 0.5f, 2.8f}, 0, 0.35f);
        b.flat(true);
        m.karstTower = r.registerMesh(b.build(), "karst_tower");
        MeshBuilder s2;
        spire(s2, 211u, 3.6f, 0.9f, 3);
        s2.pushTRS({-0.8f, 0.0f, 0.5f}, ry(1.3f));
        spire(s2, 223u, 2.0f, 0.55f, 2);
        s2.pop();
        m.karstSpire = r.registerMesh(s2.build(), "karst_spire");
    }
    {  // Taro gigante (kuwazu-imo): hojas acorazonadas enormes sobre peciolos
        MeshBuilder b;
        const vec3 leafD = srgb(0.16f, 0.40f, 0.14f), leafL = srgb(0.38f, 0.62f, 0.22f), stem = srgb(0.36f, 0.52f, 0.26f);
        for (int i = 0; i < 6; ++i) {
            const float a = float(i) * 1.047f + hashf(u32(i) + 11u) * 0.4f;
            const vec3 dir(std::cos(a), 0.0f, std::sin(a));
            const float len = 1.1f + 0.5f * hashf(u32(i) + 21u);
            const vec3 tip = dir * (0.35f + len * 0.25f) + vec3(0, 1.0f + len * 0.6f, 0);
            b.color(stem, 0.3f);
            limb(b, {0, 0, 0}, tip, 0.05f, 0.03f, 4);
            // hoja: abanico de triangulos (nervio central claro), inclinada hacia fuera y abajo
            const vec3 fwd = glm::normalize(dir + vec3(0, -0.45f, 0));
            const vec3 side = glm::normalize(glm::cross(vec3(0, 1, 0), dir));
            const vec3 up = glm::normalize(glm::cross(fwd, side));
            const float L = len, W = len * 0.62f;
            const vec2 outline[] = {{-0.15f, 0.0f}, {0.05f, 0.45f}, {0.35f, 0.62f}, {0.7f, 0.5f}, {1.0f, 0.0f},
                                    {0.7f, -0.5f}, {0.35f, -0.62f}, {0.05f, -0.45f}, {-0.15f, 0.0f}};
            const vec3 c0 = tip + fwd * (L * 0.3f);
            for (int k = 0; k + 1 < int(std::size(outline)); ++k) {
                const vec2 o0 = outline[k], o1 = outline[k + 1];
                const vec3 p[3] = {c0, tip + fwd * (L * o0.x) + side * (W * o0.y) - up * (0.12f * std::abs(o0.y)),
                                   tip + fwd * (L * o1.x) + side * (W * o1.y) - up * (0.12f * std::abs(o1.y))};
                const vec3 n[3] = {up, up, up};
                const vec4 col[3] = {vec4(leafL, 0.6f), vec4(leafD, 0.9f), vec4(leafD, 0.9f)};
                b.triangleEx(p, n, col, true);
            }
        }
        m.taro = r.registerMesh(b.build(), "taro");
    }
    {  // Matorral alpino de otono (dakekanba / nanakamado enanos): mata de varios tallos ahorquillados
       // con ramilletes claros (el rojo/naranja/amarillo lo pone el tinte de instancia)
        CTTree t;
        t.seed = 121; t.amount = 3; t.spread = 2.5f; t.height = 0.8f; t.radiusBottom = 0.05f; t.radiusTop = 0.025f; t.lean = 0.6f;
        t.wobble = 0.15f; t.trunkSides = 4; t.trunkRings = 2; t.sinkDepth = 0.1f;
        t.levels = {{.count = 3, .terminal = true, .start = 0.3f, .end = 1.0f, .angle = 50.0f, .length = 0.8f, .radius = 0.7f,
                     .segments = 2, .gnarl = 0.4f, .upForce = 0.1f}};
        t.leafCount = 2; t.leafTip = true; t.leafSize = 0.75f; t.leafAngle = 55.0f; t.canopyNormals = 0.8f; t.innerAO = 0.45f;
        t.leafLayer = Tex::CrownCard;
        t.leafDark = srgb(0.62f, 0.58f, 0.52f); t.leafLight = srgb(0.98f, 0.95f, 0.88f);
        t.bark = srgb(0.30f, 0.24f, 0.22f); t.wind = 0.3f;
        MeshBuilder b;
        growCT(b, t, 0);
        m.scrub = r.registerMesh(b.build(), "alpine_scrub");
    }
    {  // Cojin de shibazakura (musgo rosa): mata baja; el color lo pone el tinte por franjas
        MeshBuilder b;
        b.surface(Tex::Flowers, 1.0f, 0.0f).color(vec3(1.0f), 0.15f).flat(false);
        b.sphere({0.0f, 0.0f, 0.0f}, {0.95f, 0.28f, 0.95f}, 0, 0.15f);
        m.phlox = r.registerMesh(b.build(), "phlox");
        MeshBuilder l;
        l.surface(Tex::Flowers, 1.0f, 0.0f).color(vec3(1.0f));
        l.quad({-1.0f, 0.12f, -1.0f}, {-1.0f, 0.12f, 1.0f}, {1.0f, 0.12f, 1.0f}, {1.0f, 0.12f, -1.0f}, false);  // normal hacia arriba
        m.phloxLod = r.registerMesh(l.build(), "phlox_lod");
    }
    {  // Alfombra de hojas caidas de momiji (tarjetas casi planas)
        MeshBuilder b;
        b.color(srgb(0.85f, 0.30f, 0.18f), 0.0f);
        b.cardSurface(Tex::MapleCard, 0.3f);
        for (int i = 0; i < 3; ++i) {
            const float a = float(i) * 2.1f;
            const vec3 c(std::cos(a) * 0.5f, 0.04f + 0.02f * float(i), std::sin(a) * 0.5f);
            b.card(c, vec3(std::cos(a + 0.5f), 0.0f, std::sin(a + 0.5f)) * 0.7f, vec3(-std::sin(a + 0.5f), 0.0f, std::cos(a + 0.5f)) * 0.7f,
                   c - vec3(0, 50.0f, 0), 1.0f);
        }
        m.fallenLeaves = r.registerMesh(b.build(), "fallen_leaves");
    }
    return m;
}

// =====================================================================================
// Cascadas: el chorro sale del borde con una parabola y se pega a la pared si esta delante
// =====================================================================================
void buildWaterfalls(Renderer& r, const TerrainGenerator& gen, std::vector<Waterfall>& falls) {
    for (Waterfall& f : falls) {
        f.path.clear();
        // borde: punto mas alto unos metros alrededor de la posicion nominal (el labio real)
        const float top = gen.height(f.lip.x, f.lip.y) + 0.3f;
        const float v = 2.2f;  // velocidad horizontal de salida (m/s)
        for (int i = 0; i < 200; ++i) {
            const float s = float(i) * 0.6f;
            const vec2 p = f.lip + f.dir * s;
            const float t = s / v;
            const float fall = top - 4.9f * t * t;
            const float ground = gen.height(p.x, p.y) + 0.6f;
            float y = std::max(fall, ground);
            if (i > 0) y = std::min(y, f.path.back().y);  // nunca sube
            f.path.push_back(vec3(p.x, y, p.y));
            if (y <= f.pool + 0.2f) break;
        }
        if (f.path.size() < 2) continue;
        // malla en espacio local (origen en el primer punto)
        const vec3 o = f.path[0];
        const vec3 side = vec3(-f.dir.y, 0.0f, f.dir.x);
        const float drop = std::max(1.0f, o.y - f.path.back().y);
        MeshBuilder b;
        b.flat(false);
        const int cols = 5;
        for (int layer = 0; layer < 2; ++layer) {
            const float off = layer == 0 ? -0.35f : 0.15f;
            for (size_t i = 0; i + 1 < f.path.size(); ++i) {
                const vec3 a = f.path[i] - o, c = f.path[i + 1] - o;
                const float ta = (o.y - f.path[i].y) / drop, tc = (o.y - f.path[i + 1].y) / drop;
                const float wa = f.width * (0.5f + 0.1f * ta), wc = f.width * (0.5f + 0.1f * tc);
                for (int k = 0; k < cols; ++k) {
                    const float u0 = float(k) / cols * 2.0f - 1.0f, u1 = float(k + 1) / cols * 2.0f - 1.0f;
                    // franjas: columnas alternas algo mas claras y con distinto "viento" (temblor)
                    const float stripe = (k + layer) % 2 == 0 ? 1.0f : 0.86f;
                    const vec3 nrm = glm::normalize(vec3(f.dir.x, 0.25f, f.dir.y));
                    const vec3 fwd = vec3(f.dir.x, 0.0f, f.dir.y) * off;
                    const vec3 p[4] = {a + side * (u0 * wa) + fwd, a + side * (u1 * wa) + fwd, c + side * (u1 * wc) + fwd, c + side * (u0 * wc) + fwd};
                    auto colAt = [&](float t, float u) {
                        const float foam = 1.0f - 0.25f * std::abs(u);
                        vec3 col = glm::mix(srgb(0.93f, 0.96f, 0.98f), srgb(0.72f, 0.84f, 0.88f), t * 0.6f) * stripe * foam;
                        if (layer == 0) col *= 0.75f;
                        return vec4(col, 0.25f + 0.35f * t);
                    };
                    const vec3 n3[3] = {nrm, nrm, nrm};
                    const vec3 t0[3] = {p[0], p[1], p[2]};
                    const vec4 c0[3] = {colAt(ta, u0), colAt(ta, u1), colAt(tc, u1)};
                    b.triangleEx(t0, n3, c0, true);
                    const vec3 t1[3] = {p[0], p[2], p[3]};
                    const vec4 c1[3] = {colAt(ta, u0), colAt(tc, u1), colAt(tc, u0)};
                    b.triangleEx(t1, n3, c1, true);
                }
            }
        }
        f.mesh = r.registerMesh(b.build(), "waterfall");
        HZ_INFO("Cascada en (%.0f, %.0f): %.0f m de caida, %zu tramos", o.x, o.z, drop, f.path.size());
    }
}

// =====================================================================================
// Vegetacion de los parajes
// =====================================================================================
void registerLandmarkFoliage(FoliageSystem& nearSys, const JapanMeshes& m, const FloraMeshes& f, const LandmarkMeshes& lm,
                             const JapanLandmarks& layout, const std::vector<ClearZone>* zones) {
    std::shared_ptr<const LandmarkSet> set = layout.set;
    auto clear = [zones](const FoliageSample& s, float margin) {
        if (!zones) return true;
        for (const ClearZone& z : *zones) {
            double dx = s.position.x - z.center.x, dz = s.position.z - z.center.z;
            if (dx * dx + dz * dz < double((z.radius + margin) * (z.radius + margin))) return false;
        }
        return true;
    };
    auto zoneOf = [set](const FoliageSample& s) { return set->zone(s.position.x, s.position.z); };
    auto green = [](const FoliageSample& s) { return std::max(0.0f, 1.0f - s.material.rock - s.material.snow - s.material.sand); };

    // ---------------- Shibazakura: franjas de magenta, rosa, lila y blanco ----------------
    {
        FoliageLayer L;
        L.name = "shibazakura";
        L.lod0 = lm.phlox;
        L.lod1 = lm.phloxLod;
        L.lodDistance = 70.0f;
        L.maxDistance = 420.0f;
        L.spacing = 1.5f;
        L.clumpScale = 1.0f / 30.0f;
        L.scaleRange = {1.0f, 1.5f};
        L.maxLean = 0.04f;
        L.sink = 0.06f;
        L.castShadows = false;
        L.wind = 0.0f;
        L.roughness = 0.9f;
        L.rule = [=](const FoliageSample& s) {
            if (s.slope > 0.3f || zoneOf(s) != kLmPhlox || !clear(s, 0.5f)) return 0.0f;
            return 0.97f;
        };
        L.tintFn = [](const FoliageSample& s, float t) {
            // franjas curvas plantadas en paralelo (como en los campos de Motosu)
            const double u = s.position.x * 0.66 + s.position.z * 0.75, w = -s.position.x * 0.75 + s.position.z * 0.66;
            const double band = (u + 7.0 * std::sin(w / 23.0)) / 10.0;
            const int k = int(std::floor(band)) & 3;
            const vec3 pal[4] = {srgb(0.93f, 0.22f, 0.58f), srgb(1.0f, 0.62f, 0.80f), srgb(0.72f, 0.56f, 0.94f), srgb(0.97f, 0.90f, 0.96f)};
            return pal[k] * (0.9f + 0.15f * t);
        };
        nearSys.addLayer(L);
    }

    // ---------------- Momiji del Kawaguchiko (y algunos en la garganta) ----------------
    {
        FoliageLayer L;
        L.name = "momiji";
        L.lod0 = m.maple;
        L.lod1 = m.mapleLod;
        L.lodDistance = 170.0f;
        L.maxDistance = 700.0f;
        L.spacing = 7.0f;
        L.clumpScale = 1.0f / 80.0f;
        L.scaleRange = {1.1f, 1.7f};
        L.maxLean = 0.08f;
        L.wind = 0.7f;
        L.collider = {FoliageCollider::Shape::Capsule, 0.25f, 1.2f, vec3(0.0f), 1.3f};
        L.rule = [=](const FoliageSample& s) {
            if (s.slope > 0.5f || s.material.rock > 0.5f || !clear(s, 2.0f)) return 0.0f;
            const int z = zoneOf(s);
            if (z == kLmMomiji) return 0.5f + 0.4f * s.clump;
            if (z == kLmGorge) return 0.12f;
            return 0.0f;
        };
        L.tintFn = [](const FoliageSample&, float t) {
            // carmesi, bermellon, naranja y algun amarillo
            return t < 0.4f ? vec3(1.0f, 0.55f, 0.6f) : t < 0.75f ? vec3(1.0f, 0.85f, 0.75f) : vec3(1.0f, 1.3f, 0.6f);
        };
        nearSys.addLayer(L);
        FoliageLayer G;
        G.name = "hojas caidas";
        G.lod0 = G.lod1 = lm.fallenLeaves;
        G.lodDistance = 1e9f;
        G.maxDistance = 70.0f;
        G.spacing = 1.6f;
        G.clumpScale = 1.0f / 25.0f;
        G.scaleRange = {0.8f, 1.4f};
        G.maxLean = 0.05f;
        G.sink = 0.0f;
        G.castShadows = false;
        G.rule = [=](const FoliageSample& s) { return zoneOf(s) == kLmMomiji && s.slope < 0.35f ? 0.25f + 0.5f * s.clump : 0.0f; };
        G.tintMin = vec3(0.8f, 0.6f, 0.6f);
        G.tintMax = vec3(1.1f, 1.1f, 0.8f);
        nearSys.addLayer(G);
    }

    // ---------------- Takachiho: helechos y sasa en los bordes de la garganta ----------------
    {
        FoliageLayer L;
        L.name = "helecho garganta";
        L.lod0 = L.lod1 = f.fern;
        L.lodDistance = 1e9f;
        L.maxDistance = 110.0f;
        L.spacing = 1.8f;
        L.clumpScale = 1.0f / 40.0f;
        L.scaleRange = {0.9f, 1.6f};
        L.maxLean = 0.2f;
        L.sink = 0.05f;
        L.wind = 1.0f;
        L.castShadows = false;
        L.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmGorge || s.slope > 0.7f) return 0.0f;
            return 0.35f + 0.4f * s.clump;
        };
        nearSys.addLayer(L);
    }

    // ---------------- Nachi: cerezos alrededor de la pagoda ----------------
    {
        FoliageLayer L;
        L.name = "sakura nachi";
        L.lod0 = m.sakura;
        L.lod1 = m.sakuraLod;
        L.lodDistance = 160.0f;
        L.maxDistance = 800.0f;
        L.spacing = 9.0f;
        L.clumpScale = 1.0f / 70.0f;
        L.scaleRange = {0.95f, 1.4f};
        L.maxLean = 0.06f;
        L.wind = 0.7f;
        L.tintMin = {0.9f, 0.85f, 0.95f};
        L.collider = {FoliageCollider::Shape::Capsule, 0.28f, 1.2f, vec3(0.0f), 1.4f};
        L.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmNachi || s.slope > 0.45f || !clear(s, 3.0f)) return 0.0f;
            return 0.12f + 0.45f * smoothstep(0.45f, 0.8f, s.clump);
        };
        nearSys.addLayer(L);
    }

    // ---------------- Daisekirin: pinaculos, cicas y taro gigante ----------------
    const vec2 K = layout.karstCenter;
    const std::vector<vec2> walk = layout.walkway;
    auto nearWalk = [walk](const FoliageSample& s, float r) {
        const vec2 p(float(s.position.x), float(s.position.z));
        for (size_t i = 0; i < walk.size(); ++i) {
            const vec2 a = walk[i], b = walk[(i + 1) % walk.size()], ab = b - a;
            const float t = glm::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
            if (glm::length(p - (a + ab * t)) < r) return true;
        }
        return false;
    };
    {
        FoliageLayer L;
        L.name = "torre de caliza";
        L.lod0 = L.lod1 = lm.karstTower;
        L.maxDistance = 1200.0f;
        L.spacing = 11.0f;
        L.clumpScale = 1.0f / 45.0f;
        L.scaleRange = {0.8f, 2.0f};
        L.maxLean = 0.12f;
        L.sink = 0.6f;
        L.roughness = 0.8f;
        L.tintMin = vec3(0.82f);
        L.collider = {FoliageCollider::Shape::Capsule, 1.8f, 2.5f, vec3(0.0f), 2.5f};
        L.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmKarst || nearWalk(s, 6.0f)) return 0.0f;
            return 0.25f + 0.6f * smoothstep(0.35f, 0.7f, s.clump);
        };
        nearSys.addLayer(L);
        FoliageLayer S = L;
        S.name = "aguja de caliza";
        S.lod0 = S.lod1 = lm.karstSpire;
        S.maxDistance = 400.0f;
        S.spacing = 5.0f;
        S.scaleRange = {0.7f, 1.6f};
        S.collider = {FoliageCollider::Shape::Capsule, 0.7f, 0.8f, vec3(0.0f), 1.0f};
        S.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmKarst || nearWalk(s, 3.0f)) return 0.0f;
            return 0.18f + 0.3f * s.clump;
        };
        nearSys.addLayer(S);
    }
    {
        FoliageLayer L;
        L.name = "cica daisekirin";
        L.lod0 = L.lod1 = f.cycad;
        L.lodDistance = 1e9f;
        L.maxDistance = 260.0f;
        L.spacing = 4.0f;
        L.clumpScale = 1.0f / 30.0f;
        L.scaleRange = {0.8f, 1.6f};
        L.maxLean = 0.12f;
        L.sink = 0.05f;
        L.wind = 0.6f;
        L.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmKarst || nearWalk(s, 2.2f) || s.slope > 0.5f) return 0.0f;
            return 0.22f + 0.3f * (1.0f - s.clump);
        };
        nearSys.addLayer(L);
        FoliageLayer T = L;
        T.name = "taro gigante";
        T.lod0 = T.lod1 = lm.taro;
        T.maxDistance = 200.0f;
        T.spacing = 3.0f;
        T.scaleRange = {0.9f, 1.5f};
        T.castShadows = true;
        T.wind = 0.9f;
        T.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmKarst || nearWalk(s, 1.8f) || s.slope > 0.5f) return 0.0f;
            return 0.12f + 0.4f * smoothstep(0.5f, 0.8f, s.clump);
        };
        nearSys.addLayer(T);
    }

    // ---------------- Senjojiki: matorral alpino rojo, naranja y amarillo + pino rastrero ----------------
    {
        FoliageLayer L;
        L.name = "matorral alpino";
        L.lod0 = L.lod1 = lm.scrub;
        L.lodDistance = 1e9f;
        L.maxDistance = 520.0f;
        L.spacing = 2.6f;
        L.clumpScale = 1.0f / 55.0f;
        L.scaleRange = {0.7f, 1.6f};
        L.maxLean = 0.15f;
        L.sink = 0.1f;
        L.wind = 0.3f;
        L.castShadows = false;
        L.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmCirque || s.slope > 0.55f || s.material.snow > 0.3f) return 0.0f;
            // manchas de matorral entre praderas y pedreras (no una alfombra uniforme)
            return (0.06f + 0.75f * smoothstep(0.45f, 0.75f, s.clump)) * std::max(green(s), 0.3f);
        };
        L.tintFn = [](const FoliageSample& s, float t) {
            const float k = std::fmod(float(s.clump) * 3.7f + t * 0.9f, 1.0f);
            const vec3 pal[5] = {srgb(0.78f, 0.16f, 0.10f), srgb(0.92f, 0.45f, 0.12f), srgb(0.95f, 0.78f, 0.22f), srgb(0.62f, 0.10f, 0.12f),
                                 srgb(0.40f, 0.55f, 0.22f)};
            return pal[std::min(4, int(k * 5.0f))];
        };
        nearSys.addLayer(L);
        FoliageLayer P = L;
        P.name = "haimatsu circo";
        P.lod0 = P.lod1 = f.haimatsu;
        P.spacing = 3.4f;
        P.tintFn = nullptr;
        P.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmCirque || s.slope > 0.6f || s.material.snow > 0.3f) return 0.0f;
            return 0.25f * (1.0f - s.clump);
        };
        nearSys.addLayer(P);
    }

    // ---------------- Tottori: pinar negro (kuromatsu) detras de las dunas ----------------
    {
        FoliageLayer L;
        L.name = "pinar tottori";
        L.lod0 = m.pine;
        L.lod1 = m.pineLod;
        L.lodDistance = 170.0f;
        L.maxDistance = 700.0f;
        L.spacing = 6.0f;
        L.clumpScale = 1.0f / 120.0f;
        L.scaleRange = {1.1f, 1.8f};
        L.maxLean = 0.1f;
        L.wind = 0.6f;
        L.tintMin = vec3(0.7f, 0.75f, 0.75f);
        L.tintMax = vec3(0.9f);
        L.collider = {FoliageCollider::Shape::Capsule, 0.3f, 2.5f, vec3(0.0f), 2.6f};
        L.rule = [=](const FoliageSample& s) {
            if (zoneOf(s) != kLmDunes || s.material.sand > 0.1f || s.slope > 0.45f || s.position.y < 1.5) return 0.0f;
            return 0.55f + 0.4f * s.clump;
        };
        nearSys.addLayer(L);
    }
}
} // namespace game
