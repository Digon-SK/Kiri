#include "JapanFlora.h"
#include "MeshHelpers.h"
#include "CosmoTree.h"
#include "ForestTree.h"
#include <initializer_list>

namespace game {

namespace {

// Hoja larga arqueada (palmera, cica, helecho, susuki): tira de quads a doble cara con
// degradado base->punta y viento creciente hacia la punta. Normales casi verticales: se
// ilumina como una mata, no como laminas sueltas.
void frond(MeshBuilder& b, const vec3& base, const vec3& dir, float len, float width, float rise, float droop, int segs,
           const vec3& c0, const vec3& c1, float wind, float taperStart = 0.0f) {
    const vec3 up(0, 1, 0);
    vec3 side = glm::cross(dir, up);
    if (glm::length(side) < 1e-4f) side = vec3(1, 0, 0);
    side = glm::normalize(side);
    auto P = [&](float t) { return base + dir * (len * t) + up * (len * (rise * t - droop * t * t)); };
    // con tarjeta (FrondCard) la forma de la hoja la da la textura: tira de ancho casi constante
    const bool card = b.isCardSurface();
    auto W = [&](float t) {
        if (card) return width * (0.55f + 0.45f * std::min(t / std::max(taperStart, 0.08f), 1.0f));
        return width * (t < taperStart ? t / std::max(taperStart, 1e-3f) : 1.0f) * (1.0f - t * 0.9f);
    };
    auto C = [&](float t) { return vec4(glm::mix(c0, c1, t), wind * t); };
    const vec3 n = glm::normalize(up * 0.8f + glm::cross(side, dir) * 0.2f);
    const vec3 nn[3] = {n, n, n};
    for (int i = 0; i < segs; ++i) {
        float t0 = float(i) / float(segs), t1 = float(i + 1) / float(segs);
        vec3 a = P(t0), c = P(t1);
        vec3 aL = a - side * W(t0), aR = a + side * W(t0), cL = c - side * W(t1), cR = c + side * W(t1);
        const vec3 p0[3] = {aL, aR, cR};
        const vec4 k0[3] = {C(t0), C(t0), C(t1)};
        const vec2 u0[3] = {{0.0f, 1.0f - t0}, {1.0f, 1.0f - t0}, {1.0f, 1.0f - t1}};
        b.triangleEx(p0, nn, k0, true, card ? u0 : nullptr);
        const vec3 p1[3] = {aL, cR, cL};
        const vec4 k1[3] = {C(t0), C(t1), C(t1)};
        const vec2 u1[3] = {{0.0f, 1.0f - t0}, {1.0f, 1.0f - t1}, {0.0f, 1.0f - t1}};
        b.triangleEx(p1, nn, k1, true, card ? u1 : nullptr);
    }
}
} // namespace

FloraMeshes buildFloraMeshes(Renderer& r) {
    FloraMeshes f{};

    // ---------------- Arboles de los bosques de Japon (game/ForestTree.h) ----------------
    // Sobre los fustes de los pinos del mod "Beautiful Nature" del usuario (assets/models/bn_trunks.txt):
    // ramas 3D soldadas al fuste y el follaje de cada especie nativa. Tres variantes por especie
    // (normal, alta y curva de fuste grueso); los gigantes de los bosques densos usan la curva.
    {
        const auto prof = loadTrunkProfiles("assets/models/bn_trunks.txt");
        auto P = [&](const char* n) { auto it = prof.find(n); return it != prof.end() ? it->second : TrunkProfile{}; };
        ForestTree sp[kForestSpecies];
        {  // Ezomatsu (Picea jezoensis): picea de Hokkaido, ramas que caen y aguja oscura
            ForestTree& t = sp[kEzomatsu];
            t.profile = P("sm_fir_scabby"); t.height = 22.0f; t.sides = 7;
            t.branches = 8; t.branchStart = 0.4f; t.branchEnd = 0.9f; t.angleBottom = 105.0f; t.angleTop = 78.0f;
            t.lenBottom = 0.2f; t.lenTop = 0.08f; t.branchCurve = -0.35f;
            t.leafLayer = Tex::BnRwNeedles; t.spraysPerBranch = 7; t.sprayLen = 0.085f; t.sprayDroop = 22.0f;
            t.fillSprays = 48; t.fillStart = 0.34f; t.fillLenBottom = 0.2f; t.fillLenTop = 0.06f;
            t.leafDark = srgb(0.10f, 0.17f, 0.15f); t.leafLight = srgb(0.27f, 0.37f, 0.31f);
            t.bark = srgb(0.32f, 0.26f, 0.22f); t.barkOwn = 0.5f; t.wind = 0.35f;
        }
        {  // Todomatsu (Abies sachalinensis): abeto de Sajalin, ramas tendidas, copa conica cerrada, gris azulado
            ForestTree& t = sp[kTodomatsu];
            t.profile = P("sm_fir_scabt"); t.height = 20.0f; t.girth = 0.9f; t.sides = 7;
            t.branches = 9; t.branchStart = 0.35f; t.branchEnd = 0.92f; t.angleBottom = 90.0f; t.angleTop = 72.0f;
            t.lenBottom = 0.17f; t.lenTop = 0.06f; t.branchCurve = 0.12f;
            t.leafLayer = Tex::BnNeedles; t.spraysPerBranch = 7; t.sprayLen = 0.08f; t.sprayDroop = 10.0f; t.spraySag = 0.12f;
            t.fillSprays = 52; t.fillStart = 0.3f; t.fillLenBottom = 0.16f; t.fillLenTop = 0.05f; t.fillDroop0 = 14.0f; t.fillDroop1 = 30.0f;
            t.leafDark = srgb(0.08f, 0.16f, 0.17f); t.leafLight = srgb(0.23f, 0.36f, 0.36f);
            t.bark = srgb(0.44f, 0.42f, 0.40f); t.barkOwn = 0.3f; t.wind = 0.35f;
        }
        {  // Sugi (Cryptomeria japonica): fuste rojizo recto, copa estrecha de ramas cortas que suben
            ForestTree& t = sp[kSugi];
            t.profile = P("veg_largefurs03"); t.height = 30.0f; t.girth = 0.85f; t.sides = 8;
            t.branches = 9; t.branchStart = 0.36f; t.branchEnd = 0.93f; t.angleBottom = 72.0f; t.angleTop = 48.0f;
            t.lenBottom = 0.13f; t.lenTop = 0.05f; t.branchCurve = 0.3f;
            t.leafLayer = Tex::SugiCard; t.spraysPerBranch = 8; t.sprayLen = 0.06f; t.sprayDroop = -5.0f; t.spraySag = 0.08f;
            t.fillSprays = 60; t.fillStart = 0.3f; t.fillEnd = 0.98f; t.fillLenBottom = 0.14f; t.fillLenTop = 0.045f;
            t.fillDroop0 = 8.0f; t.fillDroop1 = -12.0f;
            t.leafDark = srgb(0.10f, 0.19f, 0.12f); t.leafLight = srgb(0.30f, 0.40f, 0.20f);
            t.bark = srgb(0.44f, 0.25f, 0.18f); t.barkScale = 1.4f; t.barkOwn = 0.45f; t.wind = 0.3f;
        }
        {  // Hinoki (Chamaecyparis obtusa): ramas en abanico, follaje plano de escamas verde vivo
            ForestTree& t = sp[kHinoki];
            t.profile = P("veg_largefurs06"); t.height = 24.0f; t.girth = 0.75f; t.sides = 7;
            t.branches = 8; t.branchStart = 0.38f; t.branchEnd = 0.9f; t.angleBottom = 82.0f; t.angleTop = 60.0f;
            t.lenBottom = 0.16f; t.lenTop = 0.06f; t.branchCurve = 0.15f;
            t.leafLayer = Tex::HinokiCard; t.spraysPerBranch = 7; t.sprayLen = 0.075f; t.sprayWidth = 0.6f; t.sprayDroop = 12.0f;
            t.fillSprays = 48; t.fillStart = 0.33f; t.fillLenBottom = 0.17f; t.fillLenTop = 0.05f; t.fillDroop0 = 18.0f; t.fillDroop1 = 32.0f;
            t.leafDark = srgb(0.09f, 0.18f, 0.10f); t.leafLight = srgb(0.25f, 0.38f, 0.18f);
            t.bark = srgb(0.46f, 0.28f, 0.21f); t.barkScale = 1.4f; t.barkOwn = 0.45f; t.wind = 0.35f;
        }
        {  // Buna (Fagus crenata): haya de Tohoku, fuste gris claro liso que se abre en brazos que suben
            ForestTree& t = sp[kBuna];
            t.profile = P("sm_fir_scabby"); t.height = 22.0f; t.girth = 1.1f; t.trunkEnd = 0.62f; t.sides = 7;
            t.flare = 0.4f; t.flareHeight = 0.07f;
            t.branches = 6; t.branchStart = 0.36f; t.branchEnd = 0.6f; t.angleBottom = 48.0f; t.angleTop = 30.0f;
            t.lenBottom = 0.36f; t.lenTop = 0.28f; t.branchCurve = 0.1f; t.gnarl = 0.3f; t.branchSegs = 5;
            t.conifer = false; t.leafLayer = Tex::CrownCard; t.clustersPerBranch = 5; t.clusterSize = 0.13f;
            t.leafDark = srgb(0.24f, 0.38f, 0.18f); t.leafLight = srgb(0.56f, 0.70f, 0.34f); t.innerAO = 0.4f;
            t.bark = srgb(0.58f, 0.56f, 0.56f); t.barkScale = 1.6f; t.barkOwn = 0.15f; t.wind = 0.5f;
        }
        {  // Mizunara (Quercus crispula): roble de los bosques mixtos del norte, fuste grueso y brazos retorcidos
            ForestTree& t = sp[kMizunara];
            t.profile = P("sm_fir_scabt"); t.height = 20.0f; t.girth = 1.3f; t.trunkEnd = 0.55f; t.sides = 7;
            t.flare = 0.55f; t.flareHeight = 0.08f; t.lean = 0.6f;
            t.branches = 6; t.branchStart = 0.3f; t.branchEnd = 0.53f; t.angleBottom = 62.0f; t.angleTop = 42.0f;
            t.lenBottom = 0.34f; t.lenTop = 0.26f; t.branchCurve = 0.05f; t.gnarl = 0.5f; t.branchSegs = 5;
            t.conifer = false; t.leafLayer = Tex::LeafCard; t.clustersPerBranch = 5; t.clusterSize = 0.12f;
            t.leafDark = srgb(0.16f, 0.27f, 0.11f); t.leafLight = srgb(0.40f, 0.52f, 0.20f); t.innerAO = 0.4f;
            t.bark = srgb(0.33f, 0.30f, 0.26f); t.barkScale = 1.1f; t.barkOwn = 0.5f; t.wind = 0.45f;
        }
        {  // Shii (Castanopsis sieboldii): laurisilva del sur, perennifolia; copa ancha, densa y oscura
            ForestTree& t = sp[kShii];
            t.profile = P("veg_largefurs06"); t.height = 17.0f; t.girth = 1.5f; t.trunkEnd = 0.6f; t.sides = 7;
            t.flare = 0.6f; t.flareHeight = 0.08f; t.lean = 0.8f;
            t.branches = 9; t.branchStart = 0.3f; t.branchEnd = 0.58f; t.angleBottom = 52.0f; t.angleTop = 26.0f;
            t.lenBottom = 0.3f; t.lenTop = 0.24f; t.branchCurve = 0.15f; t.gnarl = 0.35f; t.branchSegs = 5;
            t.conifer = false; t.leafLayer = Tex::CrownCard; t.clustersPerBranch = 7; t.clusterSize = 0.17f;
            t.leafDark = srgb(0.06f, 0.14f, 0.07f); t.leafLight = srgb(0.30f, 0.40f, 0.16f); t.innerAO = 0.35f;
            t.bark = srgb(0.26f, 0.25f, 0.23f); t.barkScale = 1.2f; t.barkOwn = 0.45f; t.wind = 0.35f;
        }
        static const char* kNames[kForestSpecies] = {"ezomatsu", "todomatsu", "sugi", "hinoki", "buna", "mizunara", "shii"};
        for (int s = 0; s < kForestSpecies; ++s)
            for (int v = 0; v < 3; ++v) {
                ForestTree t = sp[s];
                t.seed = 1000u + u32(s) * 17u + u32(v) * 101u;
                if (v == 1) { t.height *= 1.35f; t.girth *= 1.2f; t.bend = 0.03f; t.branches += 1; }  // alto
                if (v == 2) { t.height *= 1.15f; t.girth *= 1.55f; t.bend = 0.1f; t.flare *= 1.3f; }   // curvo, fuste grueso
                MeshBuilder b, l;
                growForest(b, t, 0);
                growForest(l, t, 1);
                const std::string n = std::string(kNames[s]) + "_" + std::to_string(v);
                f.forest[s][v] = r.registerMesh(b.build(), n);
                f.forestLod[s][v] = r.registerMesh(l.build(), n + "_lod");
            }
        for (int v = 0; v < 2; ++v) {  // techo de hojas de los bosques densos
            MeshBuilder b, l;
            growCanopyTile(b, 21.0f, 20.0f, 77u + u32(v), 0, srgb(0.22f, 0.32f, 0.17f));
            growCanopyTile(l, 21.0f, 20.0f, 77u + u32(v), 1, srgb(0.22f, 0.32f, 0.17f));
            f.canopy[v] = r.registerMesh(b.build(), "canopy_" + std::to_string(v));
            f.canopyLod[v] = r.registerMesh(l.build(), "canopy_lod_" + std::to_string(v));
        }
    }
    // ---------------- Abedul blanco (shirakaba): fuste blanco esbelto, ramas finas que cuelgan ----------------
    {
        CTTree t;
        t.seed = 41; t.height = 9.0f; t.radiusBottom = 0.2f; t.radiusTop = 0.04f; t.lean = 0.6f; t.wobble = 0.3f;
        t.flare = 0.25f; t.trunkSides = 6; t.trunkRings = 5;
        t.levels = {{.count = 13, .terminal = true, .start = 0.3f, .end = 1.0f, .angle = 42.0f, .length = 0.38f, .radius = 0.55f,
                     .segments = 3, .gnarl = 0.3f, .upForce = 0.05f},
                    {.count = 3, .terminal = true, .start = 0.2f, .end = 1.0f, .angle = 50.0f, .length = 0.6f, .radius = 0.6f,
                     .segments = 2, .gnarl = 0.2f, .upForce = -0.7f}};
        t.leafCount = 2; t.leafTip = true; t.leafSize = 1.4f; t.leafStart = 0.2f; t.leafAngle = 40.0f; t.leafGravity = 0.3f;
        t.canopyNormals = 0.7f; t.innerAO = 0.45f; t.leafLayer = Tex::CrownCard;
        t.leafDark = srgb(0.38f, 0.52f, 0.24f); t.leafLight = srgb(0.74f, 0.84f, 0.44f);
        t.bark = srgb(0.92f, 0.90f, 0.86f); t.barkScale = 0.9f; t.barkOwn = 0.0f; t.wind = 0.9f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        f.birch = r.registerMesh(b.build(), "birch");
        growCT(l, t, 1);
        f.birchLod = r.registerMesh(l.build(), "birch_lod");
    }
    // ---------------- Monstruo de escarcha (juhyo): abeto cargado de hielo y nieve hasta la base ----------------
    {
        CTTree t;
        t.seed = 29; t.height = 6.5f; t.radiusBottom = 0.22f; t.radiusTop = 0.04f; t.lean = 0.3f; t.wobble = 0.2f; t.trunkSides = 5;
        t.levels = {{.count = 18, .start = 0.25f, .end = 0.97f, .angle = 80.0f, .length = 0.3f,
                     .lengthCurve = {{0.0f, 1.0f}, {1.0f, 0.15f}}, .radius = 0.4f, .segments = 2, .gnarl = 0.3f, .upForce = -0.35f}};
        t.leafCount = 3; t.leafTip = true; t.leafStart = 0.0f; t.leafSize = 1.8f; t.leafAspect = 1.0f;
        t.leafAngle = 30.0f; t.canopyNormals = 0.85f; t.innerAO = 0.55f; t.leafOffset = vec3(0.0f, 0.3f, 0.0f);
        t.leafLayer = Tex::ConiferCard;
        t.leafDark = srgb(0.62f, 0.70f, 0.86f); t.leafLight = srgb(0.98f, 0.98f, 1.0f);
        t.bark = srgb(0.70f, 0.74f, 0.82f); t.wind = 0.0f; t.lodKeep = 0.45f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        // nieve amontonada al pie (la acumulacion que entierra el arbol)
        b.flat(false).surface(Tex::Snow, 2.5f).color(srgb(0.86f, 0.90f, 0.98f), 0.0f).sphere({0.0f, 0.0f, 0.0f}, {1.7f, 0.8f, 1.7f}, 1, 0.3f);
        f.rimeTree = r.registerMesh(b.build(), "rime_tree");
        growCT(l, t, 1);
        l.flat(false).surface(Tex::Snow, 2.5f).color(srgb(0.86f, 0.90f, 0.98f), 0.0f).sphere({0.0f, 0.0f, 0.0f}, {1.7f, 0.8f, 1.7f}, 0, 0.3f);
        f.rimeTreeLod = r.registerMesh(l.build(), "rime_tree_lod");
    }
    // ---------------- Gajumaru (higuera de Bengala): troncos que se enlazan, copa ancha y raices aereas ----------------
    {
        CTTree t;
        t.seed = 61; t.amount = 3; t.spread = 0.5f; t.height = 4.5f; t.radiusBottom = 0.42f; t.radiusTop = 0.22f; t.lean = 0.9f; t.wobble = 0.35f;
        t.flare = 0.6f; t.flareHeight = 0.25f; t.flareLobes = 1.0f; t.trunkSides = 7; t.trunkRings = 4;
        t.levels = {{.count = 3, .terminal = true, .start = 0.6f, .end = 1.0f, .angle = 68.0f, .length = 1.25f, .radius = 0.7f,
                     .segments = 4, .gnarl = 0.3f, .upForce = 0.05f},
                    {.count = 4, .terminal = true, .start = 0.2f, .end = 1.0f, .angle = 50.0f, .length = 0.5f, .radius = 0.6f,
                     .segments = 2, .gnarl = 0.35f, .upForce = 0.2f}};
        t.leafCount = 2; t.leafTip = true; t.leafSize = 2.5f; t.leafAngle = 55.0f; t.canopyNormals = 0.8f; t.innerAO = 0.35f;
        t.leafLayer = Tex::CrownCard; t.aerialRoots = 14;
        t.leafDark = srgb(0.07f, 0.28f, 0.18f); t.leafLight = srgb(0.26f, 0.58f, 0.30f);
        t.bark = srgb(0.46f, 0.40f, 0.36f); t.barkScale = 1.8f; t.barkOwn = 0.3f; t.wind = 0.35f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        f.banyan = r.registerMesh(b.build(), "banyan");
        growCT(l, t, 1);
        f.banyanLod = r.registerMesh(l.build(), "banyan_lod");
    }
    // ---------------- Palmera (fenix): tronco anillado que se curva, corona de frondas plumosas arqueadas
    // y faldon de hojas secas colgando bajo la corona ----------------
    {
        auto palm = [&](MeshBuilder& b, int lod) {
            const vec3 trunk = srgb(0.50f, 0.42f, 0.34f), ring = srgb(0.34f, 0.28f, 0.23f);
            // tronco: curva suave (cuadratica) con anillos de color alterno
            const vec3 p0(0, -0.3f, 0), p1(1.0f, 4.5f, 0.3f), p2(0.4f, 9.0f, 0.1f);
            auto P = [&](float u) { return (1 - u) * (1 - u) * p0 + 2 * (1 - u) * u * p1 + u * u * p2; };
            b.surface(Tex::Bark, 0.6f, 0.35f);
            const int segs = lod == 0 ? 14 : 5;
            for (int i = 0; i < segs; ++i) {
                const float u0 = float(i) / float(segs), u1 = float(i + 1) / float(segs);
                const float r0 = 0.30f + 0.12f * std::max(0.0f, 1.0f - u0 * 6.0f), r1 = 0.30f + 0.12f * std::max(0.0f, 1.0f - u1 * 6.0f);
                b.color((i & 1) ? ring : trunk, 0.1f * u1);
                limb(b, P(u0), P(u1), r0 * (1.0f - 0.25f * u0), r1 * (1.0f - 0.25f * u1), lod == 0 ? 7 : 5);
            }
            const vec3 top = P(1.0f);
            b.color(srgb(0.30f, 0.24f, 0.18f), 0.15f).cylinder(top.y - 0.6f, top.y + 0.3f, 0.36f, 0.22f, lod == 0 ? 7 : 5, false);
            b.cardSurface(Tex::FrondCard);
            // corona: frondas en espiral (filotaxis), las jovenes de pie y las viejas caidas
            const int n = lod == 0 ? 22 : 10;
            for (int i = 0; i < n; ++i) {
                const float u = float(i) / float(n - 1);  // 0 joven (arriba) .. 1 vieja (abajo)
                const float a = float(i) * 2.39996f;
                const vec3 d(std::cos(a), 0.0f, std::sin(a));
                const float len = 3.4f + 0.9f * std::sin(3.14159f * u) + hashf(u32(i) + 9) * 0.5f;
                const float rise = glm::mix(0.95f, 0.15f, u), droop = glm::mix(0.55f, 0.95f, u);
                const vec3 c0 = glm::mix(srgb(0.30f, 0.50f, 0.22f), srgb(0.20f, 0.38f, 0.18f), u);
                const vec3 c1 = glm::mix(srgb(0.55f, 0.72f, 0.32f), srgb(0.44f, 0.58f, 0.26f), u);
                // perfil en V: dos tiras inclinadas a cada lado del raquis (los foliolos cuelgan)
                const vec3 base = top + vec3(0.0f, 0.15f - 0.35f * u, 0.0f);
                frond(b, base, d, len, 0.75f, rise, droop, lod == 0 ? 5 : 3, c0, c1, 1.0f, 0.12f);
                if (lod == 0) {
                    const vec3 dd = glm::normalize(d + vec3(0.0f, -0.06f, 0.0f));
                    frond(b, base - vec3(0, 0.08f, 0), dd, len * 0.97f, 0.55f, rise - 0.12f, droop, 4, c0 * 0.8f, c1 * 0.85f, 1.0f, 0.12f);
                }
            }
            // faldon: hojas secas colgando pegadas al tronco
            const int nd = lod == 0 ? 10 : 5;
            for (int i = 0; i < nd; ++i) {
                const float a = float(i) * 2.39996f + 0.7f;
                const vec3 d(std::cos(a), 0.0f, std::sin(a));
                const vec3 base = top + vec3(0.0f, -0.5f - 0.25f * hashf(u32(i) + 4), 0.0f);
                frond(b, base, glm::normalize(d * 0.35f + vec3(0, -1, 0)), 2.4f + hashf(u32(i) + 2) * 0.6f, 0.35f, 0.1f, 0.0f, 2,
                      srgb(0.42f, 0.34f, 0.20f), srgb(0.70f, 0.60f, 0.36f), 0.3f, 0.1f);
            }
        };
        MeshBuilder b, l;
        palm(b, 0);
        f.palm = r.registerMesh(b.build(), "palm");
        palm(l, 1);
        f.palmLod = r.registerMesh(l.build(), "palm_lod");
    }
    // ---------------- Manglar: zancos de raices en arco que salen del tronco y copa oliva ----------------
    {
        CTTree t;
        t.seed = 71; t.height = 4.0f; t.radiusBottom = 0.16f; t.radiusTop = 0.07f; t.lean = 0.4f; t.wobble = 0.2f; t.trunkSides = 6;
        t.hasRoots = true;
        t.roots = {.count = 9, .start = 0.22f, .end = 0.42f, .angle = 65.0f, .length = 0.75f, .radius = 0.55f, .segments = 4, .gnarl = 0.25f,
                   .upForce = -1.7f};
        t.levels = {{.count = 6, .terminal = true, .start = 0.55f, .end = 1.0f, .angle = 55.0f, .length = 0.7f, .radius = 0.65f,
                     .segments = 3, .gnarl = 0.3f, .upForce = 0.2f},
                    {.count = 3, .terminal = true, .start = 0.25f, .end = 1.0f, .angle = 45.0f, .length = 0.5f, .radius = 0.6f,
                     .segments = 2, .gnarl = 0.3f, .upForce = 0.15f}};
        t.leafCount = 2; t.leafTip = true; t.leafSize = 1.5f; t.leafAngle = 55.0f; t.canopyNormals = 0.75f; t.innerAO = 0.4f;
        t.leafLayer = Tex::CrownCard;
        t.leafDark = srgb(0.15f, 0.30f, 0.19f); t.leafLight = srgb(0.40f, 0.58f, 0.31f);
        t.bark = srgb(0.36f, 0.30f, 0.26f); t.barkScale = 1.0f; t.barkOwn = 0.3f; t.wind = 0.4f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        f.mangrove = r.registerMesh(b.build(), "mangrove");
        growCT(l, t, 1);
        f.mangroveLod = r.registerMesh(l.build(), "mangrove_lod");
    }
    // ---------------- GIGANTE: cedro milenario (Yakushima / Kumano), ~45 m: tronco enorme con lobulos,
    // contrafuertes que se agarran a la roca, ramas gruesas retorcidas y copa en nubes ----------------
    {
        CTTree t;
        t.seed = 81; t.height = 24.0f; t.radiusBottom = 3.0f; t.radiusTop = 0.9f; t.lean = 1.6f; t.wobble = 1.2f;
        t.flare = 1.1f; t.flareHeight = 0.22f; t.flareLobes = 1.0f; t.trunkSides = 11; t.trunkRings = 6; t.sinkDepth = 1.5f;
        t.hasRoots = true;
        t.roots = {.count = 8, .start = 0.0f, .end = 0.06f, .angle = 85.0f, .length = 0.32f, .radius = 0.55f, .segments = 4, .gnarl = 0.8f,
                   .upForce = -0.9f};
        t.levels = {{.count = 8, .terminal = true, .start = 0.45f, .end = 1.0f, .angle = 62.0f, .length = 0.5f, .radius = 0.5f,
                     .segments = 4, .gnarl = 0.5f, .upForce = 0.35f},
                    {.count = 4, .terminal = true, .start = 0.2f, .end = 1.0f, .angle = 50.0f, .length = 0.5f, .radius = 0.55f,
                     .segments = 2, .gnarl = 0.5f, .upForce = 0.3f}};
        t.leafCount = 3; t.leafTip = true; t.leafSize = 6.5f; t.leafAngle = 45.0f; t.canopyNormals = 0.6f; t.innerAO = 0.45f;
        t.leafLayer = Tex::NeedleCard; t.leafAspect = 0.9f;
        t.leafDark = srgb(0.08f, 0.26f, 0.21f); t.leafLight = srgb(0.25f, 0.52f, 0.34f);
        t.bark = srgb(0.40f, 0.27f, 0.22f); t.barkScale = 3.0f; t.barkOwn = 0.35f; t.wind = 0.2f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        // musgo en la base, entre los contrafuertes
        b.flat(false).surface(Tex::Moss, 2.0f);
        for (int i = 0; i < 9; ++i) {
            float a = float(i) * 0.698f + 0.3f, rr = 2.8f + hashf(u32(i) + 40) * 2.5f;
            b.color(srgb(0.32f, 0.56f, 0.26f), 0.0f).sphere(vec3(std::cos(a) * rr, 0.3f + hashf(u32(i) + 50) * 1.0f, std::sin(a) * rr), vec3(1.3f, 0.6f, 1.3f), 1, 0.35f);
        }
        f.ancientCedar = r.registerMesh(b.build(), "ancient_cedar");
        t.trunkSides = 8;
        growCT(l, t, 1);
        f.ancientCedarLod = r.registerMesh(l.build(), "ancient_cedar_lod");
    }
    // ---------------- GIGANTE: alcanforero (kusunoki) del santuario, copa de 40 m ----------------
    {
        CTTree t;
        t.seed = 91; t.height = 4.5f; t.radiusBottom = 2.0f; t.radiusTop = 1.0f; t.lean = 0.5f; t.wobble = 0.4f;
        t.flare = 0.8f; t.flareHeight = 0.5f; t.flareLobes = 0.8f; t.trunkSides = 10; t.trunkRings = 3; t.sinkDepth = 1.0f;
        t.levels = {{.count = 7, .terminal = true, .start = 0.55f, .end = 1.0f, .angle = 62.0f, .length = 2.4f, .radius = 0.6f,
                     .segments = 5, .gnarl = 0.35f, .upForce = 0.15f},
                    {.count = 4, .terminal = true, .start = 0.25f, .end = 1.0f, .angle = 50.0f, .length = 0.45f, .radius = 0.55f,
                     .segments = 2, .gnarl = 0.4f, .upForce = 0.25f}};
        t.leafCount = 2; t.leafTip = true; t.leafSize = 4.6f; t.leafAngle = 55.0f; t.canopyNormals = 0.8f; t.innerAO = 0.35f;
        t.leafLayer = Tex::CrownCard;
        t.leafDark = srgb(0.13f, 0.33f, 0.17f); t.leafLight = srgb(0.44f, 0.68f, 0.31f);
        t.bark = srgb(0.30f, 0.24f, 0.22f); t.barkScale = 2.5f; t.barkOwn = 0.35f; t.wind = 0.25f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        f.camphor = r.registerMesh(b.build(), "camphor");
        growCT(l, t, 1);
        f.camphorLod = r.registerMesh(l.build(), "camphor_lod");
    }
    // ---------------- Arbustos y matas ----------------
    {  // haimatsu: pino rastrero alpino (tallos tendidos que se ahorquillan, penachos de aguja)
        CTTree t;
        t.seed = 101; t.amount = 4; t.spread = 3.0f; t.height = 0.7f; t.radiusBottom = 0.06f; t.radiusTop = 0.03f; t.lean = 1.1f;
        t.wobble = 0.15f; t.trunkSides = 4; t.trunkRings = 2; t.sinkDepth = 0.1f;
        t.levels = {{.count = 3, .terminal = true, .start = 0.3f, .end = 1.0f, .angle = 55.0f, .length = 0.9f, .radius = 0.7f,
                     .segments = 2, .gnarl = 0.4f, .upForce = 0.0f}};
        t.leafCount = 2; t.leafTip = true; t.leafSize = 0.8f; t.leafAngle = 35.0f; t.canopyNormals = 0.7f; t.innerAO = 0.45f;
        t.leafLayer = Tex::NeedleCard;
        t.leafDark = srgb(0.10f, 0.24f, 0.20f); t.leafLight = srgb(0.24f, 0.42f, 0.31f);
        t.bark = srgb(0.20f, 0.17f, 0.16f); t.wind = 0.2f;
        MeshBuilder b;
        growCT(b, t, 0);
        f.haimatsu = r.registerMesh(b.build(), "haimatsu");
    }
    {  // cica (sotetsu): tronco escamoso y corona de hojas rigidas
        MeshBuilder b;
        b.surface(Tex::Bark, 0.7f, 0.2f).color(srgb(0.36f, 0.30f, 0.24f)).jitter(0.06f, 5).cylinder(-0.2f, 1.3f, 0.42f, 0.34f, 7, true);
        b.jitter(0.0f).cardSurface(Tex::FrondCard);
        for (int i = 0; i < 12; ++i) {
            float a = float(i) * 0.524f + hashf(u32(i) + 30) * 0.2f;
            frond(b, {0, 1.3f, 0}, vec3(std::cos(a), 0, std::sin(a)), 1.6f, 0.36f, 0.9f, 0.75f, 4, srgb(0.16f, 0.36f, 0.18f), srgb(0.34f, 0.56f, 0.24f), 0.6f, 0.1f);
        }
        f.cycad = r.registerMesh(b.build(), "cycad");
    }
    {  // hibisco: mata de varios tallos con ramilletes y flores rojas
        CTTree t;
        t.seed = 111; t.amount = 3; t.spread = 2.0f; t.height = 1.0f; t.radiusBottom = 0.05f; t.radiusTop = 0.025f; t.lean = 0.45f;
        t.wobble = 0.1f; t.trunkSides = 4; t.trunkRings = 2; t.sinkDepth = 0.1f;
        t.levels = {{.count = 3, .terminal = true, .start = 0.3f, .end = 1.0f, .angle = 45.0f, .length = 0.7f, .radius = 0.7f,
                     .segments = 2, .gnarl = 0.3f, .upForce = 0.2f}};
        t.leafCount = 3; t.leafTip = true; t.leafSize = 0.8f; t.leafAngle = 55.0f; t.canopyNormals = 0.8f; t.innerAO = 0.4f;
        t.leafLayer = Tex::CrownCard;
        t.leafDark = srgb(0.09f, 0.28f, 0.15f); t.leafLight = srgb(0.26f, 0.52f, 0.23f);
        t.bark = srgb(0.30f, 0.24f, 0.20f); t.wind = 0.4f;
        MeshBuilder b;
        growCT(b, t, 0);
        b.flat(false).color(srgb(0.95f, 0.20f, 0.28f), 0.4f);
        for (int i = 0; i < 8; ++i) {
            float a = float(i) * 0.785f + hashf(u32(i)) * 0.5f, y = 0.9f + hashf(u32(i) + 3) * 0.7f;
            b.sphere(vec3(std::cos(a) * 0.7f, y, std::sin(a) * 0.7f), vec3(0.13f, 0.08f, 0.13f), 0, 0.0f);
        }
        f.hibiscus = r.registerMesh(b.build(), "hibiscus");
    }
    {  // susuki (eulalia): mata alta con penachos plateados que se mecen
        MeshBuilder b;
        b.color(srgb(0.62f, 0.62f, 0.42f), 1.0f);
        crossCards(b, vec3(0.0f), 0.75f, 1.6f, 3, Tex::GrassCard, 0.25f, 0.3f, 0.7f);
        for (int i = 0; i < 5; ++i) {
            float a = float(i) * 1.256f + 0.4f;
            vec3 top(std::cos(a) * 0.35f, 1.7f + hashf(u32(i) + 70) * 0.4f, std::sin(a) * 0.35f);
            b.color(srgb(0.62f, 0.58f, 0.40f), 0.6f);
            limb(b, {0, 0, 0}, top, 0.015f, 0.01f, 3);
            frond(b, top, glm::normalize(vec3(std::cos(a), 0.2f, std::sin(a))), 0.6f, 0.09f, -0.2f, 0.6f, 2,
                  srgb(0.86f, 0.80f, 0.62f), srgb(0.98f, 0.94f, 0.84f), 1.4f, 0.3f);
        }
        f.susuki = r.registerMesh(b.build(), "susuki");
    }
    {  // carrizo (ashi): hojas rectas y espigas pardas
        MeshBuilder b;
        b.color(srgb(0.50f, 0.58f, 0.38f), 1.0f);
        crossCards(b, vec3(0.0f), 0.6f, 2.2f, 3, Tex::GrassCard, 0.2f, 0.9f, 0.7f);
        b.color(srgb(0.46f, 0.34f, 0.26f), 0.8f);
        for (int i = 0; i < 3; ++i) {
            float a = float(i) * 2.09f;
            vec3 top(std::cos(a) * 0.2f, 2.3f, std::sin(a) * 0.2f);
            limb(b, {0, 0, 0}, top, 0.015f, 0.012f, 3);
            b.flat(false).sphere(top + vec3(0, 0.2f, 0), {0.07f, 0.26f, 0.07f}, 0, 0.0f);
            b.flat(true);
        }
        f.reed = r.registerMesh(b.build(), "reed");
    }
    {  // helecho: frondas anchas arqueadas
        MeshBuilder b;
        for (int i = 0; i < 7; ++i) {
            float a = float(i) * 0.898f + hashf(u32(i) + 90) * 0.3f;
            if (i == 0) b.cardSurface(Tex::FrondCard);
            frond(b, {0, 0.05f, 0}, vec3(std::cos(a), 0, std::sin(a)), 1.1f, 0.4f, 1.1f, 1.15f, 4, srgb(0.14f, 0.34f, 0.18f), srgb(0.40f, 0.64f, 0.28f), 0.7f, 0.2f);
        }
        f.fern = r.registerMesh(b.build(), "fern");
    }
    {  // sasa (bambu enano): mata de hojas lanceoladas (tarjetas cruzadas)
        MeshBuilder b;
        b.color(srgb(0.36f, 0.50f, 0.26f), 1.0f);
        crossCards(b, vec3(0.0f), 0.5f, 1.0f, 3, Tex::BambooCard, 0.2f, 0.2f, 0.6f);
        f.sasa = r.registerMesh(b.build(), "sasa");
    }
    {  // mata de flores (colinas de Furano): tallos + capullos claros, tenidos por el mapa
        MeshBuilder b;
        b.color(srgb(0.30f, 0.46f, 0.24f), 0.5f);
        crossCards(b, vec3(0.0f), 0.38f, 0.42f, 2, Tex::LeafCard, 0.0f, 0.4f, 0.6f);
        b.flat(false).color(srgb(0.95f, 0.95f, 0.95f), 0.8f);
        for (int i = 0; i < 9; ++i) {
            float a = float(i) * 0.698f + hashf(u32(i) + 120) * 0.5f, rad = 0.1f + 0.25f * hashf(u32(i) + 130);
            b.sphere(vec3(std::cos(a) * rad, 0.38f + hashf(u32(i) + 140) * 0.22f, std::sin(a) * rad), {0.06f, 0.11f, 0.06f}, 0, 0.0f);
        }
        f.flowerClump = r.registerMesh(b.build(), "flower_clump");
    }
    {  // pinaculo de caliza (karst de Akiyoshidai)
        MeshBuilder b;
        b.surface(Tex::Limestone, 1.6f, 0.4f).color(srgb(0.84f, 0.84f, 0.80f)).jitter(0.12f, 41);
        b.cylinder(-0.4f, 2.6f, 0.75f, 0.12f, 5, false);
        b.pushTRS({0.8f, 0, 0.3f}, rz(-0.15f)).cylinder(-0.4f, 1.7f, 0.55f, 0.1f, 5, false).pop();
        b.pushTRS({-0.6f, 0, -0.5f}, rx(0.12f)).cylinder(-0.4f, 1.2f, 0.5f, 0.12f, 5, false).pop();
        b.jitter(0.0f);
        b.surface(Tex::Grass, 1.5f).color(srgb(0.40f, 0.60f, 0.30f)).flat(false).sphere({0.1f, 0.0f, 0.2f}, {1.3f, 0.25f, 1.1f}, 0, 0.3f);
        f.pinnacle = r.registerMesh(b.build(), "pinnacle");
    }
    // ---------------- SLOD: siluetas de bosque (color por instancia) ----------------
    // Impostores de la epoca: 3 tarjetas verticales cruzadas con la silueta de un arbol entero
    // (textura gris neutra: el color lo pone el tinte de instancia por bioma). 12 triangulos.
    {
        MeshBuilder c;
        c.color(vec3(1.0f), 0.0f);
        crossCards(c, vec3(0.0f), 0.42f, 1.05f, 3, Tex::FarConifer, 0.0f, 0.2f);
        f.farConifer = r.registerMesh(c.build(), "far_conifer");
        MeshBuilder d;
        d.color(vec3(1.0f), 0.0f);
        crossCards(d, vec3(0.0f), 0.6f, 1.05f, 3, Tex::FarBroad, 0.0f, 0.5f);
        f.farBroadleaf = r.registerMesh(d.build(), "far_broadleaf");
        MeshBuilder g;
        g.color(vec3(1.0f), 0.0f);
        crossCards(g, vec3(0.0f), 0.36f, 0.95f, 3, Tex::FarBroad, 0.0f, 0.1f);
        f.farGiant = r.registerMesh(g.build(), "far_giant");
    }
    return f;
}

// ======================================================================================
namespace {
using BL = std::initializer_list<Biome>;
u32 mask(BL l) {
    u32 m = 0;
    for (Biome b : l) m |= 1u << u32(b);
    return m;
}
// Playa: la franja de costa que el shader del terreno pinta de arena (menos de ~3 m sobre el mar).
// Ni arboles ni hierba; los manglares y humedales viven precisamente ahi y quedan fuera.
float beachW(const FoliageSample& s) {
    if (s.biome == Biome::Mangrove || s.biome == Biome::Wetland) return 0.0f;
    return 1.0f - smoothstep(2.6f, 4.6f, float(s.position.y));
}
// Pasto de tarjetas con transparencia (hierba, susuki, carrizo): desactivado de momento.
constexpr bool kGrassCards = false;

float grassW(const FoliageSample& s) {
    return std::max(0.0f, 1.0f - s.material.rock - s.material.snow - s.material.sand) * (1.0f - beachW(s));
}
// Cuanta vegetacion admite cada bioma (multiplica las densidades de cada especie): los bosques
// cerrados casi enteros, los paisajes abiertos (dunas, praderas, volcanes, cumbres) muy aclarados.
float bioTrees(Biome b) {
    switch (b) {
    case Biome::Cedar: case Biome::AncientCedar: case Biome::SeaOfTrees: case Biome::Boreal: case Biome::Beech:
    case Biome::Bamboo: case Biome::Mangrove: case Biome::Subtropical: case Biome::Mixed: case Biome::Laurel: return 0.8f;
    case Biome::Meadow: return 0.15f;  // praderas: arboles sueltos y arboledas
    case Biome::Rime: return 0.7f;
    case Biome::Temperate: case Biome::Autumn: case Biome::Blossom: case Biome::CoastalPine: return 0.6f;
    case Biome::Alpine: case Biome::Wetland: return 0.35f;
    case Biome::Volcanic: case Biome::Karst: case Biome::Susuki: case Biome::Hells: return 0.3f;
    case Biome::Flowers: return 0.25f;
    case Biome::Dunes: return 0.12f;
    default: return 0.6f;
    }
}
// Vegetacion aclarada para que el jugador pueda pasar: los arboles se agrupan en arboledas con
// claros entre ellas (casi nada fuera de las manchas del ruido de agrupacion) y una red de
// senderos (crestas de un ruido) atraviesa los bosques sin troncos ni matas.
constexpr float kTreeDensity = 0.7f;   // multiplica la densidad de todas las especies de arbol
constexpr float kSmallDensity = 0.55f; // matas y sotobosque
const Noise& trailNoise() {
    static const Noise n(0x5E7DA);
    return n;
}
// 1 en el eje de un sendero (unos 5 m de ancho, cada ~150-250 m), 0 fuera
float trailW(const FoliageSample& s) {
    const Noise& n = trailNoise();
    const double x = s.position.x, z = s.position.z;
    const float w = n.simplex(x / 170.0 + 0.37 * n.simplex(x / 600.0, z / 600.0), z / 170.0);
    return 1.0f - smoothstep(0.03f, 0.06f, std::abs(w));
}
float bioSmall(Biome b) {
    switch (b) {  // bajo dosel cerrado hay menos sotobosque que en los claros
    case Biome::Cedar: case Biome::AncientCedar: case Biome::SeaOfTrees: case Biome::Boreal: case Biome::Bamboo: case Biome::Laurel: return 0.6f;
    case Biome::Meadow: return 1.0f;
    case Biome::Dunes: return 0.4f;
    default: return 0.8f;
    }
}
}  // namespace

void registerBiomeFoliage(FoliageSystem& nearSys, FoliageSystem& farSys, const JapanMeshes& m, const FloraMeshes& f,
                          std::shared_ptr<const WorldMap> map, const std::vector<ClearZone>* zones,
                          std::shared_ptr<const LandmarkSet> lm) {
    using B = Biome;
    // Bosque permitido: fuera de las zonas despejadas de los parajes (campo de flores, circo
    // glaciar) y fuera de la arena de las dunas
    auto forest = [lm](const FoliageSample& s) {
        if (s.material.sand > 0.3f || beachW(s) > 0.2f) return false;
        if (!lm) return true;
        const int z = lm->zone(s.position.x, s.position.z);
        return !(z == 1 || z == 6 || z == 8);  // kLmPhlox, kLmCirque, kLmCity (JapanLandmarks.h)
    };
    // las coniferas aguantan la nieve (bosques nevados del norte, monstruos de hielo del Zao, abetos de
    // los Alpes); las frondosas no pasan de la nieve a medias
    auto snowCap = [](const FoliageSample& s) {
        switch (s.biome) {
        case Biome::Boreal: case Biome::Rime: case Biome::Cedar: case Biome::AncientCedar:
        case Biome::SeaOfTrees: case Biome::Alpine: return 0.97f;
        default: return 0.5f;
        }
    };
    auto clear = [zones](const FoliageSample& s, float margin) {
        if (!zones) return true;
        for (const ClearZone& z : *zones) {
            double dx = s.position.x - z.center.x, dz = s.position.z - z.center.z;
            if (dx * dx + dz * dz < double((z.radius + margin) * (z.radius + margin))) return false;
        }
        return true;
    };
    // Densidad por bioma: tabla pequena evaluada en la regla
    using Density = std::vector<std::pair<Biome, float>>;
    auto dens = [](const Density& d, Biome b) {
        for (const auto& [k, v] : d)
            if (k == b) return v;
        return 0.0f;
    };
    auto maskOf = [](const Density& d) {
        u32 r = 0;
        for (const auto& [k, v] : d) r |= 1u << u32(k);
        return r;
    };
    // Arbol estandar: densidad por bioma, agrupado por el ruido de la capa, sin roca ni nieve
    auto treeLayer = [&](const char* name, MeshId lod0, MeshId lod1, float spacing, Density d, vec2 scale, float maxSlope,
                         float clumpLo, float clumpHi, float margin) {
        FoliageLayer L;
        L.name = name;
        L.lod0 = lod0;
        L.lod1 = lod1;
        L.lodDistance = 170.0f;
        L.maxDistance = 600.0f;
        L.spacing = spacing;
        L.clumpScale = 1.0f / 240.0f;
        L.scaleRange = scale;
        L.maxLean = 0.05f;
        L.tintMin = vec3(0.86f);
        L.wind = 0.8f;
        L.biomeMask = maskOf(d);
        L.rule = [=](const FoliageSample& s) {
            if (s.slope > maxSlope || s.material.snow > snowCap(s) || s.material.rock > 0.6f || !clear(s, margin) || !forest(s)) return 0.0f;
            const float k = dens(d, s.biome) * bioTrees(s.biome) * kTreeDensity * (1.0f - trailW(s));
            return k * (0.12f + 0.88f * smoothstep(clumpLo, clumpHi, s.clump)) * (1.0f - s.material.rock * 0.8f);
        };
        return L;
    };

    // ------------------------------- Arboles -------------------------------
    // Arboles de bosque (game/ForestTree.h) en su area: densidad por bioma de cada especie, repartida
    // entre sus tres variantes. En los bosques densos, ademas, gigantes (1,7-2,4 veces) y techo de hojas.
    {
        const Density kDens[kForestSpecies] = {
            // ezomatsu: Hokkaido y coniferas subalpinas (en el bosque mixto, solo al norte: ver northOnly)
            {{B::Boreal, 0.34f}, {B::Rime, 0.04f}, {B::Alpine, 0.05f}, {B::Wetland, 0.03f}, {B::Mixed, 0.1f}},
            {{B::Boreal, 0.26f}, {B::Alpine, 0.05f}, {B::Rime, 0.05f}, {B::Mixed, 0.07f}},                       // todomatsu
            {{B::Cedar, 0.55f}, {B::AncientCedar, 0.35f}, {B::Temperate, 0.02f}, {B::Mixed, 0.015f}},            // sugi: plantaciones
            {{B::Cedar, 0.25f}, {B::SeaOfTrees, 0.45f}, {B::AncientCedar, 0.1f}, {B::Mixed, 0.01f}},             // hinoki: Kiso, Aokigahara
            {{B::Beech, 0.55f}, {B::Autumn, 0.25f}, {B::SeaOfTrees, 0.15f}, {B::Mixed, 0.12f}, {B::Boreal, 0.03f},
             {B::Meadow, 0.004f}},                                                                                // buna: hayedos
            {{B::Mixed, 0.32f}, {B::Boreal, 0.1f}, {B::Beech, 0.12f}, {B::Autumn, 0.15f}, {B::Temperate, 0.06f},
             {B::Meadow, 0.012f}},                                                                                // mizunara: bosque mixto
            {{B::Laurel, 0.6f}, {B::Subtropical, 0.08f}, {B::AncientCedar, 0.12f}, {B::Temperate, 0.03f}, {B::Bamboo, 0.03f}},  // shii
        };
        const Density kGiant[kForestSpecies] = {
            {{B::Boreal, 0.012f}}, {}, {{B::AncientCedar, 0.06f}, {B::Cedar, 0.012f}},
            {{B::SeaOfTrees, 0.05f}, {B::Cedar, 0.008f}}, {{B::Beech, 0.03f}, {B::SeaOfTrees, 0.02f}},
            {{B::Mixed, 0.008f}, {B::Autumn, 0.01f}}, {{B::Laurel, 0.02f}},
        };
        static const char* kNames[kForestSpecies] = {"ezomatsu", "todomatsu", "sugi", "hinoki", "buna", "mizunara", "shii"};
        const float spacing[kForestSpecies] = {7.0f, 7.0f, 8.0f, 8.0f, 10.0f, 10.0f, 11.0f};
        const float radius[kForestSpecies] = {0.45f, 0.4f, 0.6f, 0.5f, 0.5f, 0.6f, 0.7f};
        // piceas y abetos boreales: en el bosque mixto solo en Hokkaido (en Honshu el mixto es de frondosas)
        auto northOnly = [map](FoliageLayer& L) {
            auto base = L.rule;
            L.rule = [base, map](const FoliageSample& s) {
                if (s.biome == Biome::Mixed && map) {
                    double lon, lat;
                    map->toLonLat(s.position.x, s.position.z, lon, lat);
                    if (lat < 41.4) return 0.0f;
                }
                return base(s);
            };
        };
        for (int s = 0; s < kForestSpecies; ++s) {
            auto tint = [s](const FoliageSample& smp, float t) {
                if (smp.biome == Biome::Autumn && s == kBuna)  // amarillos y naranjas del otono de Nikko
                    return t < 0.5f ? glm::mix(vec3(1.0f, 0.82f, 0.30f), vec3(1.0f, 0.62f, 0.25f), t * 2.0f)
                                    : glm::mix(vec3(1.0f, 0.95f, 0.40f), vec3(0.95f, 0.45f, 0.22f), t * 2.0f - 1.0f);
                if (smp.biome == Biome::Autumn && s == kMizunara) return glm::mix(vec3(1.0f, 0.55f, 0.28f), vec3(0.85f, 0.4f, 0.2f), t);
                if (smp.biome == Biome::SeaOfTrees) return glm::mix(vec3(0.55f, 0.65f, 0.6f), vec3(0.7f, 0.8f, 0.75f), t);
                return glm::mix(vec3(0.85f), vec3(1.0f), t);
            };
            for (int v = 0; v < 3; ++v) {
                Density d = kDens[s];
                for (auto& [bio, w] : d) w /= 3.0f;
                const std::string name = std::string(kNames[s]) + (v == 0 ? "" : v == 1 ? " alto" : " curvo");
                FoliageLayer L = treeLayer(name.c_str(), f.forest[s][v], f.forestLod[s][v], spacing[s], d, {0.75f, 1.3f}, 0.5f, 0.32f, 0.7f, 4.0f);
                L.collider = {FoliageCollider::Shape::Capsule, radius[s], 3.5f, vec3(0.0f), 3.8f};
                L.tintFn = tint;
                L.wind = 0.6f;
                if (s == kEzomatsu || s == kTodomatsu) northOnly(L);
                nearSys.addLayer(L);
            }
            if (!kGiant[s].empty()) {  // gigantes de los bosques densos: exagerados para impresionar
                FoliageLayer L = treeLayer((std::string(kNames[s]) + " gigante").c_str(), f.forest[s][2], f.forestLod[s][2], 18.0f, kGiant[s],
                                           {1.7f, 2.4f}, 0.4f, 0.4f, 0.75f, 8.0f);
                L.maxDistance = 900.0f;
                L.lodDistance = 230.0f;
                L.collider = {FoliageCollider::Shape::Capsule, radius[s] * 1.4f, 3.5f, vec3(0.0f), 3.8f};
                L.tintFn = tint;
                L.wind = 0.3f;
                nearSys.addLayer(L);
            }
        }
        // techo de hojas sobre los bosques densos (Aokigahara, Yakushima, hayedos y cedrales cerrados)
        const Density dc = {{B::SeaOfTrees, 0.9f}, {B::AncientCedar, 0.85f}, {B::Beech, 0.3f}, {B::Cedar, 0.3f}, {B::Laurel, 0.3f}};
        for (int v = 0; v < 2; ++v) {
            FoliageLayer L;
            L.name = v ? "techo de hojas 2" : "techo de hojas";
            L.lod0 = f.canopy[v];
            L.lod1 = f.canopyLod[v];
            L.lodDistance = 140.0f;
            L.maxDistance = 420.0f;
            L.spacing = 15.0f;
            L.clumpScale = 1.0f / 300.0f;
            L.scaleRange = {0.85f, 1.25f};
            L.maxLean = 0.04f;
            L.sink = 0.0f;
            L.wind = 0.1f;
            L.tintMin = vec3(0.85f);
            L.biomeMask = maskOf(dc);
            L.rule = [=](const FoliageSample& smp) {
                if (smp.slope > 0.15f || smp.material.snow > 0.5f || smp.material.rock > 0.5f || !clear(smp, 20.0f) || !forest(smp)) return 0.0f;
                // fuera de Aokigahara y los cedros milenarios, solo en el corazon de las arboledas mas densas
                const bool core = smp.biome == Biome::SeaOfTrees || smp.biome == Biome::AncientCedar;
                return 0.5f * dens(dc, smp.biome) * (core ? smoothstep(0.3f, 0.6f, smp.clump) : smoothstep(0.55f, 0.8f, smp.clump));
            };
            nearSys.addLayer(L);
        }
    }
    {
        FoliageLayer L = treeLayer("abedul", f.birch, f.birchLod, 8.0f,
                                   {{B::Boreal, 0.16f}, {B::Flowers, 0.05f}, {B::Wetland, 0.08f}, {B::Beech, 0.04f}, {B::Mixed, 0.09f}, {B::Meadow, 0.012f}},
                                   {0.8f, 1.2f}, 0.4f, 0.5f, 0.8f, 3.0f);
        L.wind = 1.2f;
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = treeLayer("pino costero", m.pine, m.pineLod, 8.0f,
                                   {{B::CoastalPine, 0.55f}, {B::Temperate, 0.02f}, {B::Volcanic, 0.04f}, {B::Susuki, 0.02f}, {B::Dunes, 0.015f},
                                    {B::Karst, 0.02f}, {B::Hells, 0.04f}},
                                   {1.0f, 1.8f}, 0.45f, 0.3f, 0.6f, 4.0f);
        L.collider = {FoliageCollider::Shape::Capsule, 0.3f, 2.5f, vec3(0.0f), 2.6f};
        {  // el pino negro es de costa: tierra adentro, casi nada
            auto base = L.rule;
            L.rule = [base](const FoliageSample& s) { return s.biome == Biome::CoastalPine || s.position.y < 25.0 ? base(s) : base(s) * 0.25f; };
        }
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = treeLayer("sakura", m.sakura, m.sakuraLod, 11.0f, {{B::Blossom, 0.5f}, {B::Temperate, 0.03f}, {B::Bamboo, 0.02f}, {B::Mixed, 0.03f}, {B::Meadow, 0.006f}},
                                   {0.9f, 1.4f}, 0.3f, 0.4f, 0.7f, 3.0f);
        L.tintMin = {0.82f, 0.78f, 0.96f};
        L.tintMax = vec3(1.0f);
        L.collider = {FoliageCollider::Shape::Capsule, 0.28f, 1.2f, vec3(0.0f), 1.4f};
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = treeLayer("arce", m.maple, m.mapleLod, 9.0f, {{B::Autumn, 0.5f}, {B::Beech, 0.05f}, {B::Temperate, 0.03f}, {B::Blossom, 0.02f}, {B::Mixed, 0.025f}},
                                   {1.0f, 1.5f}, 0.4f, 0.35f, 0.7f, 3.0f);
        L.tintMin = {1.0f, 0.3f, 0.4f};
        L.tintMax = vec3(1.0f);
        L.collider = {FoliageCollider::Shape::Capsule, 0.25f, 1.2f, vec3(0.0f), 1.3f};
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = treeLayer("bambu", m.bamboo, m.bambooLod, 5.5f, {{B::Bamboo, 0.85f}, {B::Temperate, 0.04f}, {B::Subtropical, 0.03f}, {B::Laurel, 0.05f}, {B::Mixed, 0.02f}},
                                   {1.0f, 1.6f}, 0.4f, 0.45f, 0.62f, 3.0f);
        L.lodDistance = 70.0f;
        L.maxDistance = 420.0f;
        L.wind = 1.2f;
        L.maxLean = 0.06f;
        L.tintMin = {0.85f, 0.9f, 0.75f};
        L.tintMax = vec3(1.0f);
        L.collider = {FoliageCollider::Shape::Capsule, 0.45f, 3.0f, vec3(0.0f), 3.0f};
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = treeLayer("gajumaru", f.banyan, f.banyanLod, 12.0f, {{B::Subtropical, 0.28f}, {B::Mangrove, 0.05f}, {B::Laurel, 0.015f}}, {0.8f, 1.3f}, 0.4f, 0.4f, 0.7f, 4.0f);
        L.collider = {FoliageCollider::Shape::Capsule, 0.8f, 2.0f, vec3(0.0f), 2.2f};
        L.wind = 0.5f;
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = treeLayer("palmera", f.palm, f.palmLod, 8.0f, {{B::Subtropical, 0.3f}, {B::Mangrove, 0.06f}}, {0.85f, 1.3f}, 0.4f, 0.3f, 0.6f, 3.0f);
        auto base = L.rule;
        L.rule = [base](const FoliageSample& s) { return s.position.y < 40.0 ? base(s) * 1.4f : base(s) * 0.25f; };  // sobre todo en la costa
        L.collider = {FoliageCollider::Shape::Capsule, 0.25f, 3.5f, vec3(0.0f), 3.8f};
        L.maxLean = 0.15f;
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = treeLayer("manglar", f.mangrove, f.mangroveLod, 6.0f, {{B::Mangrove, 0.85f}}, {0.8f, 1.3f}, 0.3f, 0.0f, 0.5f, 2.0f);
        L.lodDistance = 120.0f;
        L.maxDistance = 450.0f;
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = treeLayer("juhyo", f.rimeTree, f.rimeTreeLod, 9.0f, {{B::Rime, 0.7f}, {B::Alpine, 0.04f}}, {0.8f, 1.35f}, 0.5f, 0.2f, 0.6f, 2.0f);
        auto base = L.rule;
        L.rule = [base](const FoliageSample& s) { return s.biome == Biome::Alpine && s.material.snow < 0.3f ? 0.0f : base(s); };
        L.wind = 0.0f;
        L.maxLean = 0.02f;
        L.tintMin = vec3(0.92f, 0.95f, 1.0f);
        L.collider = {FoliageCollider::Shape::Capsule, 1.2f, 1.5f, vec3(0.0f), 2.2f};
        nearSys.addLayer(L);
    }

    // ------------------------------- Matas y suelo -------------------------------
    auto smallLayer = [&](const char* name, MeshId mesh, float spacing, float maxDist, Density d, vec2 scale, float maxSlope, float wind) {
        FoliageLayer L;
        L.name = name;
        L.lod0 = L.lod1 = mesh;
        L.lodDistance = 1e9f;
        L.maxDistance = maxDist;
        L.spacing = spacing;
        L.clumpScale = 1.0f / 60.0f;
        L.scaleRange = scale;
        L.maxLean = 0.12f;
        L.sink = 0.03f;
        L.wind = wind;
        L.castShadows = false;
        L.tintMin = vec3(0.85f);
        L.biomeMask = maskOf(d);
        L.rule = [=](const FoliageSample& s) {
            if (s.slope > maxSlope || grassW(s) < 0.4f || !clear(s, 0.5f)) return 0.0f;
            return dens(d, s.biome) * bioSmall(s.biome) * kSmallDensity * (1.0f - trailW(s)) * (0.2f + 0.8f * s.clump) * grassW(s);
        };
        return L;
    };
    nearSys.addLayer(smallLayer("haimatsu", f.haimatsu, 3.5f, 260.0f, {{B::Alpine, 0.5f}, {B::Rime, 0.15f}, {B::Volcanic, 0.06f}}, {0.7f, 1.6f}, 0.55f, 0.5f));
    {
        FoliageLayer L = smallLayer("cica", f.cycad, 5.0f, 200.0f, {{B::Subtropical, 0.25f}, {B::Mangrove, 0.05f}}, {0.7f, 1.4f}, 0.45f, 0.6f);
        L.castShadows = true;
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = smallLayer("hibisco", f.hibiscus, 4.0f, 160.0f, {{B::Subtropical, 0.18f}}, {0.7f, 1.3f}, 0.4f, 0.6f);
        L.castShadows = true;
        nearSys.addLayer(L);
    }
    {
        FoliageLayer L = smallLayer("susuki", f.susuki, 1.8f, 130.0f,
                                    {{B::Susuki, 0.75f}, {B::Volcanic, 0.1f}, {B::Wetland, 0.12f}, {B::Temperate, 0.015f}, {B::Alpine, 0.05f}, {B::Dunes, 0.02f}, {B::Meadow, 0.12f}},
                                    {0.8f, 1.3f}, 0.5f, 3.0f);
        L.tintMin = vec3(0.88f, 0.85f, 0.8f);
        L.tintMax = vec3(1.0f);
        if (kGrassCards) nearSys.addLayer(L);
    }
    if (kGrassCards) nearSys.addLayer(smallLayer("carrizo", f.reed, 1.8f, 110.0f, {{B::Wetland, 0.6f}, {B::Mangrove, 0.12f}}, {0.8f, 1.3f}, 0.2f, 3.0f));
    nearSys.addLayer(smallLayer("helecho", f.fern, 2.2f, 90.0f,
                             {{B::AncientCedar, 0.65f}, {B::SeaOfTrees, 0.55f}, {B::Cedar, 0.35f}, {B::Beech, 0.12f}, {B::Subtropical, 0.2f}, {B::Laurel, 0.4f}, {B::Mixed, 0.1f}},
                             {0.8f, 1.5f}, 0.55f, 1.0f));
    nearSys.addLayer(smallLayer("sasa", f.sasa, 1.8f, 90.0f, {{B::Beech, 0.5f}, {B::Boreal, 0.45f}, {B::Autumn, 0.2f}, {B::Cedar, 0.08f}, {B::Mixed, 0.3f}},
                             {0.8f, 1.4f}, 0.5f, 1.5f));
    {
        FoliageLayer L = smallLayer("flores", f.flowerClump, 1.1f, 120.0f, {{B::Flowers, 0.95f}, {B::Meadow, 0.1f}}, {0.9f, 1.4f}, 0.4f, 2.0f);
        // el color sale de las franjas pintadas en el mapa (lavanda, amapola, manzanilla...); en
        // las praderas, flores silvestres sueltas (nadeshiko, kikyo, ominaeshi)
        L.tintFn = [map](const FoliageSample& s, float t) {
            if (s.biome == Biome::Meadow)
                return t < 0.33f ? vec3(0.95f, 0.62f, 0.78f) : t < 0.66f ? vec3(0.55f, 0.48f, 0.92f) : vec3(1.0f, 0.88f, 0.35f);
            vec3 c = map ? map->color(s.position.x, s.position.z) : vec3(0.7f, 0.5f, 0.85f);
            return glm::clamp(glm::pow(c, vec3(1.6f)) * (1.15f + 0.2f * t), vec3(0.0f), vec3(1.0f));
        };
        nearSys.addLayer(L);
    }
    {
        FoliageLayer grass;
        grass.name = "hierba";
        grass.lod0 = grass.lod1 = m.grass;
        grass.maxDistance = 75.0f;
        grass.lodDistance = 1e9f;
        grass.spacing = 1.25f;
        grass.clumpScale = 1.0f / 40.0f;
        grass.scaleRange = {0.7f, 1.35f};
        grass.maxLean = 0.15f;
        grass.sink = 0.02f;
        grass.wind = 4.0f;
        grass.castShadows = false;
        const Density d = {{B::Temperate, 0.7f}, {B::Blossom, 0.75f}, {B::Bamboo, 0.4f}, {B::Beech, 0.3f}, {B::Boreal, 0.4f},
                           {B::Autumn, 0.4f}, {B::CoastalPine, 0.5f}, {B::Flowers, 0.25f}, {B::Wetland, 0.7f}, {B::Subtropical, 0.6f},
                           {B::Cedar, 0.2f}, {B::Susuki, 0.5f}, {B::Karst, 0.6f}, {B::Alpine, 0.3f}, {B::AncientCedar, 0.1f}, {B::Mangrove, 0.2f},
                           {B::Meadow, 0.95f}, {B::Mixed, 0.35f}, {B::Laurel, 0.15f}};
        grass.biomeMask = maskOf(d);
        grass.rule = [=](const FoliageSample& s) {
            float g = grassW(s);
            if (g < 0.4f || s.slope > 0.45f) return 0.0f;
            return dens(d, s.biome) * (0.4f + 0.6f * s.clump) * g;
        };
        grass.tintFn = [](const FoliageSample& s, float t) {
            vec3 c(0.85f + 0.15f * t, 0.8f + 0.2f * t, 0.55f + 0.2f * t);
            switch (s.biome) {
            case Biome::Boreal: case Biome::Alpine: return c * vec3(0.85f, 0.95f, 1.15f);   // verde frio
            case Biome::Subtropical: case Biome::Mangrove: return c * vec3(0.9f, 1.05f, 0.7f);  // verde intenso
            case Biome::Susuki: case Biome::Karst: return c * vec3(1.2f, 1.05f, 0.75f);      // pradera seca
            case Biome::Autumn: return c * vec3(1.2f, 0.95f, 0.6f);
            case Biome::Wetland: return c * vec3(1.05f, 1.0f, 0.7f);
            default: return c;
            }
        };
        if (kGrassCards) nearSys.addLayer(grass);
    }
    {
        FoliageLayer flower;
        flower.name = "higanbana";
        flower.lod0 = flower.lod1 = m.flower;
        flower.maxDistance = 60.0f;
        flower.lodDistance = 1e9f;
        flower.spacing = 2.2f;
        flower.clumpScale = 1.0f / 60.0f;
        flower.tintMin = vec3(0.9f);
        flower.wind = 4.0f;
        flower.castShadows = false;
        flower.biomeMask = mask({B::Temperate, B::Blossom, B::Bamboo});
        flower.rule = [=](const FoliageSample& s) {
            if (grassW(s) < 0.5f || s.slope > 0.3f) return 0.0f;
            return smoothstep(0.72f, 0.84f, s.clump) * 0.6f;
        };
        nearSys.addLayer(flower);
    }

    // ------------------------------- Rocas -------------------------------
    {
        FoliageLayer rock;
        rock.name = "roca";
        rock.lod0 = m.rock;
        rock.lod1 = m.rockLod;
        rock.lodDistance = 90.0f;
        rock.maxDistance = 550.0f;
        rock.spacing = 9.0f;
        rock.clumpScale = 1.0f / 90.0f;
        rock.scaleRange = {0.5f, 2.6f};
        rock.maxLean = 0.25f;
        rock.sink = 0.25f;
        rock.roughness = 0.75f;
        rock.collider = {FoliageCollider::Shape::Box, 0.0f, 0.0f, vec3(0.85f, 0.5f, 0.75f), 0.25f};
        rock.rule = [=](const FoliageSample& s) {
            if (s.slope > 0.8f || !clear(s, 2.0f) || trailW(s) > 0.5f) return 0.0f;
            float base = s.material.rock > 0.25f ? 0.16f * s.material.rock + 0.1f * s.clump : 0.01f;
            switch (s.biome) {
            case Biome::Volcanic: case Biome::Hells: return base + 0.2f;
            case Biome::SeaOfTrees: return base + 0.3f;  // lava cubierta de musgo
            case Biome::AncientCedar: return base + 0.12f;
            case Biome::Dunes: case Biome::Wetland: case Biome::Flowers: return 0.0f;
            default: return base;
            }
        };
        rock.tintFn = [](const FoliageSample& s, float t) {
            switch (s.biome) {
            case Biome::Volcanic: return glm::mix(vec3(0.30f, 0.26f, 0.28f), vec3(0.42f, 0.36f, 0.36f), t);  // basalto
            case Biome::Hells: return glm::mix(vec3(0.85f, 0.45f, 0.35f), vec3(0.95f, 0.75f, 0.45f), t);    // oxido y azufre
            case Biome::SeaOfTrees: case Biome::AncientCedar: return glm::mix(vec3(0.45f, 0.70f, 0.40f), vec3(0.6f, 0.8f, 0.5f), t);  // musgo
            case Biome::Alpine: case Biome::Rime: return glm::mix(vec3(0.75f), vec3(0.9f), t);
            default: return glm::mix(vec3(0.8f), vec3(1.0f), t);
            }
        };
        nearSys.addLayer(rock);
    }
    {
        FoliageLayer L;
        L.name = "pinaculo";
        L.lod0 = L.lod1 = f.pinnacle;
        L.maxDistance = 450.0f;
        L.spacing = 6.5f;
        L.clumpScale = 1.0f / 50.0f;
        L.scaleRange = {0.6f, 1.9f};
        L.maxLean = 0.1f;
        L.sink = 0.2f;
        L.biomeMask = mask({B::Karst});
        L.collider = {FoliageCollider::Shape::Capsule, 0.6f, 0.6f, vec3(0.0f), 0.9f};
        L.rule = [=](const FoliageSample& s) {
            return clear(s, 1.0f) ? (0.04f + 0.5f * smoothstep(0.45f, 0.75f, s.clump)) * (1.0f - trailW(s)) : 0.0f;
        };
        nearSys.addLayer(L);
    }

    // Penascos: grandes masas de roca redondeadas (6-16 m) en laderas y al pie de los cortados, como
    // los afloramientos de los paisajes de la epoca. Viven en el sistema lejano: se ven desde lejos.
    {
        FoliageLayer L;
        L.name = "penasco";
        L.lod0 = m.rock;
        L.lod1 = m.rockLod;
        L.lodDistance = 320.0f;
        L.maxDistance = 2600.0f;
        L.spacing = 46.0f;
        L.clumpScale = 1.0f / 600.0f;
        L.scaleRange = {6.0f, 16.0f};
        L.maxLean = 0.3f;
        L.sink = 2.2f;
        L.roughness = 0.8f;
        L.collider = {FoliageCollider::Shape::Box, 0.0f, 0.0f, vec3(0.85f, 0.5f, 0.75f), 0.25f};
        L.rule = [=](const FoliageSample& s) {
            if (!clear(s, 25.0f) || s.slope > 0.85f) return 0.0f;
            switch (s.biome) {
            case Biome::City: case Biome::Dunes: case Biome::Wetland: case Biome::Mangrove: case Biome::Flowers: case Biome::Ocean: return 0.0f;
            default: break;
            }
            // mas en roca y laderas, alguno suelto en la pradera
            return 0.015f + 0.22f * smoothstep(0.15f, 0.5f, s.material.rock + s.slope * 0.6f) * (0.4f + 0.6f * s.clump);
        };
        L.tintFn = [](const FoliageSample& s, float t) {
            switch (s.biome) {
            case Biome::Volcanic: case Biome::Hells: return glm::mix(vec3(0.30f, 0.26f, 0.28f), vec3(0.42f, 0.36f, 0.36f), t);
            case Biome::Karst: return glm::mix(vec3(0.9f), vec3(1.0f), t);
            default: return glm::mix(vec3(0.72f, 0.70f, 0.64f), vec3(0.88f, 0.86f, 0.80f), t);
            }
        };
        farSys.addLayer(L);
    }

    // ====================== Sistema lejano: gigantes + SLOD ======================
    // Gigantes: viven en el sistema de celdas grandes para verse desde kilometros. LOD por
    // instancia (cerca la malla heroica, lejos la simplificada) y colisiones cerca del jugador.
    {
        FoliageLayer L;
        L.name = "cedro milenario";
        L.lod0 = f.ancientCedar;
        L.lod1 = f.ancientCedarLod;
        L.lodDistance = 260.0f;
        L.maxDistance = 4000.0f;
        L.spacing = 30.0f;
        L.clumpScale = 1.0f / 400.0f;
        L.scaleRange = {0.85f, 1.3f};
        L.maxLean = 0.03f;
        L.sink = 1.0f;
        L.wind = 0.15f;
        L.tintMin = vec3(0.88f);
        L.biomeMask = mask({B::AncientCedar, B::Cedar});
        L.collider = {FoliageCollider::Shape::Capsule, 3.0f, 8.0f, vec3(0.0f), 9.0f};
        L.rule = [=](const FoliageSample& s) {
            if (s.slope > 0.4f || s.material.rock > 0.5f || !clear(s, 12.0f) || !forest(s)) return 0.0f;
            return s.biome == Biome::AncientCedar ? 0.3f : 0.006f;
        };
        farSys.addLayer(L);
    }
    {
        FoliageLayer L;
        L.name = "alcanforero gigante";
        L.lod0 = f.camphor;
        L.lod1 = f.camphorLod;
        L.lodDistance = 260.0f;
        L.maxDistance = 3500.0f;
        L.spacing = 48.0f;
        L.scaleRange = {0.85f, 1.2f};
        L.maxLean = 0.0f;
        L.sink = 0.8f;
        L.wind = 0.15f;
        L.tintMin = vec3(0.9f);
        L.biomeMask = mask({B::Temperate, B::Blossom, B::Bamboo, B::Subtropical, B::Laurel});
        L.collider = {FoliageCollider::Shape::Capsule, 3.0f, 3.0f, vec3(0.0f), 4.0f};
        L.rule = [=](const FoliageSample& s) {
            if (s.slope > 0.25f || !clear(s, 20.0f) || !forest(s)) return 0.0f;
            return s.biome == Biome::Subtropical || s.biome == Biome::Laurel ? 0.03f : 0.008f;
        };
        farSys.addLayer(L);
    }
    {
        FoliageLayer L;
        L.name = "gajumaru gigante";
        L.lod0 = f.banyan;
        L.lod1 = f.banyanLod;
        L.lodDistance = 220.0f;
        L.maxDistance = 3000.0f;
        L.spacing = 40.0f;
        L.scaleRange = {2.2f, 3.2f};
        L.maxLean = 0.0f;
        L.sink = 0.6f;
        L.wind = 0.2f;
        L.biomeMask = mask({B::Subtropical});
        L.collider = {FoliageCollider::Shape::Capsule, 0.8f, 2.0f, vec3(0.0f), 2.2f};
        L.rule = [=](const FoliageSample& s) { return s.slope < 0.3f && clear(s, 15.0f) ? 0.06f : 0.0f; };
        farSys.addLayer(L);
    }
    // SLOD: bosques lejanos con siluetas de 20-40 triangulos y color por bioma. Empiezan donde
    // termina la vegetacion detallada (minDistance) y llegan a varios kilometros.
    const float slodStart = 560.0f;
    {
        FoliageLayer L;
        L.name = "slod coniferas";
        L.lod0 = L.lod1 = f.farConifer;
        L.minDistance = slodStart;
        L.maxDistance = 5500.0f;
        L.spacing = 24.0f;
        L.clumpScale = 1.0f / 500.0f;
        L.scaleRange = {17.0f, 25.0f};
        L.maxLean = 0.0f;
        L.sink = 0.5f;
        L.castShadows = false;
        const Density d = {{B::Cedar, 0.75f}, {B::AncientCedar, 0.5f}, {B::Boreal, 0.7f}, {B::SeaOfTrees, 0.6f}, {B::Rime, 0.6f},
                           {B::CoastalPine, 0.4f}, {B::Temperate, 0.03f}, {B::Alpine, 0.08f}, {B::Autumn, 0.05f}, {B::Beech, 0.04f},
                           {B::Mixed, 0.1f}, {B::Laurel, 0.03f}};
        L.biomeMask = maskOf(d);
        L.rule = [=](const FoliageSample& s) {
            if (s.slope > 0.55f || s.material.snow > snowCap(s) || s.material.rock > 0.7f || !forest(s)) return 0.0f;
            return dens(d, s.biome) * bioTrees(s.biome) * kTreeDensity * (0.2f + 0.8f * s.clump);
        };
        L.tintFn = [](const FoliageSample& s, float t) {
            vec3 c;
            switch (s.biome) {
            case Biome::Boreal: c = vec3(0.10f, 0.22f, 0.24f); break;
            case Biome::SeaOfTrees: c = vec3(0.07f, 0.17f, 0.14f); break;
            case Biome::Rime: c = vec3(0.92f, 0.94f, 1.0f); break;
            case Biome::CoastalPine: c = vec3(0.18f, 0.36f, 0.34f); break;
            case Biome::Alpine: c = vec3(0.14f, 0.28f, 0.24f); break;
            default: c = vec3(0.14f, 0.32f, 0.27f); break;  // sugi
            }
            return glm::pow(glm::min(c * (0.9f + 0.2f * t), vec3(1.0f)), vec3(2.2f));  // mallas SLOD en blanco: el tinte es el albedo
        };
        farSys.addLayer(L);
    }
    {
        FoliageLayer L;
        L.name = "slod frondosas";
        L.lod0 = L.lod1 = f.farBroadleaf;
        L.minDistance = slodStart;
        L.maxDistance = 5500.0f;
        L.spacing = 22.0f;
        L.clumpScale = 1.0f / 500.0f;
        L.scaleRange = {13.0f, 19.0f};
        L.maxLean = 0.0f;
        L.sink = 1.0f;
        L.castShadows = false;
        const Density d = {{B::Beech, 0.7f}, {B::Autumn, 0.75f}, {B::Temperate, 0.3f}, {B::Blossom, 0.55f}, {B::Bamboo, 0.8f},
                           {B::Subtropical, 0.6f}, {B::Mangrove, 0.7f}, {B::SeaOfTrees, 0.4f}, {B::Boreal, 0.15f}, {B::Cedar, 0.08f},
                           {B::AncientCedar, 0.3f}, {B::Flowers, 0.04f}, {B::Wetland, 0.04f}, {B::Mixed, 0.7f}, {B::Laurel, 0.8f},
                           {B::Meadow, 0.03f}};
        L.biomeMask = maskOf(d);
        L.rule = [=](const FoliageSample& s) {
            if (s.slope > 0.55f || s.material.snow > snowCap(s) || s.material.rock > 0.7f || !forest(s)) return 0.0f;
            return dens(d, s.biome) * bioTrees(s.biome) * kTreeDensity * (0.2f + 0.8f * s.clump);
        };
        L.tintFn = [](const FoliageSample& s, float t) {
            vec3 c;
            switch (s.biome) {
            case Biome::Autumn: c = t < 0.35f ? vec3(0.62f, 0.14f, 0.12f) : t < 0.7f ? vec3(0.85f, 0.42f, 0.14f) : vec3(0.80f, 0.66f, 0.18f); break;
            case Biome::Blossom: c = t < 0.6f ? vec3(0.92f, 0.58f, 0.74f) : vec3(0.30f, 0.50f, 0.26f); break;
            case Biome::Bamboo: c = vec3(0.36f, 0.58f, 0.36f); break;
            case Biome::Subtropical: case Biome::Mangrove: c = vec3(0.12f, 0.40f, 0.22f); break;
            case Biome::SeaOfTrees: c = vec3(0.10f, 0.22f, 0.16f); break;
            case Biome::Beech: c = vec3(0.36f, 0.54f, 0.24f); break;
            case Biome::Mixed: c = vec3(0.30f, 0.46f, 0.20f); break;
            case Biome::Laurel: c = vec3(0.10f, 0.26f, 0.13f); break;
            default: c = vec3(0.26f, 0.46f, 0.24f); break;
            }
            return glm::pow(glm::min(c * (0.9f + 0.2f * t), vec3(1.0f)), vec3(2.2f));
        };
        farSys.addLayer(L);
    }
}
} // namespace game
