#include "JapanAssets.h"
#include "MeshHelpers.h"
#include "CosmoTree.h"

namespace game {

namespace {
// MatFX del juego. Por capa de textura (todas las mallas que la usan lo heredan) y sueltos para
// piezas concretas (hoja de la katana, laca, metal dorado, estandartes).
void registerGameMatFX(Renderer& r) {
    MatFX f;
    // tejas vidriadas: brillo frio del cielo en los faldones + relieve de las tejas
    f = {};
    f.envCoeff = 0.15f;
    f.envMap = EnvMap::Sheen;
    f.envFresnel = 0.6f;
    f.bumpCoeff = 0.6f;
    MeshBuilder::setLayerMatFX(Tex::Kawara, r.registerMatFX(f));
    // namako (tejas planas con juntas de cal): algo de brillo y relieve
    f = {};
    f.envCoeff = 0.10f;
    f.envFresnel = 0.7f;
    f.bumpCoeff = 0.5f;
    MeshBuilder::setLayerMatFX(Tex::Namako, r.registerMatFX(f));
    // piedra: relieve marcado; la roca suelta ademas lleva parches de musgo (doble pasada)
    f = {};
    f.bumpCoeff = 0.9f;
    MeshBuilder::setLayerMatFX(Tex::Ishigaki, r.registerMatFX(f));
    MeshBuilder::setLayerMatFX(Tex::Brick, r.registerMatFX(f));
    f.bumpCoeff = 0.7f;
    f.dualLayer = Tex::Moss;
    f.dualBlend = DualBlend::Patches;
    f.dualTile = 1.6f;
    f.dualStrength = 0.65f;
    MeshBuilder::setLayerMatFX(Tex::Rock, r.registerMatFX(f));
    MeshBuilder::setLayerMatFX(Tex::Limestone, r.registerMatFX(f));
    // madera y corteza: vetas en relieve
    f = {};
    f.bumpCoeff = 0.55f;
    MeshBuilder::setLayerMatFX(Tex::Bark, r.registerMatFX(f));
    f.bumpCoeff = 0.4f;
    MeshBuilder::setLayerMatFX(Tex::Boards, r.registerMatFX(f));
    MeshBuilder::setLayerMatFX(Tex::Wood, r.registerMatFX(f));
    // piezas sueltas
    f = {};
    f.envCoeff = 1.0f;  // acero pulido: el cielo resbala por la hoja al girar la camara
    f.envMap = EnvMap::Chrome;
    f.envFresnel = 0.25f;
    Fx::Chrome = r.registerMatFX(f);
    f.envCoeff = 0.7f;
    f.envMap = EnvMap::Gloss;
    f.envFresnel = 0.0f;
    Fx::Gold = r.registerMatFX(f);
    f.envCoeff = 0.45f;  // laca negra: una mancha de luz limpia
    Fx::Lacquer = r.registerMatFX(f);
    f = {};
    f.uvWobble = 0.04f;  // tela de estandarte: la trama ondula
    f.uvWobbleFreq = 2.2f;
    Fx::Banner = r.registerMatFX(f);
}

MeshData buildKatana() {
    MeshBuilder b;
    // tsuka (empunadura) con trenzado claro
    b.color({0.07f, 0.06f, 0.09f}).box({0, 0.0f, 0}, {0.017f, 0.135f, 0.023f});
    b.color({0.80f, 0.76f, 0.62f});
    for (int i = 0; i < 5; ++i) b.box({0, -0.105f + float(i) * 0.05f, 0}, {0.019f, 0.009f, 0.025f});
    b.matFX(Fx::Gold).color({0.70f, 0.58f, 0.25f}).box({0, -0.14f, 0}, {0.02f, 0.008f, 0.026f});  // kashira
    // tsuba
    b.matFX(0).color({0.22f, 0.18f, 0.10f}).pushTRS({0, 0.135f, 0}).cylinder(0.0f, 0.012f, 0.048f, 0.048f, 8).pop();
    b.matFX(Fx::Gold).color({0.85f, 0.70f, 0.30f}).box({0, 0.16f, 0}, {0.009f, 0.013f, 0.019f});  // habaki
    // hoja curva (sori): segmentos con curvatura progresiva hacia el lomo (+Z)
    b.matFX(Fx::Chrome).color({0.62f, 0.64f, 0.68f});
    vec3 p(0.0f, 0.17f, 0.0f);
    const int segs = 5;
    const float segLen = 0.15f;
    for (int i = 0; i < segs; ++i) {
        float a = 0.028f * float(i);
        vec3 dir(0.0f, std::cos(a), std::sin(a));
        float w = i == segs - 1 ? 0.011f : 0.015f;
        b.pushTRS(p + dir * (segLen * 0.5f), rx(a)).box({0, 0, 0}, {0.0055f, segLen * 0.5f, w}).pop();
        p += dir * segLen;
    }
    // kissaki (punta)
    float a = 0.028f * float(segs);
    b.pushTRS(p, rx(a)).cylinder(0.0f, 0.05f, 0.011f, 0.0f, 4, false).pop();
    return b.build();
}
} // namespace

JapanMeshes buildJapanMeshes(Renderer& r) {
    JapanMeshes m{};
    registerGameMatFX(r);
    r.setBakeOcclusion(false);  // personajes y equipo: sin prelight horneado (se mueven)
    m.katana = r.registerMesh(buildKatana(), "katana");
    const vec3 ink = srgb(0.13f, 0.09f, 0.12f);

    {  // saya (vaina) laca negra con anilla dorada
        MeshBuilder b;
        b.matFX(Fx::Lacquer).color({0.04f, 0.04f, 0.05f}).box({0, 0.0f, 0}, {0.017f, 0.40f, 0.027f});
        b.matFX(Fx::Gold).color({0.75f, 0.6f, 0.25f}).box({0, 0.30f, 0}, {0.019f, 0.012f, 0.029f});
        m.saya = r.registerMesh(b.build(), "saya");
    }
    {  // kasa (sombrero conico de paja)
        MeshBuilder b;
        b.color({0.78f, 0.66f, 0.40f}).jitter(0.08f, 7).cylinder(0.0f, 0.17f, 0.37f, 0.02f, 12, true);
        b.color({0.30f, 0.20f, 0.12f}).cylinder(-0.02f, 0.0f, 0.13f, 0.13f, 8, false);
        m.kasa = r.registerMesh(b.build(), "kasa");
    }
    {  // pelo + coleta (chonmage) + hachimaki
        MeshBuilder b;
        b.flat(false).color({0.03f, 0.025f, 0.03f}).sphere({0, 0.015f, 0.012f}, {0.112f, 0.085f, 0.116f}, 2);
        m.hair = r.registerMesh(b.build(), "hair");
        MeshBuilder t;
        t.color({0.05f, 0.04f, 0.04f});
        limb(t, {0, 0, 0}, {0, 0.03f, 0.10f}, 0.028f, 0.02f, 6, true);
        m.topknot = r.registerMesh(t.build(), "topknot");
        MeshBuilder h;
        h.color({0.92f, 0.90f, 0.85f}, 0.0f).cylinder(0.0f, 0.035f, 0.125f, 0.125f, 10, false);
        h.color({0.92f, 0.90f, 0.85f}, 1.0f);
        h.quad({-0.02f, 0.03f, 0.12f}, {0.02f, 0.03f, 0.12f}, {0.03f, -0.12f, 0.2f}, {-0.01f, -0.12f, 0.2f});
        m.hachimaki = r.registerMesh(h.build(), "hachimaki");
    }


    // ---------------- Cuerpo de los personajes ----------------
    {
        auto len = [](HumanBone b) { return humanBone(b).length; };
        const vec3 white(1.0f);
        {  // Pelvis: parte alta del hakama, se ensancha hacia las piernas
            MeshBuilder b;
            b.color(white);
            taperBox(b, -0.15f, 0.03f, {0.22f, 0.15f}, {0.16f, 0.12f});
            m.body[u32(HumanBone::Pelvis)] = r.registerMesh(b.build(), "body_pelvis");
        }
        {  // Torso: hombros anchos (trapecio invertido) y hombros caidos hasta el cuello
            MeshBuilder b;
            b.color(white);
            const float h = len(HumanBone::Torso) * 0.5f;
            taperBox(b, -h - 0.03f, h - 0.02f, {0.15f, 0.11f}, {0.24f, 0.125f});
            taperBox(b, h - 0.02f, h + 0.05f, {0.24f, 0.125f}, {0.09f, 0.08f});
            m.body[u32(HumanBone::Torso)] = r.registerMesh(b.build(), "body_torso");
        }
        {  // Cabeza lisa + cuello
            MeshBuilder b;
            b.color(white).cylinder(-len(HumanBone::Head) * 0.5f - 0.04f, -0.05f, 0.045f, 0.05f, 6, false);
            b.flat(false).sphere({0.0f, 0.01f, 0.0f}, {0.095f, 0.115f, 0.10f}, 2);
            m.body[u32(HumanBone::Head)] = r.registerMesh(b.build(), "body_head");
        }
        {  // Manga del kimono: campana que se abre hacia el codo (lo pasa un poco)
            MeshBuilder b;
            const float h = len(HumanBone::UpperArmL) * 0.5f;
            b.color(white).cylinder(-h - 0.02f, h + 0.07f, 0.07f, 0.135f, 7, true);
            b.flat(false).sphere({0.0f, -h, 0.0f}, vec3(0.08f), 1);
            m.body[u32(HumanBone::UpperArmL)] = m.body[u32(HumanBone::UpperArmR)] = r.registerMesh(b.build(), "body_sleeve");
        }
        {  // Antebrazo y puno (piel)
            MeshBuilder b;
            const float h = len(HumanBone::ForeArmL) * 0.5f;
            b.color(white).cylinder(-h, h - 0.04f, 0.042f, 0.036f, 6, false);
            b.box({0.0f, h - 0.005f, 0.0f}, {0.036f, 0.045f, 0.04f});
            m.body[u32(HumanBone::ForeArmL)] = m.body[u32(HumanBone::ForeArmR)] = r.registerMesh(b.build(), "body_forearm");
        }
        {  // Muslo: pernera ancha del hakama
            MeshBuilder b;
            const float h = len(HumanBone::ThighL) * 0.5f;
            b.color(white).cylinder(-h - 0.03f, h + 0.02f, 0.12f, 0.155f, 7, false);
            m.body[u32(HumanBone::ThighL)] = m.body[u32(HumanBone::ThighR)] = r.registerMesh(b.build(), "body_thigh");
        }
        {  // Pierna: el hakama sigue abriendose hasta el tobillo
            MeshBuilder b;
            const float h = len(HumanBone::ShinL) * 0.5f;
            b.color(white).cylinder(-h - 0.02f, h - 0.05f, 0.155f, 0.175f, 7, true);
            b.cylinder(h - 0.06f, h + 0.01f, 0.04f, 0.045f, 5, false);  // tobillo
            m.body[u32(HumanBone::ShinL)] = m.body[u32(HumanBone::ShinR)] = r.registerMesh(b.build(), "body_shin");
        }
        {  // Pie (tabi): bloque; +Y local = hacia la punta, +Z local = arriba
            MeshBuilder b;
            b.color(white).box({0.0f, 0.0f, 0.005f}, {0.055f, 0.125f, 0.04f});
            m.body[u32(HumanBone::FootL)] = m.body[u32(HumanBone::FootR)] = r.registerMesh(b.build(), "body_foot");
        }
        {  // Acentos
            MeshBuilder o;
            o.color(white);
            taperBox(o, -0.005f, 0.105f, {0.168f, 0.128f}, {0.162f, 0.124f});
            o.box({0.06f, 0.02f, 0.128f}, {0.05f, 0.03f, 0.012f});  // nudo atras
            m.obi = r.registerMesh(o.build(), "obi");
            // Cuello cruzado del kimono interior sobre el pecho (izquierda sobre derecha)
            MeshBuilder c;
            c.color(white);
            const float h = len(HumanBone::Torso) * 0.5f;
            const float zf = -0.127f;
            c.quad({-0.085f, h + 0.03f, zf + 0.005f}, {-0.045f, h + 0.03f, zf + 0.005f}, {0.035f, -0.05f, zf - 0.004f}, {0.0f, -0.07f, zf - 0.004f});
            c.quad({0.085f, h + 0.03f, zf + 0.005f}, {0.045f, h + 0.03f, zf + 0.005f}, {-0.01f, -0.02f, zf - 0.002f}, {0.02f, -0.035f, zf - 0.002f});
            m.collar = r.registerMesh(c.build(), "collar");
            // Cara: ojos y cejas de tinta (el gesto serio sale del angulo de las cejas)
            MeshBuilder f;
            f.color(ink);
            for (float sx : {-1.0f, 1.0f}) {
                f.box({sx * 0.038f, 0.012f, -0.093f}, {0.016f, 0.007f, 0.009f});
                f.pushTRS({sx * 0.042f, 0.037f, -0.09f}, rz(sx * 0.32f)).box({0, 0, 0}, {0.024f, 0.0055f, 0.009f}).pop();
            }
            f.box({0.0f, -0.05f, -0.088f}, {0.022f, 0.004f, 0.008f});  // boca
            m.face = r.registerMesh(f.build(), "face");
            MeshBuilder u;
            const float fh = len(HumanBone::ForeArmL) * 0.5f;
            u.color(white).cylinder(-fh - 0.02f, -fh + 0.05f, 0.07f, 0.075f, 7, false);
            m.cuff = r.registerMesh(u.build(), "cuff");
            MeshBuilder so;
            so.color(srgb(0.50f, 0.40f, 0.26f)).box({0.0f, 0.0f, -0.04f}, {0.062f, 0.135f, 0.012f});  // suela de paja (waraji)
            m.sole = r.registerMesh(so.build(), "sole");
        }
    }
    r.setBakeOcclusion(true);  // de aqui en adelante, mundo: oclusion ambiental horneada
    // ---------------- Vegetacion (estilo fondo pintado) ----------------
    // Copas como manchas redondeadas lisas de dos tonos (cara alta clara, vientre oscuro y
    // plano, "gotas" colgando del borde) y troncos casi negros, curvos, con ramas que se
    // enroscan fuera de la copa. Los colores se dan en valores de pantalla (srgb()).
    {  // Pino negro japones (kuromatsu): tronco sinuoso inclinado, ramas tendidas que suben en la punta
       // y penachos de aguja mirando al cielo
        CTTree t;
        t.seed = 7; t.height = 6.0f; t.radiusBottom = 0.27f; t.radiusTop = 0.06f; t.lean = 1.7f; t.wobble = 0.55f;
        t.flare = 0.3f; t.trunkSides = 6; t.trunkRings = 5;
        t.levels = {{.count = 8, .terminal = true, .start = 0.4f, .end = 1.0f, .angle = 75.0f, .length = 0.5f, .radius = 0.55f,
                     .segments = 4, .gnarl = 0.5f, .upForce = 0.2f},
                    {.count = 4, .terminal = true, .start = 0.2f, .end = 1.0f, .angle = 50.0f, .length = 0.45f, .radius = 0.6f,
                     .segments = 2, .gnarl = 0.4f, .upForce = 0.7f}};
        t.leafCount = 2; t.leafTip = true; t.leafSize = 1.75f; t.leafAspect = 0.85f; t.leafStart = 0.4f; t.leafAngle = 35.0f;
        t.canopyNormals = 0.7f; t.innerAO = 0.45f; t.leafLayer = Tex::NeedleCard;
        t.leafDark = srgb(0.15f, 0.31f, 0.32f); t.leafLight = srgb(0.33f, 0.55f, 0.46f);
        t.bark = ink; t.barkScale = 0.8f; t.barkOwn = 0.55f; t.wind = 0.5f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        m.pine = r.registerMesh(b.build(), "pine");
        growCT(l, t, 1);
        m.pineLod = r.registerMesh(l.build(), "pine_lod");
    }
    {  // Cerezo (sakura): tronco corto que se abre en brazos largos y arqueados, copa ancha de flor
        CTTree t;
        t.seed = 3; t.height = 2.6f; t.radiusBottom = 0.3f; t.radiusTop = 0.13f; t.lean = 0.6f; t.wobble = 0.2f;
        t.flare = 0.35f; t.flareHeight = 0.25f; t.trunkSides = 7; t.trunkRings = 3;
        t.levels = {{.count = 5, .terminal = true, .start = 0.75f, .end = 1.0f, .angle = 55.0f, .length = 1.4f, .radius = 0.75f,
                     .segments = 4, .gnarl = 0.35f, .upForce = 0.25f},
                    {.count = 4, .terminal = true, .start = 0.2f, .end = 1.0f, .angle = 50.0f, .length = 0.55f, .radius = 0.6f,
                     .segments = 2, .gnarl = 0.4f, .upForce = 0.05f}};
        t.leafCount = 3; t.leafTip = true; t.leafSize = 1.6f; t.leafStart = 0.2f; t.leafAngle = 60.0f; t.leafGravity = 0.1f;
        t.canopyNormals = 0.8f; t.innerAO = 0.5f; t.leafLayer = Tex::BlossomCard; t.leafOwn = 0.5f;
        t.leafDark = srgb(0.80f, 0.45f, 0.62f); t.leafLight = srgb(1.0f, 0.82f, 0.90f);
        t.bark = ink; t.barkScale = 0.8f; t.barkOwn = 0.5f; t.wind = 0.45f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        m.sakura = r.registerMesh(b.build(), "sakura");
        growCT(l, t, 1);
        m.sakuraLod = r.registerMesh(l.build(), "sakura_lod");
    }
    {  // Arce (momiji): horquillas bajas y copa en pisos casi horizontales; el color lo pone el tinte
        CTTree t;
        t.seed = 5; t.height = 2.2f; t.radiusBottom = 0.22f; t.radiusTop = 0.09f; t.lean = 0.5f; t.wobble = 0.2f;
        t.flare = 0.3f; t.trunkSides = 6; t.trunkRings = 3;
        t.levels = {{.count = 6, .terminal = true, .start = 0.6f, .end = 1.0f, .angle = 50.0f, .length = 1.25f, .radius = 0.7f,
                     .segments = 4, .gnarl = 0.3f, .upForce = 0.3f},
                    {.count = 4, .terminal = true, .start = 0.2f, .end = 1.0f, .angle = 60.0f, .length = 0.5f, .radius = 0.6f,
                     .segments = 2, .gnarl = 0.35f, .upForce = -0.15f}};
        t.leafCount = 3; t.leafTip = true; t.leafSize = 1.4f; t.leafStart = 0.2f; t.leafAngle = 70.0f;
        t.canopyNormals = 0.8f; t.innerAO = 0.45f; t.leafLayer = Tex::MapleCard; t.leafOwn = 0.15f;
        t.leafDark = srgb(0.66f, 0.16f, 0.20f); t.leafLight = srgb(0.95f, 0.45f, 0.24f);
        t.bark = ink; t.barkScale = 0.8f; t.barkOwn = 0.5f; t.wind = 0.45f;
        MeshBuilder b, l;
        growCT(b, t, 0);
        m.maple = r.registerMesh(b.build(), "maple");
        growCT(l, t, 1);
        m.mapleLod = r.registerMesh(l.build(), "maple_lod");
    }
    {  // Bambu: mata de canas que se arquean hacia la punta, ramillas en la mitad alta y hojas
       // lanceoladas colgantes (cada cana es un tronco del generador, con mucho lean)
        MeshBuilder b, l;
        const vec3 cane = srgb(0.58f, 0.76f, 0.50f), leaf = srgb(0.34f, 0.60f, 0.44f);
        for (int i = 0; i < 5; ++i) {
            float a = float(i) * 2.399f, rad = 0.25f + 0.6f * hashf(u32(i) * 3 + 1);
            vec3 base(std::cos(a) * rad, 0.0f, std::sin(a) * rad);
            CTTree t;
            t.seed = 131u + u32(i) * 17u; t.height = 6.5f + 2.5f * hashf(u32(i) * 7 + 2); t.radiusBottom = 0.07f; t.radiusTop = 0.045f;
            t.lean = 1.0f + 0.8f * hashf(u32(i) * 5 + 4); t.wobble = 0.1f; t.trunkSides = 5; t.trunkRings = 6; t.sinkDepth = 0.1f;
            t.levels = {{.count = 9, .start = 0.45f, .end = 1.0f, .angle = 55.0f, .length = 0.16f, .radius = 0.5f, .segments = 2,
                         .gnarl = 0.2f, .upForce = -0.4f}};
            t.leafCount = 3; t.leafTip = true; t.leafSize = 1.0f; t.leafAspect = 0.8f; t.leafStart = 0.2f; t.leafAngle = 45.0f;
            t.leafGravity = 0.45f; t.canopyNormals = 0.6f; t.innerAO = 0.55f;
            t.leafLayer = Tex::BambooCard; t.leafOwn = 0.2f; t.leafDark = leaf * 0.7f; t.leafLight = leaf * 1.2f;
            t.bark = cane; t.barkScale = 0.6f; t.barkOwn = 0.0f; t.wind = 0.8f; t.lodLevels = 0; t.lodKeep = 0.4f;
            b.pushTRS(base);
            growCT(b, t, 0);
            b.pop();
            l.pushTRS(base);
            growCT(l, t, 1);
            l.pop();
        }
        m.bamboo = r.registerMesh(b.build(), "bamboo");
        m.bambooLod = r.registerMesh(l.build(), "bamboo_lod");
    }
    {  // Roca: lisa y redondeada (sombra lavanda del estilo grafico)
        MeshBuilder b;
        b.flat(false).surface(Tex::Rock, 1.4f, 0.6f).color(srgb(0.66f, 0.63f, 0.68f)).sphere({0, 0.25f, 0}, {1.0f, 0.62f, 0.85f}, 2, 0.25f);
        b.surface(Tex::Moss, 1.0f).color(srgb(0.42f, 0.58f, 0.40f)).sphere({0.1f, 0.66f, 0.0f}, {0.6f, 0.18f, 0.5f}, 1, 0.2f);  // musgo
        m.rock = r.registerMesh(b.build(), "rock");
        MeshBuilder l;
        l.flat(false).surface(Tex::Rock, 1.4f, 0.6f).color(srgb(0.66f, 0.63f, 0.68f)).sphere({0, 0.25f, 0}, {1.0f, 0.62f, 0.85f}, 1, 0.25f);
        m.rockLod = r.registerMesh(l.build(), "rock_lod");
    }
    {  // Mata de hierba: 3 tarjetas cruzadas con briznas recortadas (normal vertical, igual que el
       // suelo: hierba y terreno pasan a la sombra a la vez). El viento mueve las puntas.
        MeshBuilder b;
        b.color(srgb(0.36f, 0.58f, 0.36f), 1.0f);
        crossCards(b, vec3(0.0f), 0.48f, 0.85f, 3, Tex::GrassCard, 0.3f, 0.4f, 1.0f);
        m.grass = r.registerMesh(b.build(), "grass");
    }
    {  // Higanbana (lirio arana rojo)
        MeshBuilder b;
        for (int f = 0; f < 3; ++f) {
            float a = float(f) * 2.1f;
            vec3 base(std::cos(a) * 0.12f, 0.0f, std::sin(a) * 0.12f);
            float h = 0.38f + 0.1f * float(f % 2);
            b.color({0.25f, 0.45f, 0.15f}, 1.0f);
            limb(b, base, base + vec3(0, h, 0), 0.008f, 0.006f, 3);
            b.color({0.86f, 0.07f, 0.05f}, 1.0f);
            vec3 top = base + vec3(0, h, 0);
            for (int p = 0; p < 6; ++p) {
                float pa = float(p) * 1.047f;
                vec3 d(std::cos(pa), 0.35f, std::sin(pa));
                vec3 s(-d.z, 0.0f, d.x);
                blade2(b, top - s * 0.012f, top + s * 0.012f, top + d * 0.11f + vec3(0, 0.05f, 0));
            }
        }
        m.flower = r.registerMesh(b.build(), "higanbana");
    }

    // ---------------- Arquitectura y props ----------------
    {  // Torii
        MeshBuilder b;
        const vec3 red(0.78f, 0.16f, 0.06f), black(0.07f, 0.06f, 0.06f);
        for (float x : {-1.55f, 1.55f}) {
            b.color(red).pushTRS({x, 0, 0}).cylinder(0.0f, 4.0f, 0.20f, 0.17f, 10).pop();
            b.color(black).pushTRS({x, 0, 0}).cylinder(0.0f, 0.35f, 0.26f, 0.24f, 10).pop();
        }
        b.color(red).box({0, 3.15f, 0}, {2.05f, 0.11f, 0.09f});
        b.color(red).box({0, 3.55f, 0}, {0.09f, 0.30f, 0.08f});
        b.color(red).box({0, 3.95f, 0}, {2.25f, 0.11f, 0.13f});
        b.color(black).box({0, 4.2f, 0}, {2.4f, 0.13f, 0.18f});
        b.pushTRS({2.55f, 4.28f, 0}, rz(0.22f)).box({0, 0, 0}, {0.35f, 0.12f, 0.18f}).pop();
        b.pushTRS({-2.55f, 4.28f, 0}, rz(-0.22f)).box({0, 0, 0}, {0.35f, 0.12f, 0.18f}).pop();
        m.torii = r.registerMesh(b.build(), "torii");
    }
    {  // Farol de piedra (toro)
        MeshBuilder b;
        const vec3 stone(0.56f, 0.55f, 0.51f), dark(0.40f, 0.40f, 0.38f);
        b.surface(Tex::Rock, 0.6f, 0.4f).color(stone).jitter(0.06f, 51);
        b.cylinder(0.0f, 0.18f, 0.34f, 0.31f, 6);
        b.cylinder(0.18f, 0.95f, 0.12f, 0.11f, 6);
        b.cylinder(0.95f, 1.08f, 0.31f, 0.31f, 6);
        for (float x : {-0.17f, 0.17f})
            for (float z : {-0.17f, 0.17f}) b.box({x, 1.27f, z}, {0.035f, 0.19f, 0.035f});
        b.color(dark).cylinder(1.46f, 1.78f, 0.45f, 0.05f, 6);
        b.box({0, 1.46f, 0}, {0.26f, 0.025f, 0.26f});
        b.color(stone).sphere({0, 1.84f, 0}, vec3(0.07f), 0);
        m.lantern = r.registerMesh(b.build(), "lantern");
        MeshBuilder l;
        l.color({1.0f, 1.0f, 1.0f}).box({0, 1.27f, 0}, {0.14f, 0.16f, 0.14f});
        m.lanternLight = r.registerMesh(l.build(), "lantern_light");
    }
    {  // Santuario (pequeno haiden)
        MeshBuilder b;
        const vec3 red(0.74f, 0.17f, 0.07f), wood(0.42f, 0.28f, 0.17f), plaster(0.92f, 0.90f, 0.82f), stone(0.55f, 0.54f, 0.50f);
        b.surface(Tex::Brick, 1.6f, 0.3f).color(stone).jitter(0.05f, 61).box({0, 0.25f, 0}, {3.0f, 0.25f, 2.4f}).jitter(0.0f);
        b.surface(Tex::Wood, 1.2f).color(wood).box({0, 0.6f, 0}, {2.6f, 0.1f, 2.0f});
        b.surface(Tex::Brick, 1.6f, 0.3f).color(stone).box({0, 0.32f, 2.75f}, {1.0f, 0.12f, 0.35f});
        b.surface(Tex::Wood, 1.2f).color(wood).box({0, 0.48f, 2.35f}, {1.0f, 0.1f, 0.25f});
        b.surface(Tex::Wood, 2.0f);
        for (float x : {-2.3f, 0.0f, 2.3f})
            for (float z : {-1.7f, 1.7f}) b.color(red).pushTRS({x, 0.7f, z}).cylinder(0.0f, 2.6f, 0.14f, 0.14f, 8).pop();
        b.surface(Tex::Cloth, 1.5f).color(plaster).box({0, 2.0f, -1.7f}, {2.3f, 1.3f, 0.06f});
        b.color(plaster).box({-2.3f, 2.0f, 0}, {0.06f, 1.3f, 1.7f});
        b.color(plaster).box({2.3f, 2.0f, 0}, {0.06f, 1.3f, 1.7f});
        b.surface(Tex::Wood, 2.0f).color(red).box({0, 3.05f, 1.72f}, {2.4f, 0.22f, 0.08f});
        b.color({0.24f, 0.16f, 0.10f}).box({0, 3.38f, 0}, {2.55f, 0.12f, 1.9f});
        b.color({0.16f, 0.18f, 0.22f}).jitter(0.05f, 63).pushTRS({0, 3.48f, 0}).gable({3.4f, 0.0f, 2.95f}, 1.6f).pop().jitter(0.0f);
        b.color({0.10f, 0.10f, 0.12f}).box({0, 5.1f, 0}, {3.5f, 0.1f, 0.13f});
        b.color(wood).box({0, 0.95f, 1.25f}, {0.5f, 0.25f, 0.3f});
        b.surface(-1).color({0.80f, 0.70f, 0.45f});
        limb(b, {-1.1f, 2.85f, 1.86f}, {1.1f, 2.85f, 1.86f}, 0.07f, 0.07f, 6, true);  // shimenawa
        b.color({0.97f, 0.97f, 0.95f}, 1.0f);
        for (float x : {-0.6f, 0.0f, 0.6f})
            b.quad({x - 0.05f, 2.8f, 1.9f}, {x + 0.05f, 2.8f, 1.9f}, {x + 0.07f, 2.45f, 1.92f}, {x - 0.03f, 2.45f, 1.92f});
        m.shrine = r.registerMesh(b.build(), "shrine");
    }
    {  // Caja de madera (unitaria, semiextension 1)
        MeshBuilder b;
        b.surface(Tex::Wood, 1.0f, 0.3f).color({0.55f, 0.38f, 0.22f}).jitter(0.08f, 71).box({0, 0, 0}, {0.96f, 0.96f, 0.96f});
        b.color({0.33f, 0.22f, 0.13f}).jitter(0.0f);
        for (int a = 0; a < 3; ++a)
            for (float s1 : {-1.0f, 1.0f})
                for (float s2 : {-1.0f, 1.0f}) {
                    vec3 c(0.0f), h(0.14f);
                    c[(a + 1) % 3] = s1 * 0.88f;
                    c[(a + 2) % 3] = s2 * 0.88f;
                    h[a] = 1.0f;
                    b.box(c, h);
                }
        m.crate = r.registerMesh(b.build(), "crate");
    }
    {  // Hoguera: troncos en tipi + piedras
        MeshBuilder b;
        b.surface(Tex::Bark, 0.5f, 0.4f).color({0.28f, 0.18f, 0.11f});
        for (int i = 0; i < 5; ++i) {
            float a = float(i) * 1.2566f;
            limb(b, {std::cos(a) * 0.5f, 0.0f, std::sin(a) * 0.5f}, {0.0f, 0.6f, 0.0f}, 0.07f, 0.05f, 5, true);
        }
        b.surface(Tex::Rock, 0.4f, 0.5f).color({0.45f, 0.44f, 0.42f}).jitter(0.1f, 81);
        for (int i = 0; i < 9; ++i) {
            float a = float(i) * 0.698f;
            b.sphere({std::cos(a) * 0.75f, 0.05f, std::sin(a) * 0.75f}, vec3(0.16f, 0.11f, 0.14f), 0, 0.3f);
        }
        m.campfireLogs = r.registerMesh(b.build(), "campfire");
    }
    {  // Tienda de lona de los bandidos
        MeshBuilder b;
        b.surface(Tex::Cloth, 0.8f).color({0.55f, 0.46f, 0.33f}).jitter(0.06f, 91).gable({1.5f, 0.0f, 1.2f}, 1.5f).jitter(0.0f);
        b.color({0.3f, 0.2f, 0.12f});
        limb(b, {-1.6f, 0.0f, 0.0f}, {-1.6f, 1.6f, 0.0f}, 0.04f, 0.04f, 5);
        limb(b, {1.6f, 0.0f, 0.0f}, {1.6f, 1.6f, 0.0f}, 0.04f, 0.04f, 5);
        m.tent = r.registerMesh(b.build(), "tent");
    }
    return m;
}

void registerJapanFoliage(FoliageSystem& foliage, const JapanMeshes& m, const std::vector<ClearZone>* zones) {
    auto clear = [zones](const FoliageSample& s, float margin) {
        if (!zones) return true;
        for (const ClearZone& z : *zones) {
            double dx = s.position.x - z.center.x, dz = s.position.z - z.center.z;
            if (dx * dx + dz * dz < double((z.radius + margin) * (z.radius + margin))) return false;
        }
        return true;
    };
    auto grassW = [](const FoliageSample& s) {
        return std::max(0.0f, 1.0f - s.material.rock - s.material.snow - s.material.sand);
    };

    FoliageLayer pine;
    pine.name = "pino";
    pine.lod0 = m.pine;
    pine.lod1 = m.pineLod;
    pine.lodDistance = 180.0f;
    pine.maxDistance = 1200.0f;
    pine.spacing = 9.0f;
    pine.clumpScale = 1.0f / 220.0f;
    pine.scaleRange = {0.8f, 1.45f};
    pine.tintMin = {0.8f, 0.85f, 0.8f};
    pine.wind = 0.8f;
    pine.collider = {FoliageCollider::Shape::Capsule, 0.3f, 2.5f, vec3(0.0f), 2.6f};
    pine.rule = [=](const FoliageSample& s) {
        float h = float(s.position.y);
        if (h < 6.0f || h > 560.0f || s.slope > 0.35f || s.material.snow > 0.3f || s.material.sand > 0.2f || !clear(s, 4.0f)) return 0.0f;
        return (0.55f * smoothstep(0.5f, 0.68f, s.clump) + 0.025f) * std::min(1.0f, grassW(s) + s.material.rock * 0.5f);
    };
    foliage.addLayer(pine);

    FoliageLayer sakura = pine;
    sakura.name = "sakura";
    sakura.lod0 = m.sakura;
    sakura.lod1 = m.sakuraLod;
    sakura.lodDistance = 150.0f;
    sakura.maxDistance = 900.0f;
    sakura.spacing = 13.0f;
    sakura.clumpScale = 1.0f / 300.0f;
    sakura.scaleRange = {0.8f, 1.2f};
    sakura.tintMin = {0.82f, 0.78f, 0.96f};  // de rosa a lavanda
    sakura.wind = 0.7f;
    sakura.collider = {FoliageCollider::Shape::Capsule, 0.28f, 1.2f, vec3(0.0f), 1.4f};
    sakura.rule = [=](const FoliageSample& s) {
        float h = float(s.position.y);
        if (h < 3.0f || h > 280.0f || s.slope > 0.22f || grassW(s) < 0.6f || !clear(s, 3.0f)) return 0.0f;
        return smoothstep(0.5f, 0.68f, s.clump) * 0.45f + 0.01f;
    };
    foliage.addLayer(sakura);

    FoliageLayer maple = sakura;
    maple.name = "arce";
    maple.lod0 = m.maple;
    maple.lod1 = m.mapleLod;
    maple.spacing = 11.0f;
    maple.clumpScale = 1.0f / 260.0f;
    maple.tintMin = {1.0f, 0.3f, 0.4f};
    maple.tintMax = {1.0f, 1.0f, 1.0f};
    maple.rule = [=](const FoliageSample& s) {
        float h = float(s.position.y);
        if (h < 50.0f || h > 520.0f || s.slope > 0.3f || s.material.snow > 0.2f || !clear(s, 3.0f)) return 0.0f;
        return smoothstep(0.6f, 0.72f, s.clump) * 0.35f + 0.004f;
    };
    foliage.addLayer(maple);

    FoliageLayer bamboo;
    bamboo.name = "bambu";
    bamboo.lod0 = m.bamboo;
    bamboo.lod1 = m.bambooLod;
    bamboo.lodDistance = 70.0f;
    bamboo.maxDistance = 450.0f;
    bamboo.spacing = 4.5f;
    bamboo.clumpScale = 1.0f / 140.0f;
    bamboo.scaleRange = {0.8f, 1.15f};
    bamboo.maxLean = 0.06f;
    bamboo.tintMin = {0.85f, 0.9f, 0.75f};
    bamboo.wind = 1.2f;
    bamboo.collider = {FoliageCollider::Shape::Capsule, 0.45f, 3.0f, vec3(0.0f), 3.0f};
    bamboo.rule = [=](const FoliageSample& s) {
        float h = float(s.position.y);
        if (h < 2.0f || h > 260.0f || s.slope > 0.3f || !clear(s, 3.0f)) return 0.0f;
        return smoothstep(0.66f, 0.74f, s.clump) * 0.5f * smoothstep(0.5f, 0.65f, s.material.moisture);
    };
    foliage.addLayer(bamboo);

    FoliageLayer rock;
    rock.name = "roca";
    rock.lod0 = m.rock;
    rock.lod1 = m.rockLod;
    rock.lodDistance = 90.0f;
    rock.maxDistance = 600.0f;
    rock.spacing = 10.0f;
    rock.clumpScale = 1.0f / 90.0f;
    rock.scaleRange = {0.5f, 2.6f};
    rock.maxLean = 0.25f;
    rock.sink = 0.25f;
    rock.tintMin = vec3(0.8f);
    rock.roughness = 0.75f;
    rock.collider = {FoliageCollider::Shape::Box, 0.0f, 0.0f, vec3(0.85f, 0.5f, 0.75f), 0.25f};
    rock.rule = [=](const FoliageSample& s) {
        if (s.slope > 0.8f || !clear(s, 2.0f)) return 0.0f;
        return s.material.rock > 0.25f ? 0.18f * s.material.rock + 0.1f * s.clump : 0.012f;
    };
    foliage.addLayer(rock);

    FoliageLayer grass;
    grass.name = "hierba";
    grass.lod0 = grass.lod1 = m.grass;
    grass.maxDistance = 75.0f;
    grass.lodDistance = 1e9f;
    grass.spacing = 1.2f;
    grass.clumpScale = 1.0f / 40.0f;
    grass.scaleRange = {0.7f, 1.35f};
    grass.maxLean = 0.15f;
    grass.sink = 0.02f;
    grass.tintMin = {0.85f, 0.8f, 0.55f};
    grass.wind = 4.0f;
    grass.castShadows = false;
    grass.rule = [=](const FoliageSample& s) {
        float g = grassW(s);
        if (g < 0.4f || s.slope > 0.45f) return 0.0f;
        return (0.35f + 0.5f * s.clump) * g;
    };
    if constexpr (false) foliage.addLayer(grass);  // pasto de tarjetas desactivado de momento (ver JapanFlora.cpp)

    FoliageLayer flower = grass;
    flower.name = "higanbana";
    flower.lod0 = flower.lod1 = m.flower;
    flower.maxDistance = 60.0f;
    flower.spacing = 2.2f;
    flower.clumpScale = 1.0f / 60.0f;
    flower.tintMin = vec3(0.9f);
    flower.rule = [=](const FoliageSample& s) {
        if (grassW(s) < 0.5f || s.material.moisture < 0.45f || s.slope > 0.3f) return 0.0f;
        return smoothstep(0.7f, 0.82f, s.clump) * 0.6f;
    };
    foliage.addLayer(flower);
}
} // namespace game
