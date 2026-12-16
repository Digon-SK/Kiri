#include "SamuraiGame.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace game {

namespace {
constexpr int kPlayerGroup = 1;
constexpr int kMaxParticles = 600;

float hashf(u32 i) {
    i ^= i >> 16;
    i *= 0x7feb352du;
    i ^= i >> 15;
    i *= 0x846ca68bu;
    i ^= i >> 16;
    return float(i & 0xFFFFFF) / float(0xFFFFFF);
}

// Distancia minima entre dos segmentos (impacto hoja-hueso). Devuelve el punto sobre 'a'.
float segmentDistance(const vec3& p1, const vec3& q1, const vec3& p2, const vec3& q2, vec3& onA, vec3& onB) {
    vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
    float s = 0.0f, t = 0.0f;
    if (a <= 1e-8f && e <= 1e-8f) {
        onA = p1;
        onB = p2;
        return glm::length(p1 - p2);
    }
    if (a <= 1e-8f) {
        t = glm::clamp(f / e, 0.0f, 1.0f);
    } else {
        float c = glm::dot(d1, r);
        if (e <= 1e-8f) {
            s = glm::clamp(-c / a, 0.0f, 1.0f);
        } else {
            float b = glm::dot(d1, d2), denom = a * e - b * b;
            s = denom > 1e-8f ? glm::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f;
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = glm::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = glm::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }
    onA = p1 + d1 * s;
    onB = p2 + d2 * t;
    return glm::length(onA - onB);
}

Look roninLook(u32 seed) {
    static const vec3 kimonos[] = {{0.38f, 0.25f, 0.15f}, {0.32f, 0.32f, 0.30f}, {0.18f, 0.26f, 0.18f}, {0.40f, 0.12f, 0.12f},
                                   {0.26f, 0.22f, 0.30f}};
    Look l;
    vec3 k = kimonos[seed % 5];
    l.kimono = vec4(k, 0.9f);
    l.sleeves = vec4(k * 0.8f, 0.9f);
    l.hakama = vec4(0.20f, 0.17f, 0.14f, 0.9f);
    l.feet = vec4(0.55f, 0.45f, 0.30f, 0.9f);  // waraji de paja
    l.kasa = hashf(seed * 7 + 3) < 0.55f;
    l.topknot = true;
    return l;
}

std::string fmt(const char* f, ...) {
    char buf[256];
    va_list args;
    va_start(args, f);
    std::vsnprintf(buf, sizeof(buf), f, args);
    va_end(args);
    return buf;
}
} // namespace

// =====================================================================================
// Mundo
// =====================================================================================
float SamuraiGame::groundMin(Engine& e, const dvec3& c, float r) const {
    float h = e.terrain->height(c.x, c.z);
    for (int i = 0; i < 8; ++i) {
        float a = float(i) * 0.785f;
        h = std::min(h, e.terrain->height(c.x + std::cos(a) * r, c.z + std::sin(a) * r));
    }
    return h;
}

dvec3 SamuraiGame::findFlatSpot(Engine& e, const dvec3& around, float minR, float maxR, u32 seed) const {
    const TerrainGenerator& gen = *e.terrain;
    dvec3 best = around;
    float bestScore = -1e9f;
    for (int i = 0; i < 160; ++i) {
        float a = hashf(seed * 131u + u32(i) * 7u) * 2.0f * kPi;
        float r = glm::mix(minR, maxR, hashf(seed * 17u + u32(i) * 13u));
        double x = around.x + std::cos(a) * r, z = around.z + std::sin(a) * r;
        float h = gen.height(x, z);
        if (h < 6.0f || h > 400.0f) continue;
        float flat = gen.normal(x, z, 4.0f).y;
        float spread = 0.0f;
        for (int k = 0; k < 4; ++k) {
            float ka = float(k) * 1.5708f;
            spread = std::max(spread, std::abs(gen.height(x + std::cos(ka) * 8.0, z + std::sin(ka) * 8.0) - h));
        }
        float score = flat * 10.0f - spread;
        if (score > bestScore) {
            bestScore = score;
            best = dvec3(x, h, z);
        }
        if (flat > 0.97f && spread < 1.0f) break;
    }
    return best;
}

void SamuraiGame::buildShrine(Engine& e, const dvec3& spawn) {
    // Eje del santuario: el jugador mira hacia -Z; torii, faroles y el haiden al fondo
    auto place = [&](MeshId mesh, const dvec3& p, float footprint, float sink, const vec4& color = vec4(1, 1, 1, 0.8f)) {
        dvec3 q(p.x, double(groundMin(e, p, footprint)) - sink, p.z);
        m_props.push_back({mesh, q, quat(1, 0, 0, 0), vec3(1.0f), color});
        return q;
    };
    dvec3 torii = place(m_meshes.torii, spawn + dvec3(0, 0, -7), 1.8f, 0.1);
    for (float x : {-1.55f, 1.55f})
        m_staticBodies.push_back(e.physics.createStaticCapsule(torii + dvec3(x, 2.0, 0), quat(1, 0, 0, 0), 1.8f, 0.2f));
    for (float x : {-2.8f, 2.8f})
        for (float z : {-11.0f, -16.0f}) {
            dvec3 l = place(m_meshes.lantern, spawn + dvec3(x, 0, z), 0.4f, 0.05);
            m_lanternLights.push_back(l);
            m_staticBodies.push_back(e.physics.createStaticCapsule(l + dvec3(0, 0.9, 0), quat(1, 0, 0, 0), 0.6f, 0.3f));
        }
    dvec3 shrine = place(m_meshes.shrine, spawn + dvec3(0, 0, -24), 3.2f, 0.3);
    m_staticBodies.push_back(e.physics.createBox(shrine + dvec3(0, 1.7, 0), quat(1, 0, 0, 0), vec3(3.0f, 1.7f, 2.4f), 1000.0f, false));
    m_clearZones.push_back({spawn + dvec3(0, 0, -14), 17.0f});
    m_respawnPoint = spawn;
    m_respawnHeading = 0.0f;
}

// Pagoda, puente, barcas, torii, faroles, escalinata y pasarelas de los parajes
void SamuraiGame::placeLandmarkProps(Engine& e) {
    const TerrainGenerator& gen = *e.terrain;
    m_lm = buildLandmarkMeshes(e.renderer);
    m_clearZones.insert(m_clearZones.end(), m_landmarks.clears.begin(), m_landmarks.clears.end());
    buildWaterfalls(e.renderer, gen, m_landmarks.falls);
    auto ground = [&](vec2 p) { return double(gen.height(p.x, p.y)); };
    auto yawQ = [](float yaw) { return glm::angleAxis(yaw, vec3(0, 1, 0)); };
    auto staticBox = [&](const dvec3& c, const quat& q, const vec3& half) {
        m_staticBodies.push_back(e.physics.createBox(c, q, half, 1000.0f, false));
    };
    const vec4 plain(1.0f, 1.0f, 1.0f, 0.85f);
    for (const LmProp& p : m_landmarks.props) {
        const quat q = yawQ(p.yaw);
        const vec2 ax(std::cos(p.yaw), -std::sin(p.yaw));  // eje X local en el mundo (xz)
        switch (p.kind) {
        case LmPropKind::Pagoda: {
            const dvec3 pos(p.a.x, double(groundMin(e, dvec3(p.a.x, 0.0, p.a.y), 6.0f)) - 0.4, p.a.y);
            m_props.push_back({m_lm.pagoda, pos, q, vec3(1.0f), vec4(1, 1, 1, 0.8f)});
            staticBox(pos + dvec3(0, 1.0, 0), q, vec3(6.0f, 1.2f, 6.0f));
            staticBox(pos + dvec3(0, 11.0, 0), q, vec3(3.6f, 10.0f, 3.6f));
            m_clearZones.push_back({pos, 12.0f});
            break;
        }
        case LmPropKind::Bridge: {
            const double y = std::max(ground(p.a + ax * 19.0f), ground(p.a - ax * 19.0f)) + 0.05;
            const dvec3 pos(p.a.x, y, p.a.y);
            m_props.push_back({m_lm.bridge, pos, q, vec3(1.0f), plain});
            staticBox(pos + dvec3(0, -0.4, 0), q, vec3(21.0f, 0.4f, 2.3f));
            for (float z : {-2.05f, 2.05f}) staticBox(pos + dvec3(q * vec3(0.0f, 0.45f, z)), q, vec3(21.0f, 0.45f, 0.22f));
            for (float s : {-1.0f, 1.0f}) m_clearZones.push_back({dvec3(p.a.x + ax.x * 22.0f * s, y, p.a.y + ax.y * 22.0f * s), 4.0f});
            break;
        }
        case LmPropKind::Boat:
            m_props.push_back({m_lm.boat, dvec3(p.a.x, double(p.y) - 0.08, p.a.y), q, vec3(1.0f), plain});
            break;
        case LmPropKind::Torii: {
            const dvec3 pos(p.a.x, double(groundMin(e, dvec3(p.a.x, 0.0, p.a.y), 1.8f)) - 0.1, p.a.y);
            m_props.push_back({m_meshes.torii, pos, q, vec3(1.3f), vec4(1, 1, 1, 0.8f)});
            for (float x : {-1.55f, 1.55f})
                m_staticBodies.push_back(e.physics.createStaticCapsule(pos + dvec3(q * vec3(x * 1.3f, 2.6f, 0.0f)), quat(1, 0, 0, 0), 2.3f, 0.26f));
            break;
        }
        case LmPropKind::Lantern: {
            const dvec3 pos(p.a.x, double(groundMin(e, dvec3(p.a.x, 0.0, p.a.y), 0.4f)) - 0.05, p.a.y);
            m_props.push_back({m_meshes.lantern, pos, q, vec3(1.0f), vec4(1, 1, 1, 0.8f)});
            m_lanternLights.push_back(pos);
            m_staticBodies.push_back(e.physics.createStaticCapsule(pos + dvec3(0, 0.9, 0), quat(1, 0, 0, 0), 0.6f, 0.3f));
            break;
        }
        case LmPropKind::Stairs: {
            // peldanos que siguen la ladera, cuantizados a contrahuellas de 18 cm
            const vec2 d = p.b - p.a;
            const float len = glm::length(d);
            const quat qs = yawQ(std::atan2(-d.y, d.x));
            const int n = std::max(1, int(len / 0.6f));
            for (int i = 0; i < n; ++i) {
                const vec2 c = p.a + d * ((float(i) + 0.5f) / float(n));
                const double top = std::ceil((ground(c) + 0.08) / 0.18) * 0.18;
                m_props.push_back({m_lm.step, dvec3(c.x, top, c.y), qs, vec3(len / float(n) + 0.04f, 1.4f, 3.2f), plain});
            }
            break;
        }
        case LmPropKind::Walkway: break;
        }
    }
    // Pasarelas de Daisekirin: tramos elevados sobre postes entre los nodos del anillo
    const std::vector<vec2>& w = m_landmarks.walkway;
    std::vector<double> nodeY(w.size());
    for (size_t i = 0; i < w.size(); ++i) nodeY[i] = ground(w[i]) + 0.9;
    for (int pass = 0; pass < 3; ++pass)  // el tablero no atraviesa el suelo entre los nodos
        for (size_t i = 0; i < w.size(); ++i) {
            const size_t j = (i + 1) % w.size();
            double need = 0.0;
            for (float t : {0.25f, 0.5f, 0.75f})
                need = std::max(need, ground(glm::mix(w[i], w[j], t)) + 0.5 - glm::mix(nodeY[i], nodeY[j], double(t)));
            nodeY[i] += need;
            nodeY[j] += need;
        }
    for (size_t i = 0; i < w.size(); ++i) {
        const vec2 a = w[i], b = w[(i + 1) % w.size()];
        const double ya = nodeY[i], yb = nodeY[(i + 1) % w.size()];
        const double lift = 0.0;
        const vec2 d = b - a;
        const float hl = glm::length(d);
        const float dy = float(yb - ya);
        const quat q = yawQ(std::atan2(-d.y, d.x)) * glm::angleAxis(std::atan2(dy, hl), vec3(0, 0, 1));
        const float len = std::sqrt(hl * hl + dy * dy);
        const dvec3 mid(double(a.x + b.x) * 0.5, (ya + yb) * 0.5 + lift, double(a.y + b.y) * 0.5);
        m_props.push_back({m_lm.walkDeck, mid, q, vec3(len + 0.1f, 1.0f, 1.0f), plain});
        staticBox(mid + dvec3(0, -0.06, 0), q, vec3(len * 0.5f, 0.06f, 0.8f));
        m_props.push_back({m_lm.walkPost, dvec3(a.x, ya, a.y), yawQ(std::atan2(-d.y, d.x)), vec3(1.0f), plain});
        for (float t = 0.0f; t < 1.0f; t += 4.0f / hl) m_clearZones.push_back({dvec3(glm::mix(a.x, b.x, t), 0.0, glm::mix(a.y, b.y, t)), 3.0f});
    }
    HZ_INFO("Parajes: %zu props, %zu cascadas, %zu zonas despejadas", m_landmarks.props.size(), m_landmarks.falls.size(), m_clearZones.size());
}

// Cascadas: velo fijo + gotas que caen por la trayectoria + salpicaduras y bruma al pie
void SamuraiGame::drawWaterfalls(Engine& e) {
    Renderer& r = e.renderer;
    const SkyState& sky = e.dayNight.state();
    const float day = glm::smoothstep(-0.05f, 0.2f, sky.sunDir.y);
    for (size_t fi = 0; fi < m_landmarks.falls.size(); ++fi) {
        const Waterfall& f = m_landmarks.falls[fi];
        if (f.path.size() < 2) continue;
        const dvec3 o(f.path[0]);
        const dvec3 dc = e.camera.position - o;
        if (glm::dot(dc, dc) > 2500.0 * 2500.0) continue;
        r.drawMesh(f.mesh, o, quat(1, 0, 0, 0), vec3(1.0f), vec4(1, 1, 1, 0.25f), vec3(0.30f, 0.34f, 0.38f) * (0.25f + 0.75f * day));
        if (glm::dot(dc, dc) > 600.0 * 600.0) continue;
        const vec3 side(-f.dir.y, 0.0f, f.dir.x), fwd(f.dir.x, 0.0f, f.dir.y);
        const float segs = float(f.path.size() - 1);
        const vec4 white(0.93f, 0.96f, 0.98f, 0.3f);
        const vec3 glow = vec3(0.25f, 0.28f, 0.3f) * (0.3f + 0.7f * day);
        for (int i = 0; i < 140; ++i) {
            const u32 h = u32(i) * 7919u + u32(fi) * 104729u;
            float ph = m_time * (0.35f + 0.15f * hashf(h)) + hashf(h + 1);
            ph -= std::floor(ph);
            const float t = std::pow(ph, 1.35f) * segs;
            const size_t k = std::min(size_t(t), f.path.size() - 2);
            const vec3 p = glm::mix(f.path[k], f.path[k + 1], t - float(k));
            const vec3 q = p + side * ((hashf(h + 2) - 0.5f) * f.width * 1.05f) + fwd * (0.2f + 0.6f * hashf(h + 3));
            const float sz = 0.07f + 0.1f * hashf(h + 4) + 0.08f * ph;
            r.drawMesh(MeshId::Sphere, dvec3(q), quat(1, 0, 0, 0), vec3(sz, sz * 3.0f, sz), white, glow);
        }
        const vec3 foot = f.path.back();
        for (int i = 0; i < 40; ++i) {
            const u32 h = u32(i) * 4241u + u32(fi) * 15485863u;
            float ph = m_time * (0.8f + 0.5f * hashf(h)) + hashf(h + 1);
            ph -= std::floor(ph);
            const float a = hashf(h + 2) * 6.2832f, rad = (0.5f + 3.5f * hashf(h + 3)) * ph * 1.6f;
            const vec3 q = foot + side * (std::cos(a) * rad * 0.8f) + fwd * (std::sin(a) * rad * 0.6f + 1.0f) + vec3(0, 3.2f * ph * (1.0f - ph) * 2.0f, 0);
            const float sz = (0.1f + 0.15f * hashf(h + 4)) * (1.0f - 0.6f * ph);
            r.drawMesh(MeshId::Sphere, dvec3(q), quat(1, 0, 0, 0), vec3(sz), white, glow);
        }
    }
}

void SamuraiGame::buildCamp(Engine& e, const dvec3& c, int ronins, u32 seed, const std::string& name) {
    const int campIndex = int(m_camps.size());
    m_camps.push_back({c, name});
    m_clearZones.push_back({c, 12.0f});
    dvec3 fire(c.x, double(e.terrain->height(c.x, c.z)) - 0.05, c.z);
    m_props.push_back({m_meshes.campfireLogs, fire, quat(1, 0, 0, 0), vec3(1.0f), vec4(1, 1, 1, 0.9f)});
    m_fires.push_back(fire);
    for (int t = 0; t < 2; ++t) {
        float a = hashf(seed + u32(t) * 31u) * 2.0f * kPi;
        dvec3 tp = c + dvec3(std::cos(a) * 6.0, 0.0, std::sin(a) * 6.0);
        tp.y = groundMin(e, tp, 1.5f) - 0.05;
        quat rot = glm::angleAxis(-a, vec3(0, 1, 0));
        m_props.push_back({m_meshes.tent, tp, rot, vec3(1.0f), vec4(1, 1, 1, 0.95f)});
        m_staticBodies.push_back(e.physics.createBox(tp + dvec3(0, 0.75, 0), rot, vec3(1.5f, 0.75f, 1.1f), 1000.0f, false));
    }
    for (int k = 0; k < 4; ++k) {
        float a = hashf(seed * 3u + u32(k) * 17u) * 2.0f * kPi;
        double r = 3.0 + 2.0 * hashf(seed + u32(k) * 5u);
        dvec3 p = c + dvec3(std::cos(a) * r, 0.0, std::sin(a) * r);
        p.y = double(e.terrain->height(p.x, p.z)) + 0.5 + (k == 3 ? 0.95 : 0.0);
        spawnCrate(e, p);
    }
    for (int i = 0; i < ronins; ++i) {
        float a = float(i) * 2.1f + float(seed % 7);
        spawnRonin(e, c + dvec3(std::cos(a) * 3.5, 0.0, std::sin(a) * 3.5), campIndex, seed * 10u + u32(i), false);
    }
}

void SamuraiGame::spawnRonin(Engine& e, const dvec3& pos, int camp, u32 seed, bool alerted) {
    Enemy en;
    en.body = std::make_unique<Samurai>();
    Samurai::Desc d;
    d.position = pos;
    d.heading = hashf(seed) * 6.28f;
    d.team = Team::Ronin;
    d.look = roninLook(seed);
    d.maxHealth = 70.0f + 30.0f * hashf(seed * 3u);
    d.power = 0.8f + 0.3f * hashf(seed * 5u);
    d.name = "Ronin";
    en.body->create(e, m_meshes, d, kPlayerGroup + 1 + int(m_enemies.size()));
    en.ai.init(pos, seed, 0.85f + 0.4f * hashf(seed * 11u));
    if (alerted) en.ai.alert();
    en.camp = camp;
    m_enemies.push_back(std::move(en));
}

void SamuraiGame::spawnCrate(Engine& e, const dvec3& pos, const vec3& velocity) {
    BodyId b = e.physics.createBox(pos, glm::angleAxis(hashf(u32(m_crates.size()) + 77u) * 3.0f, vec3(0, 1, 0)), vec3(0.45f), 350.0f);
    if (glm::length(velocity) > 0.0f) b3Body_SetLinearVelocity(b, toB3(velocity));
    m_crates.push_back({b});
}

// ---------------------------------------------------------------------------------------
// Recorrido por los biomas: miradores con camara libre (F10 avanza, HZ_TOUR=1 automatico)
namespace {
struct TourStop {
    const char* name;
    double lon, lat;      // punto de vista
    double lookLon, lookLat;
    float height;         // sobre el suelo
    bool markView = false;  // marcador del mapa en el punto de vista (no en lo que se mira)
};
const TourStop kTour[] = {
    {"Monte Fuji y el mar de arboles de Aokigahara", 138.55, 35.52, 138.73, 35.36, 60.0f},
    {"Shibazakura al pie del Fuji", 138.4633, 35.6126, 138.7120, 35.3859, 9.0f, true},
    {"Momiji del lago Kawaguchi", 138.7592, 35.5645, 138.7583, 35.5099, 6.0f, true},
    {"Garganta de Takachiho", 131.3483, 32.7201, 131.3129, 32.7287, 5.0f},
    {"Cascada de Nachi y la pagoda de Seiganto-ji", 135.7690, 33.5957, 135.7425, 33.6719, 12.0f},
    {"Daisekirin-zan", 129.2883, 28.6816, 129.3153, 28.7068, 3.0f, true},
    {"Circo de Senjojiki", 137.7784, 35.7840, 137.9448, 35.7973, 2.0f, true},
    {"Aokigahara (Jukai)", 138.41, 35.50, 138.47, 35.53, 6.0f},
    {"Cedros milenarios de Yakushima", 130.47, 30.30, 130.53, 30.34, 5.0f},
    {"Dunas de Tottori", 134.1792, 35.5317, 134.2775, 35.5110, 2.0f, true},
    {"Monstruos de escarcha del Zao", 140.40, 38.12, 140.44, 38.14, 5.0f},
    {"Manglares de Iriomote", 126.27, 27.23, 126.42, 27.28, 5.0f},
    {"Costa subtropical de Okinawa", 129.00, 28.45, 129.15, 28.75, 12.0f},
    {"Colinas de flores de Furano", 142.38, 43.42, 142.48, 43.52, 8.0f},
    {"Karst de Akiyoshidai", 131.26, 34.22, 131.32, 34.26, 4.0f},
    {"Infiernos de Beppu", 131.45, 33.28, 131.49, 33.31, 6.0f},
    {"Otono de Nikko", 139.50, 36.70, 139.49, 36.77, 8.0f},
    {"Cerezos de Yoshino", 135.82, 34.33, 135.86, 34.37, 6.0f},
    {"Humedal de Kushiro", 144.30, 43.05, 144.40, 43.15, 4.0f},
    {"Caldera del Aso y praderas de susuki", 130.95, 32.85, 131.08, 32.90, 15.0f},
    {"Sakurajima", 130.55, 31.55, 130.66, 31.59, 10.0f},
    {"Bosque boreal de Hokkaido", 142.90, 43.95, 142.95, 43.70, 10.0f},
    {"Alpes japoneses", 137.40, 36.05, 137.62, 36.30, 90.0f},
    {"Pinar costero de Matsushima", 141.02, 38.33, 141.12, 38.37, 6.0f},
    {"Bambusal de Arashiyama", 135.66, 35.00, 135.69, 35.02, 3.0f},
    {"Lago Biwa", 135.93, 35.10, 136.10, 35.25, 10.0f},
    // Edo en 1868 (game/EdoCity.cpp); los marcadores del mapa quedan en lo que se mira
    {"Edo: Surugacho, la calle que mira al torreon y al Fuji", 140.07747, 36.10241, 139.76838, 35.92849, 6.0f},
    {"Edo: el castillo desde lo alto de la cuesta de Ote", 139.85881, 35.95293, 139.76838, 35.92849, 2.0f},
    {"Edo: el puente de Nihonbashi y el mercado de pescado", 139.95779, 35.97161, 139.95509, 36.01186, 4.0f},
    {"Edo: el tunel de torii de la colina", 139.86691, 36.15199, 139.77063, 36.15199, 2.0f},
    {"Edo: la plaza de los teatros desde el puente de Ryogoku", 140.10807, 36.03989, 140.05183, 36.03701, 9.0f},
    {"Edo: vista general desde la bahia", 140.03158, 35.66331, 139.88761, 35.99030, 70.0f},
    {"Edo: la gran escalinata del palacio", 139.82372, 35.93891, 139.75983, 35.93999, 2.0f},
    {"Edo: Otoko-zaka, la escalinata del talud", 139.89570, 36.04314, 139.83721, 36.04422, 2.0f},
    {"Edo: la costa curva y el malecon", 139.86511, 35.72075, 140.02257, 35.76388, 14.0f},
};
} // namespace

void SamuraiGame::gotoTourStop(Engine& e, int index) {
    if (!e.worldMap) return;
    const int n = int(std::size(kTour));
    m_tourIndex = ((index % n) + n) % n;
    const TourStop& t = kTour[m_tourIndex];
    dvec3 p = e.worldMap->fromLonLat(t.lon, t.lat);
    dvec3 q = e.worldMap->fromLonLat(t.lookLon, t.lookLat);
    p.y = std::max(double(e.terrain->height(p.x, p.z)), 0.0) + t.height;
    q.y = std::max(double(e.terrain->height(q.x, q.z)), 0.0) + 10.0;
    vec3 d = glm::normalize(vec3(q - p));
    m_freeCam = true;
    e.camera.position = p;
    e.camera.yaw = std::atan2(-d.x, -d.z);
    e.camera.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
    message(fmt("%d/%d  %s", m_tourIndex + 1, n, t.name), vec4(0.95f, 0.92f, 0.8f, 1.0f), 4.0f);
    HZ_INFO("[tour] %s -> (%.0f, %.0f, %.0f)", t.name, p.x, p.y, p.z);
}

void SamuraiGame::updateTour(Engine& e, float dt) {
    if (!e.worldMap) return;
    const Input& in = e.input;
    if (in.pressed(Key::F10)) gotoTourStop(e, m_tourIndex + 1);
    if (m_tourAuto) {
        m_tourTimer -= dt;
        if (m_tourTimer <= 0.0f) {
            m_tourTimer = 9.0f;
            gotoTourStop(e, m_tourIndex + 1);
        }
    }
    // aviso al entrar en otro bioma
    m_biomeTimer -= dt;
    if (m_biomeTimer <= 0.0f) {
        m_biomeTimer = 0.5f;
        const dvec3 p = m_freeCam ? e.camera.position : m_player.position(e.physics);
        const Biome b = e.worldMap->biome(p.x, p.z);
        if (b != m_lastBiome && b != Biome::Ocean) {
            if (m_lastBiome != Biome::Count && !m_tourAuto) message(biomeName(b), vec4(0.85f, 0.95f, 0.85f, 1.0f), 2.5f);
            HZ_INFO("[bioma] %s en (%.0f, %.0f, %.0f) suelo %.0f", biomeName(b), p.x, p.y, p.z, e.terrain->height(p.x, p.z));
            m_lastBiome = b;
        }
    }
}

void SamuraiGame::openMap(Engine& e) {
    if (!m_map.available()) {
        message("No hay mapa del mundo cargado", vec4(1.0f, 0.7f, 0.6f, 1.0f), 2.0f);
        return;
    }
    m_map.open(e, m_freeCam ? e.camera.position : m_player.position(e.physics));
}

void SamuraiGame::travel(Engine& e, const dvec3& dest) {
    const float ground = e.terrain->height(dest.x, dest.z);
    const float water = e.worldMap ? e.worldMap->waterLevel(dest.x, dest.z) : -1000.0f;
    const bool wet = water > -100.0f && water > ground + 0.2f;
    const char* where = e.worldMap ? (wet ? (water > 0.5f ? "un lago" : "el mar") : biomeName(e.worldMap->biome(dest.x, dest.z))) : "";
    if (m_freeCam) {
        // en vuelo: misma altura sobre el suelo (minimo 40 m, para ver la zona al llegar)
        const float hereGround = std::max(e.terrain->height(e.camera.position.x, e.camera.position.z), 0.0f);
        const float above = glm::clamp(float(e.camera.position.y) - hereGround, 40.0f, 600.0f);
        e.camera.position = dvec3(dest.x, double(std::max({ground, water, 0.0f}) + above), dest.z);
        message(fmt("Vuelas a: %s", where), vec4(0.85f, 0.95f, 1.0f, 1.0f), 2.5f);
        HZ_INFO("[mapa] vuelo a (%.0f, %.0f) %s", dest.x, dest.z, where);
        return;
    }
    if (wet) {
        message("No puedes viajar a pie hasta el agua", vec4(1.0f, 0.7f, 0.6f, 1.0f), 2.0f);
        return;
    }
    m_travelPending = true;
    m_travelWait = 0.0f;
    m_travelDest = dvec3(dest.x, ground, dest.z);
    m_lock = nullptr;
    message(fmt("Viajas a: %s", where), vec4(1.0f, 0.95f, 0.85f, 1.0f), 2.5f);
    HZ_INFO("[mapa] viaje a pie a (%.0f, %.0f) %s", dest.x, dest.z, where);
}

void SamuraiGame::updateTravel(Engine& e) {
    if (!m_travelPending) return;
    // la colision del terreno se genera en segundo plano: se coloca al samurai cuando existe
    m_travelWait += 1.0f / 60.0f;
    if (!e.physics.terrainReady(m_travelDest.x, m_travelDest.z) && m_travelWait < 5.0f) return;
    m_travelPending = false;
    const float hp = m_player.health;
    const dvec3 p(m_travelDest.x, double(e.terrain->height(m_travelDest.x, m_travelDest.z)) + 1.0, m_travelDest.z);
    m_player.respawn(e, p, m_player.heading());
    m_player.health = std::min(hp, m_player.maxHealth);
    m_cam.reset(m_player.position(e.physics), m_player.heading());
}

void SamuraiGame::onInit(Engine& e) {
    m_seed = u32(e.config.getInt("world.seed", 1));
    m_explore = e.hasArg("--explorar") || std::getenv("HZ_EXPLORE") != nullptr;
    m_meshes = buildJapanMeshes(e.renderer);

    // Parajes emblematicos: relieve local sobre el mapa. Se registran antes de que se genere
    // ningun terreno, vegetacion o colision (todo lo demas ya los ve).
    if (e.worldMap) {
        m_landmarks = planJapanLandmarks(*e.terrain);
        m_edo.plan(*e.terrain, *m_landmarks.set);  // Edo (1868): meseta, ciudad baja, fosos y canales
        e.terrain->setLandmarks(m_landmarks.set);
        e.renderer.setExtraWaters(m_landmarks.set->waters());
    }

    // Punto de partida: claro llano cerca del origen o, con el mapa de Japon, en la cuenca de
    // Nara (Yamato): llanura rodeada de colinas, bambusales y cerezos de Yoshino al sur
    const TerrainGenerator& gen = *e.terrain;
    dvec3 origin(0.0);
    if (e.worldMap) {
        origin = e.worldMap->fromLonLat(135.80, 34.62);
        if (const char* sp = std::getenv("HZ_SPAWN")) {  // "lon,lat" para pruebas
            double lon = 0, lat = 0;
            if (std::sscanf(sp, "%lf,%lf", &lon, &lat) == 2) origin = e.worldMap->fromLonLat(lon, lat);
        }
    }
    dvec3 spawn = origin;
    for (int i = 0; i < 6000; ++i) {
        double a = i * 0.7, r = i * (e.worldMap ? 6.0 : 20.0);
        double x = origin.x + std::cos(a) * r, z = origin.z + std::sin(a) * r;
        float h = gen.height(x, z);
        if (h > 12.0f && h < 180.0f && gen.normal(x, z, 6.0f).y > 0.96f && gen.normal(x, z - 20.0, 6.0f).y > 0.94f) {
            spawn = dvec3(x, h, z);
            break;
        }
    }
    HZ_INFO("Santuario en (%.0f, %.0f, %.0f)", spawn.x, spawn.y, spawn.z);
    buildShrine(e, spawn);

    // Campamentos de ronin repartidos alrededor del santuario
    const char* names[] = {"Campamento del Pino", "Campamento del Rio", "Campamento de la Colina"};
    for (int k = 0; k < (m_explore ? 0 : 3); ++k) {
        float bearing = 0.7f + float(k) * 2.1f;
        dvec3 dir(std::cos(bearing), 0.0, std::sin(bearing));
        dvec3 c = findFlatSpot(e, spawn + dir * 95.0, 0.0f, 35.0f, m_seed + u32(k) * 101u);
        buildCamp(e, c, k == 0 ? 2 : 3, m_seed * 7u + u32(k) * 13u, names[k]);
    }

    // Jugador
    Samurai::Desc pd;
    pd.position = spawn + dvec3(0, 0, 2.0);
    pd.heading = 0.0f;
    pd.team = Team::Player;
    // Kimono negro de mangas enormes, geta con tira roja y pelo revuelto (ilustraciones del personaje)
    pd.look.kimono = vec4(0.014f, 0.014f, 0.017f, 0.85f);
    pd.look.sleeves = vec4(0.014f, 0.014f, 0.017f, 0.85f);
    pd.look.hakama = vec4(0.013f, 0.013f, 0.016f, 0.85f);
    pd.look.obi = vec4(0.030f, 0.029f, 0.033f, 0.8f);
    pd.look.skin = vec4(0.86f, 0.70f, 0.60f, 0.6f);
    pd.look.inner = vec3(0.62f, 0.61f, 0.60f);
    pd.look.topknot = false;
    pd.look.hachimaki = false;
    pd.look.messyHair = true;
    pd.look.geta = true;
    for (u32 k = 0; k < 5; ++k) characterMesh(e.renderer, roninLook(k));  // las variantes de los ronin, en carga
    pd.maxHealth = 120.0f;
    pd.name = "Samurai";
    m_player.create(e, m_meshes, pd, kPlayerGroup);
    if (const char* pa = std::getenv("HZ_PLAYER_AT"); pa && e.worldMap) {  // pruebas: "lon,lat[,rumbo[,altura]]", tambien en el agua
        double lon = 0, lat = 0, hd = 0, up = 0;
        if (std::sscanf(pa, "%lf,%lf,%lf,%lf", &lon, &lat, &hd, &up) >= 2) {
            dvec3 p = e.worldMap->fromLonLat(lon, lat);
            p.y = e.terrain->height(p.x, p.z);
            HZ_INFO("HZ_PLAYER_AT: suelo %.2f m", p.y);
            if (up > 0.0) p.y = std::max(p.y, double(e.water.restLevel(p.x, p.z))) + up;
            m_player.respawn(e, p, float(glm::radians(hd)));
        }
    }

    // Arquitectura y cascadas de los parajes (antes de la vegetacion: anaden zonas despejadas)
    if (e.worldMap) {
        placeLandmarkProps(e);
        m_edo.build(e, m_meshes, m_flora, m_lm.boat);
        // la ciudad conserva todo el detalle del terreno y sus edificios hacen sombra en el prelight
        e.renderer.terrain().addDetailRegion(EdoCity::kOriginX + 304.0, EdoCity::kOriginZ - 96.0, 920.0);
        e.renderer.prelight().addProvider([this, &e](double x0, double z0, double x1, double z1, std::vector<ShadowOccluder>& out) {
            m_edo.collectOccluders(x0, z0, x1, z1, e.renderer.meshes(), out);
        });
        // la bahia y los canales de Edo estan excavados en la carga: agua de puerto, sin rompiente
        e.renderer.setCalmWater(vec2(float(EdoCity::kOriginX) - 416.0f, float(EdoCity::kOriginZ) - 1120.0f),
                                vec2(float(EdoCity::kOriginX) + 1120.0f, float(EdoCity::kOriginZ) + 1056.0f));
    }

    // Vegetacion (las zonas despejadas ya estan definidas: se leen desde los hilos)
    if (e.worldMap) {
        m_flora = buildFloraMeshes(e.renderer);
        registerBiomeFoliage(e.foliage, e.foliageFar, m_meshes, m_flora, e.worldMap, &m_clearZones, m_landmarks.set);
        registerLandmarkFoliage(e.foliage, m_meshes, m_flora, m_lm, m_landmarks, &m_clearZones);
    } else {
        registerJapanFoliage(e.foliage, m_meshes, &m_clearZones);
    }
    m_tourAuto = e.worldMap && std::getenv("HZ_TOUR") != nullptr;

    // Mapa (M): imagen del mundo y marcadores (lugares del recorrido, santuario, campamentos)
    if (e.worldMap) {
        m_map.build(e);
        for (const TourStop& t : kTour) {
            dvec3 p = t.markView ? e.worldMap->fromLonLat(t.lon, t.lat) : e.worldMap->fromLonLat(t.lookLon, t.lookLat);
            std::string name = t.name;
            if (size_t cut = name.find(" y el "); cut != std::string::npos) name = name.substr(0, cut);
            m_mapMarkers.push_back({p, name, MapScreen::MarkerKind::Place});
        }
        m_mapMarkers.push_back({spawn, "Santuario", MapScreen::MarkerKind::Shrine});
        for (const Camp& c : m_camps) m_mapMarkers.push_back({c.center, c.name, MapScreen::MarkerKind::Camp});
    }

    m_cam.reset(m_player.position(e.physics), 0.0f);
    m_bisect = std::getenv("HZ_PERF_BISECT") != nullptr;
    m_inputScript = std::getenv("HZ_INPUT_SCRIPT") != nullptr;
    m_mapDemo = std::getenv("HZ_MAP_DEMO") != nullptr;
    if (const char* demo = std::getenv("HZ_SAMURAI_DEMO")) {
        m_demo = std::max(1, std::atoi(demo));
        spawnRonin(e, spawn + dvec3(0, 0, -1.5), -1, 4242u, true);
        m_lock = m_enemies.back().body.get();
        m_cam.reset(m_player.position(e.physics), 1.35f);
        m_showHelp = false;
    } else {
        e.window.setCursorCaptured(true);
    }
    if (m_explore) {
        // Exploracion libre: se empieza volando sobre el santuario, mirando al norte
        m_freeCam = true;
        e.camera.position = spawn + dvec3(0.0, 70.0, 60.0);
        e.camera.yaw = 0.0f;
        e.camera.pitch = -0.28f;
        m_showHelp = true;
        m_helpTimer = 20.0f;
        message("Exploración libre - M abre el mapa", vec4(1.0f, 0.95f, 0.85f, 1.0f), 5.0f);
        HZ_INFO("Modo exploracion libre");
    } else {
        message("El santuario está en calma... por ahora", vec4(1.0f, 0.95f, 0.85f, 1.0f), 4.0f);
    }
    if (const char* ts = std::getenv("HZ_TOUR_STOP")) {  // pruebas: abrir en un mirador concreto
        gotoTourStop(e, std::atoi(ts));
        m_showHelp = false;
        e.window.setCursorCaptured(false);  // el raton no mueve la vista de prueba
    }
    if (const char* gv = std::getenv("HZ_GEO_VIEW")) {  // pruebas: "lon,lat,miralon,miralat,altura[,cabeceo]" en grados
        double lon = 0, lat = 0, llon = 0, llat = 0; float h = 2.0f, pitchDeg = 1000.0f;
        if (e.worldMap && std::sscanf(gv, "%lf,%lf,%lf,%lf,%f,%f", &lon, &lat, &llon, &llat, &h, &pitchDeg) >= 4) {
            dvec3 p = e.worldMap->fromLonLat(lon, lat), q = e.worldMap->fromLonLat(llon, llat);
            p.y = std::max(double(e.terrain->height(p.x, p.z)), 0.0) + h;
            q.y = std::max(double(e.terrain->height(q.x, q.z)), 0.0) + h;
            const vec3 d = glm::normalize(vec3(q - p));
            m_freeCam = true;
            e.camera.position = p;
            e.camera.yaw = std::atan2(-d.x, -d.z);
            e.camera.pitch = pitchDeg < 999.0f ? glm::radians(pitchDeg) : std::asin(glm::clamp(d.y, -1.0f, 1.0f));
            m_showHelp = false;
            e.window.setCursorCaptured(false);
        }
    }
    if (const char* ev = std::getenv("HZ_EDO_VIEW")) {  // pruebas: "x,z,mirax,miraz,altura[,cabeceo]" en metros locales de Edo
        float x = 0, z = 0, lx = 0, lz = 0, h = 2.0f, pitchDeg = 1000.0f;
        if (e.worldMap && std::sscanf(ev, "%f,%f,%f,%f,%f,%f", &x, &z, &lx, &lz, &h, &pitchDeg) >= 4) {
            dvec3 p(EdoCity::kOriginX + x, 0.0, EdoCity::kOriginZ + z), q(EdoCity::kOriginX + lx, 0.0, EdoCity::kOriginZ + lz);
            p.y = std::max(double(e.terrain->height(p.x, p.z)), 0.0) + h;
            q.y = std::max(double(e.terrain->height(q.x, q.z)), 0.0) + h;
            const vec3 d = glm::normalize(vec3(q - p));
            m_freeCam = true;
            e.camera.position = p;
            e.camera.yaw = std::atan2(-d.x, -d.z);
            e.camera.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
            if (pitchDeg < 999.0f) e.camera.pitch = glm::radians(pitchDeg);  // cabeceo fijo (vistas aereas)
            m_showHelp = false;
            e.window.setCursorCaptured(false);
        }
    }
}

// =====================================================================================
// Actualizacion
// =====================================================================================
Samurai* SamuraiGame::pickLockTarget(Engine& e) {
    Samurai* best = nullptr;
    float bestScore = 1e9f;
    const dvec3 me = m_player.position(e.physics);
    const vec3 fwd = e.camera.forward();
    for (Enemy& en : m_enemies) {
        if (!en.body->alive()) continue;
        vec3 d = vec3(en.body->position(e.physics) - me);
        float dist = glm::length(d);
        if (dist > 25.0f) continue;
        float facing = glm::dot(glm::normalize(vec3(d.x, 0, d.z)), glm::normalize(vec3(fwd.x, 0, fwd.z)));
        float score = dist * (1.5f - facing);
        if (score < bestScore) {
            bestScore = score;
            best = en.body.get();
        }
    }
    return best;
}

void SamuraiGame::updatePlayer(Engine& e, float dt) {
    Input& in = e.input;
    const bool captured = e.window.cursorCaptured();
    if (!m_player.alive()) {
        m_player.setMoveRatio(vec2(0.0f), 0.0f);
        m_player.setGuard(false);
        m_moveRatio = 0.0f;
        m_sprinting = false;
        return;
    }

    // --- Movimiento relativo a la camara (como PlayerControlZelda de SA)
    const float yaw = m_cam.yaw;
    const vec2 f(-std::sin(yaw), -std::cos(yaw)), r(std::cos(yaw), -std::sin(yaw));
    vec2 input(0.0f);
    if (in.down(Key::W)) input += f;
    if (in.down(Key::S)) input -= f;
    if (in.down(Key::D)) input += r;
    if (in.down(Key::A)) input -= r;
    const float stick = std::min(1.0f, glm::length(input));
    if (stick > 0.0f) {
        input = glm::normalize(input);
        m_lastMoveDir = input;
    }

    // Trote por defecto, Alt camina, Espacio esprinta (gasta estamina)
    const bool walk = in.down(Key::LeftAlt) || in.down(Key::RightAlt);
    if (in.down(Key::Space) && stick > 0.0f && !walk && m_player.stamina > 2.0f) m_sprinting = true;
    if (!in.down(Key::Space) || stick == 0.0f || m_player.stamina <= 0.5f) m_sprinting = false;
    const float targetRatio = stick * (walk ? 1.0f : (m_sprinting ? 3.0f : 2.0f));
    // aceleracion limitada: en SA 0.07 por tick de 1/50 s (= 3.5 por segundo); frena algo mas rapido
    const float accel = 3.5f * dt;
    m_moveRatio += glm::clamp(targetRatio - m_moveRatio, -accel * 1.8f, accel);
    // El ratio elige y mezcla las animaciones (andar/trotar/esprintar); la velocidad sale de ellas
    m_player.setMoveRatio(m_lastMoveDir, m_moveRatio);
    if (m_sprinting) m_player.spendStamina(14.0f * dt);

    // --- Fijar objetivo: boton derecho mantenido (como apuntar en SA)
    const bool targetHeld = captured && e.input.mouseDown(MouseButton::Right);
    if (!m_demo) {
        if (!targetHeld) m_lock = nullptr;
        else if (!m_lock && (in.mousePressed(MouseButton::Right) || m_lockRetarget)) m_lock = pickLockTarget(e);
    }
    m_lockRetarget = false;
    if (m_lock && (!m_lock->alive() || glm::length(vec3(m_lock->position(e.physics) - m_player.position(e.physics))) > 30.0f)) {
        m_lock = nullptr;
        m_lockRetarget = true;  // con el boton aun pulsado, salta al siguiente rival
    }
    if (m_demo && m_lock && int(m_time * 2.0f) != int((m_time - dt) * 2.0f)) {
        const PhysicsWorld& ph = e.physics;
        dvec3 tp = m_lock->position(ph), pp = m_player.position(ph);
        HZ_INFO("[demo] t=%.1f accion=%d est=%.0f dist=%.2f rival accion=%d vida=%.0f", m_time, int(m_player.action()),
                m_player.stamina, glm::length(vec3(tp - pp)), int(m_lock->action()), m_lock->health);
    }
    if (m_demo && m_lock) m_cam.yaw = m_player.heading() + 1.35f;

    // Rumbo del ataque: hacia el objetivo fijado, si no hacia donde se pulsa, si no hacia delante
    float attackHeading = m_player.heading();
    if (m_lock) {
        vec3 d = vec3(m_lock->position(e.physics) - m_player.position(e.physics));
        attackHeading = std::atan2(-d.x, -d.z);
        m_player.setFacing(attackHeading);  // con objetivo se mueve en lateral (strafe) mirandolo
    } else {
        m_player.clearFacing();
        if (stick > 0.0f) attackHeading = std::atan2(-input.x, -input.y);
    }

    // --- Combate: clic izq. corte rapido, F corte pesado (buffer de entrada para encadenar)
    if (captured && in.mousePressed(MouseButton::Left)) {
        m_pendingAttack = 0.25f;
        m_pendingKind = AttackKind::Light;
    }
    if (in.pressed(Key::F)) {
        m_pendingAttack = 0.25f;
        m_pendingKind = AttackKind::Heavy;
    }
    if (m_demo) {  // duelo automatico: el jugador alterna cortes ligeros y pesados
        m_demoTimer -= dt;
        if (!m_lock) m_lock = pickLockTarget(e);
        if (m_lock) {
            vec3 d = vec3(m_lock->position(e.physics) - m_player.position(e.physics));
            float l = glm::length(vec2(d.x, d.z));
            m_player.setMove(l > 1.6f ? glm::normalize(vec2(d.x, d.z)) : vec2(0.0f), false);
        }
        if (m_demoTimer <= 0.0f && m_lock) {
            m_pendingAttack = 0.25f;
            m_pendingKind = (int(m_time) % 5 == 0) ? AttackKind::Heavy : AttackKind::Light;
            m_demoTimer = 0.9f;
        }
    }
    if (m_pendingAttack > 0.0f) {
        m_pendingAttack -= dt;
        if (m_player.attack(m_pendingKind, attackHeading)) m_pendingAttack = 0.0f;
    }

    // Shift: con objetivo fijado es guardia (como el bloqueo de SA), sin objetivo es saltar
    const bool shift = in.down(Key::LeftShift) || in.down(Key::RightShift);
    m_player.setGuard(targetHeld && shift);
    if (!targetHeld && in.pressed(Key::LeftShift)) m_player.jump(e);
    if (in.pressed(Key::C)) m_player.dodge(e, stick > 0.0f ? input : vec2(0.0f));
}

void SamuraiGame::updateFreeCamera(Engine& e, float dt) {
    Input& in = e.input;
    Camera& cam = e.camera;
    if (e.window.cursorCaptured()) {
        vec2 md = in.mouseDelta() * 0.0025f;
        cam.yaw -= md.x;
        cam.pitch = glm::clamp(cam.pitch - md.y, -1.5f, 1.5f);
    }
    vec3 wish(0.0f);
    if (in.down(Key::W)) wish += cam.forward();
    if (in.down(Key::S)) wish -= cam.forward();
    if (in.down(Key::D)) wish += cam.right();
    if (in.down(Key::A)) wish -= cam.right();
    if (in.down(Key::E)) wish.y += 1.0f;
    if (in.down(Key::Q)) wish.y -= 1.0f;
    m_freeSpeed = glm::clamp(m_freeSpeed + in.scrollDelta(), -10.0f, 10.0f);
    float speed = (in.down(Key::LeftShift) ? 300.0f : 30.0f) * std::pow(1.25f, m_freeSpeed);
    if (glm::length(wish) > 0.0f) cam.position += dvec3(glm::normalize(wish) * speed * dt);
    float ground = e.terrain->height(cam.position.x, cam.position.z);
    if (cam.position.y < ground + 1.0) cam.position.y = ground + 1.0;
}

void SamuraiGame::perfBisect(Engine& e, float dt) {
    static const char* names[] = {"base", "sin vegetacion", "sin sombras", "sin bloom", "sin HUD", "sin personajes",
                                  "sin props/particulas", "sin contornos", "base final"};
    constexpr int kSteps = int(std::size(names));
    if (m_time < 16.0f || m_bisectStep >= kSteps) return;
    m_bisectMs += double(dt) * 1000.0;
    m_bisectFrames++;
    int step = int((m_time - 16.0f) / 2.5f);
    if (step == m_bisectStep) return;
    if (m_bisectStep >= 0)
        HZ_INFO("[perf] %-22s %.2f ms/frame (render CPU %.2f)", names[m_bisectStep], m_bisectMs / std::max(1, m_bisectFrames),
                e.profile()[5]);
    m_bisectStep = step;
    m_bisectMs = 0.0;
    m_bisectFrames = 0;
    RenderSettings& s = e.settings;
    static RenderSettings saved = s;
    if (step == 0) saved = s;
    e.drawFoliage = step != 1;
    s.shadows = step == 2 ? false : saved.shadows;
    s.post.bloom = step == 3 ? BloomMode(0) : saved.post.bloom;
    m_hideHud = step == 4;
    m_hideChars = step == 5;
    m_hideProps = step == 6;
    s.post.outlines = step == 7 ? false : saved.post.outlines;
    e.renderer.applySettings();
}

void SamuraiGame::inputScript(Engine& e, float dt) {
    Input& in = e.input;
    const float t = m_time;
    auto during = [&](float a, float b) { return t >= a && t < b; };
    auto at = [&](float a) { return t >= a && t - dt < a; };
    in.injectKey(Key::W, during(3.0f, 9.0f) || during(11.0f, 14.0f));
    in.injectKey(Key::Space, during(5.5f, 7.0f));
    in.injectKey(Key::A, during(9.0f, 11.0f));
    if (during(7.0f, 8.0f)) in.injectMouseDelta(vec2(600.0f * dt, 0.0f));  // ~0.6 m/s de raton a la derecha
    in.injectKey(Key::V, at(11.0f));
    in.injectKey(Key::G, at(14.0f));
    in.injectMouseButton(MouseButton::Right, during(14.5f, 19.0f));
    in.injectMouseButton(MouseButton::Left, during(15.0f, 15.05f) || during(15.6f, 15.65f) || during(18.0f, 18.05f));
    in.injectKey(Key::LeftShift, during(16.5f, 17.5f));
    in.injectKey(Key::K, at(20.0f));
    in.injectKey(Key::C, at(19.2f));
    if (int(t * 2.0f) != int((t - dt) * 2.0f)) {
        for (Enemy& en : m_enemies)
            if (glm::length(vec3(en.body->feet() - m_player.feet())) < 25.0f) {
                dvec3 ep = en.body->position(e.physics);
                HZ_INFO("[input]    ronin modo=%d accion=%d pelvisY-suelo=%.2f", int(en.body->bodyMode()), int(en.body->action()),
                        ep.y - e.terrain->height(ep.x, ep.z));
                break;
            }
        vec3 v = m_player.velocity();
        dvec3 p = m_player.position(e.physics);
        HZ_INFO("[input] t=%4.1f pos=(%.1f,%.1f) vel=%.2f ratio=%.2f sprint=%d rumbo=%.2f camYaw=%.2f camPitch=%.2f zoom=%d "
                "lock=%d accion=%d est=%.0f",
                t, p.x, p.z, glm::length(vec2(v.x, v.z)), m_moveRatio, int(m_sprinting), m_player.heading(), m_cam.yaw,
                m_cam.pitch, m_cam.zoom(), int(m_lock != nullptr), int(m_player.action()), m_player.stamina);
    }
}

void SamuraiGame::mapDemo(Engine& e, float dt) {
    Input& in = e.input;
    const float t = m_time;
    auto at = [&](float a) { return t >= a && t - dt < a; };
    in.injectKey(Key::M, at(4.0f) || at(9.0f) || at(14.0f) || at(30.0f));
    if (at(15.0f)) in.injectScroll(5.0f);  // zoom x3.7 hacia el cursor (o el centro)
    if (at(9.5f) && e.worldMap) {          // viaje "como clic derecho" al Fuji
        HZ_INFO("[mapa-demo] viaje al Fuji");
        travel(e, e.worldMap->fromLonLat(138.73, 35.36));
    }
}

void SamuraiGame::onUpdate(Engine& e, float dt) {
    m_time += dt;
    if (m_inputScript) inputScript(e, dt);
    if (m_mapDemo) mapDemo(e, dt);
    if (m_bisect) perfBisect(e, dt);
    Input& in = e.input;
    // Mapa abierto: el juego queda en pausa y el mapa se queda con la entrada
    if (m_map.isOpen()) {
        dvec3 dest;
        if (m_map.update(e, dest)) travel(e, dest);
        e.physics.paused = true;
        m_player.setMove(vec2(0.0f), false);
        for (Message& m : m_messages) m.time += dt;
        return;
    }
    if (in.pressed(Key::M)) {
        openMap(e);
        if (m_map.isOpen()) {
            e.physics.paused = true;
            return;
        }
    }
    updateTravel(e);
    if (in.pressed(Key::Escape)) {
        if (e.window.cursorCaptured()) e.window.setCursorCaptured(false);
        else e.quit();
    }
    if (in.pressed(Key::Tab)) e.window.setCursorCaptured(!e.window.cursorCaptured());
    if (in.pressed(Key::H)) {
        m_showHelp = !m_showHelp;
        m_helpTimer = 1e9f;
    }
    m_helpTimer -= dt;
    if (m_helpTimer <= 0.0f) m_showHelp = false;
    if (in.pressed(Key::V) && !m_freeCam) {
        m_cam.cycleZoom();
        static const char* zooms[] = {"cerca", "media", "lejos"};
        message(std::string("Cámara: ") + zooms[m_cam.zoom()], vec4(0.8f, 0.9f, 1.0f, 1.0f), 1.2f);
    }
    if (in.pressed(Key::Home)) {
        if (m_explore && m_freeCam) {
            // exploracion: bajar a pie justo debajo de la camara
            m_freeCam = false;
            travel(e, e.camera.position);
            if (!m_travelPending) m_freeCam = true;  // agua: se sigue volando
            else message("A pie (Inicio: volar)", vec4(1.0f), 2.0f);
        } else {
            m_freeCam = !m_freeCam;
            if (m_explore) {
                e.camera.position = m_player.position(e.physics) + dvec3(0.0, 3.0, 0.0);
                message("Volando (Inicio: a pie)", vec4(1.0f), 2.0f);
            } else {
                message(m_freeCam ? "Cámara libre (desarrollo)" : "Cámara de juego");
            }
        }
    }
    devKeys(e);
    updateTour(e, dt);

    if (!m_freeCam) updatePlayer(e, dt);
    else m_player.setMove(vec2(0.0f), false);

    // IA: como mucho dos ronin atacando a la vez (combate legible, estilo duelo)
    int tokens = 2;
    for (Enemy& en : m_enemies)
        if (en.body->action() == Action::Windup || en.body->action() == Action::Strike) tokens--;
    for (Enemy& en : m_enemies) {
        bool was = en.ai.alerted();
        en.ai.update(e, *en.body, m_player, dt, tokens);
        if (!was && en.ai.alerted() && en.camp >= 0) {  // avisa a su campamento
            for (Enemy& other : m_enemies)
                if (other.camp == en.camp) other.ai.alert();
            message(fmt("¡Te han descubierto en el %s!", m_camps[size_t(en.camp)].name.c_str()), vec4(1.0f, 0.55f, 0.4f, 1.0f), 2.5f);
        }
    }

    // Muerte y reaparicion en el santuario
    if (!m_player.alive()) {
        if (m_deadTimer <= 0.0f) {
            m_deadTimer = 5.0f;
            m_lock = nullptr;
        }
        m_deadTimer -= dt;
        if (m_deadTimer <= 0.0f) {
            m_player.respawn(e, m_respawnPoint + dvec3(0, 0, 2), m_respawnHeading);
            m_cam.reset(m_player.position(e.physics), m_respawnHeading);
            m_deadTimer = 0.0f;
            message("Regresas al santuario", vec4(1.0f, 0.95f, 0.85f, 1.0f), 2.5f);
        }
    }

    // Objetivo
    int defeated = 0;
    for (Enemy& en : m_enemies) defeated += en.body->alive() ? 0 : 1;
    if (defeated > m_defeated) message("Ronin abatido", vec4(1.0f, 0.85f, 0.6f, 1.0f), 1.5f);
    m_defeated = defeated;
    if (!m_areaCleared && !m_enemies.empty() && defeated == int(m_enemies.size())) {
        m_areaCleared = true;
        message("¡Los bosques vuelven a ser seguros!", vec4(1.0f, 0.9f, 0.4f, 1.0f), 5.0f);
    }

    // Camara
    if (m_freeCam) {
        updateFreeCamera(e, dt);
    } else {
        dvec3 lockPos = m_lock ? m_lock->position(e.physics) : dvec3(0.0);
        ThirdPersonCamera::Frame cf;
        cf.focus = m_player.position(e.physics);
        cf.heading = m_player.heading();
        vec3 v = m_player.velocity();
        cf.speed = glm::length(vec2(v.x, v.z));
        cf.sprinting = m_sprinting;
        cf.lockTarget = (m_lock && !m_demo) ? &lockPos : nullptr;
        cf.mouseLook = e.window.cursorCaptured();
        cf.lookBehind = cf.mouseLook && in.mouseDown(MouseButton::Middle) && !m_lock;
        m_cam.update(e, cf, dt);
    }
    // Pruebas del personaje: "angulo,distancia,altura[,ratio[,accion]]" -> camara que orbita al jugador
    // (angulo 0 = de frente) y el jugador anda/corre en linea recta (ratio 0..3); accion: a = cortes
    // ligeros, h = pesados, j = saltos, c = cajas que caen, g = guardia, d = esquivas
    if (const char* cv = std::getenv("HZ_CHAR_VIEW"); cv && !m_freeCam) {
        float ang = 0.0f, dist = 2.5f, hgt = 0.3f, ratio = 0.0f, above = 0.0f;  // above: camara por encima de lo que mira
        char act = 0;
        const int n = std::sscanf(cv, "%f,%f,%f,%f,%c,%f", &ang, &dist, &hgt, &ratio, &act, &above);
        m_hideHud = above > 0.0f;
        if (n >= 3) {
            m_showHelp = false;
            if (ratio > 0.0f) {  // en circulo (radio ~8 m): se ve tambien la inclinacion en la curva
                const float a = m_time * 0.5f;
                m_player.setMoveRatio(vec2(-std::sin(a), -std::cos(a)), ratio);
            }
            static float actTimer = 2.0f;
            actTimer -= dt;
            if (actTimer <= 0.0f && n >= 5) {
                actTimer = act == 'j' ? 1.6f : act == 'd' ? 1.4f : 1.1f;
                if (act == 'a') m_player.attack(AttackKind::Light, m_player.heading());
                if (act == 'h') m_player.attack(AttackKind::Heavy, m_player.heading());
                if (act == 'j') m_player.jump(e);
                if (static int dropped = 0; act == 'c' && dropped < 3) {
                    const float s = float(dropped++) - 1.0f;
                    spawnCrate(e, m_player.position(e.physics) + dvec3(m_player.forward() * 2.2f) + dvec3(s * 1.6f, 3.0 + s, 0), vec3(0.0f));
                }
                if (act == 'd') m_player.dodge(e, vec2(m_player.forward().x, m_player.forward().z));
            }
            m_player.setGuard(act == 'g' && std::fmod(m_time, 3.0f) > 1.0f);
            const dvec3 focus = m_player.position(e.physics) + dvec3(0.0, double(hgt), 0.0);
            const vec3 dir = glm::angleAxis(glm::radians(ang), vec3(0, 1, 0)) * m_player.forward();
            e.camera.position = focus + dvec3(dir * dist) + dvec3(0.0, double(above), 0.0);
            const vec3 d = glm::normalize(vec3(focus - e.camera.position));
            e.camera.yaw = std::atan2(-d.x, -d.z);
            e.camera.pitch = std::asin(glm::clamp(d.y, -1.0f, 1.0f));
        }
    }

    // Pausa de impacto (hit-stop): congela la fisica unos milisegundos en los golpes fuertes
    if (m_hitStop > 0.0f) {
        m_hitStop -= dt;
        e.physics.paused = true;
    } else {
        e.physics.paused = m_userPause;
    }

    // Particulas
    for (Particle& p : m_particles) {
        p.life -= dt;
        p.velocity.y -= p.gravity * dt;
        p.velocity *= std::exp(-dt * 2.5f);
        p.position += dvec3(p.velocity * dt);
    }
    m_particles.erase(std::remove_if(m_particles.begin(), m_particles.end(), [](const Particle& p) { return p.life <= 0.0f; }),
                      m_particles.end());
    // Agua: salpicadura al caer y rociones al correr por agua somera
    if (m_player.created()) waterEffects(e, m_player, dt);
    for (Enemy& en : m_enemies)
        if (en.body && en.body->created()) waterEffects(e, *en.body, dt);
    // Brasas de las hogueras
    for (size_t i = 0; i < m_fires.size(); ++i)
        if (hashf(u32(m_time * 60.0f) + u32(i) * 97u) < 0.12f)
            burst(m_fires[i] + dvec3(0, 0.4, 0), vec3(0, 1, 0), 1, vec3(6.0f, 2.0f, 0.4f), true, 1.2f, 0.025f);

    for (Message& m : m_messages) m.time += dt;
    m_messages.erase(std::remove_if(m_messages.begin(), m_messages.end(), [](const Message& m) { return m.time > m.duration; }),
                     m_messages.end());

    // Colision de terreno alrededor de la camara, el jugador y los ronin cercanos
    e.physicsFocus.clear();
    e.physicsFocus.push_back(e.camera.position);
    e.physicsFocus.push_back(m_player.position(e.physics));
    if (m_travelPending) e.physicsFocus.push_back(m_travelDest);
    for (Enemy& en : m_enemies) {
        dvec3 p = en.body->position(e.physics);
        if (glm::length(vec3(p - e.camera.position)) < 300.0f) e.physicsFocus.push_back(p);
    }
}

void SamuraiGame::onFixedUpdate(Engine& e, float dt) {
    m_player.fixedUpdate(e, dt);
    for (Enemy& en : m_enemies) en.body->fixedUpdate(e, dt);
    // Separacion entre personajes animados (no son cuerpos fisicos: se apartan como en SA)
    std::vector<Samurai*> bodies;
    bodies.push_back(&m_player);
    for (Enemy& en : m_enemies)
        if (en.body->alive() && en.body->bodyMode() == BodyMode::Animated) bodies.push_back(en.body.get());
    for (size_t i = 0; i < bodies.size(); ++i)
        for (size_t j = i + 1; j < bodies.size(); ++j) {
            dvec3 d3 = bodies[j]->feet() - bodies[i]->feet();
            vec2 d(float(d3.x), float(d3.z));
            float l = glm::length(d);
            const float minD = 0.66f;
            if (l >= minD || std::abs(d3.y) > 1.5) continue;
            vec2 n = l > 1e-4f ? d / l : vec2(1.0f, 0.0f);
            vec2 push = n * ((minD - l) * 0.5f);
            bodies[i]->nudge(-push);
            bodies[j]->nudge(push);
        }
    // el agua sigue al jugador (o a la camara libre) y la mueven los cuerpos que se meten en ella
    e.waterFocus = m_player.created() && glm::length(vec3(m_player.feet() - e.camera.position)) < 60.0f ? m_player.feet() : e.camera.position;
    m_player.stirWater(e, dt);
    for (Enemy& en : m_enemies) en.body->stirWater(e, dt);
    for (Crate& c : m_crates) e.water.floatBox(c.body, vec3(0.45f));
    resolveCombat(e);
    m_player.storeBlade(e.physics);
    for (Enemy& en : m_enemies) en.body->storeBlade(e.physics);
}

// =====================================================================================
// Combate
// =====================================================================================
void SamuraiGame::resolveCombat(Engine& e) {
    const PhysicsWorld& phys = e.physics;
    std::vector<Samurai*> all;
    all.push_back(&m_player);
    for (Enemy& en : m_enemies) all.push_back(en.body.get());

    for (Samurai* a : all) {
        if (!a->created() || !a->alive() || !a->striking()) continue;
        const Samurai::Segment cur = a->blade(phys, false), prev = a->prevBlade();
        const dvec3 origin = cur.a;
        const vec3 ca = vec3(cur.a - origin), cb = vec3(cur.b - origin);
        const vec3 pa = vec3(prev.a - origin), pb = vec3(prev.b - origin);
        vec3 tipVel = cb - pb;
        vec3 dir = glm::length(tipVel) > 1e-4f ? glm::normalize(tipVel) : a->forward();
        dir = glm::normalize(dir * 0.55f + a->forward() * 0.45f + vec3(0, 0.08f, 0));

        for (Samurai* b : all) {
            if (b == a || !b->created() || !b->alive() || b->team() == a->team() || a->alreadyHit(b)) continue;
            if (glm::length(vec3(b->position(phys) - origin)) > 3.0f) continue;
            // Choque de katanas: dos golpes simultaneos que se cruzan
            if (b->striking()) {
                Samurai::Segment ob = b->blade(phys, false);
                vec3 oa = vec3(ob.a - origin), obb = vec3(ob.b - origin), x, y;
                if (segmentDistance(ca, cb, oa, obb, x, y) < 0.07f) {
                    a->markHit(b);
                    b->markHit(a);
                    a->stagger(e, 0.45f, 0.25f, -a->forward() * 60.0f);
                    b->stagger(e, 0.45f, 0.25f, -b->forward() * 60.0f);
                    dvec3 p = origin + dvec3(x);
                    burst(p, vec3(0, 1, 0), 26, vec3(9.0f, 7.0f, 3.5f), true, 5.0f, 0.03f);
                    m_hitStop = std::max(m_hitStop, 0.1f);
                    m_cam.addShake(0.35f);
                    if (a == &m_player || b == &m_player) message("¡Choque de aceros!", vec4(1.0f, 0.95f, 0.7f, 1.0f), 1.2f);
                    continue;
                }
            }
            bool hit = false;
            vec3 hitPoint(0.0f);
            for (float s : {0.0f, 0.5f, 1.0f}) {
                vec3 sa = glm::mix(pa, ca, s), sb = glm::mix(pb, cb, s);
                for (u32 bone = 0; bone < kRagdollBones && !hit; ++bone) {
                    BoneCapsule cap = b->capsule(phys, HumanBone(bone));
                    vec3 x, y;
                    float d = segmentDistance(sa, sb, vec3(cap.a - origin), vec3(cap.b - origin), x, y);
                    if (d < cap.radius + 0.06f) {
                        hit = true;
                        hitPoint = y + (x - y) * std::min(1.0f, cap.radius / std::max(d, 1e-4f));
                    }
                }
                if (hit) break;
            }
            if (!hit) continue;
            a->markHit(b);
            dvec3 wp = origin + dvec3(hitPoint);
            HitResult r = b->receiveHit(e, *a, wp, dir);
            onHit(e, *a, *b, r, wp, dir);
        }

        // Props: la katana empuja/vuelca las cajas
        for (size_t i = 0; i < m_crates.size(); ++i) {
            const void* key = &m_crates[i];
            if (a->alreadyHit(key)) continue;
            RigidTransform t = phys.transform(m_crates[i].body);
            vec3 c = vec3(t.position - origin), x, y;
            if (segmentDistance(ca, cb, c, c, x, y) < 0.62f) {
                a->markHit(key);
                const AttackDef& def = attackDef(a->attackKind());
                e.physics.applyImpulse(m_crates[i].body, dir * def.impulse * 0.35f, origin + dvec3(x));
                burst(origin + dvec3(x), -dir, 8, vec3(0.45f, 0.32f, 0.18f), false, 3.0f, 0.04f);  // astillas
            }
        }
    }
}

void SamuraiGame::onHit(Engine& e, Samurai& attacker, Samurai& victim, const HitResult& r, const dvec3& point, const vec3& dir) {
    const bool playerInvolved = &attacker == &m_player || &victim == &m_player;
    if (m_demo) HZ_INFO("[demo] %s -> %s: resultado %d, dano %.0f", attacker.name().c_str(), victim.name().c_str(), int(r.type), r.damage);
    const bool heavy = attacker.attackKind() == AttackKind::Heavy;
    switch (r.type) {
    case HitResult::Type::Hit:
    case HitResult::Type::Killed:
        // Estilizado: "neblina" carmesi oscura + destello blanco del corte
        burst(point, dir, r.type == HitResult::Type::Killed ? 26 : 12, vec3(0.45f, 0.03f, 0.03f), false, 3.5f, 0.045f);
        burst(point, dir, 5, vec3(6.0f, 6.0f, 6.0f), true, 6.0f, 0.02f);
        m_hitStop = std::max(m_hitStop, r.type == HitResult::Type::Killed ? 0.13f : (heavy ? 0.08f : 0.045f));
        if (playerInvolved) m_cam.addShake(r.type == HitResult::Type::Killed ? 0.55f : (heavy ? 0.4f : 0.22f));
        if (&victim == &m_player && r.type == HitResult::Type::Killed)
            message("HAS CAÍDO", vec4(0.9f, 0.15f, 0.1f, 1.0f), 4.5f);
        break;
    case HitResult::Type::Blocked:
        burst(point, -dir, 14, vec3(9.0f, 7.0f, 3.0f), true, 4.0f, 0.025f);
        m_hitStop = std::max(m_hitStop, 0.03f);
        if (playerInvolved) m_cam.addShake(0.15f);
        break;
    case HitResult::Type::Parried:
        burst(point, -dir, 30, vec3(10.0f, 9.0f, 5.0f), true, 6.0f, 0.03f);
        m_hitStop = std::max(m_hitStop, 0.14f);
        if (playerInvolved) m_cam.addShake(0.45f);
        if (&victim == &m_player) message("¡PARADA PERFECTA!", vec4(1.0f, 0.9f, 0.4f, 1.0f), 1.4f);
        break;
    case HitResult::Type::GuardBroken:
        burst(point, -dir, 20, vec3(9.0f, 5.0f, 2.0f), true, 5.0f, 0.03f);
        m_hitStop = std::max(m_hitStop, 0.08f);
        if (&victim == &m_player) message("¡GUARDIA ROTA!", vec4(1.0f, 0.5f, 0.3f, 1.0f), 1.4f);
        break;
    default: break;
    }
    (void)e;
}

void SamuraiGame::burst(const dvec3& p, const vec3& dir, int count, const vec3& color, bool emissive, float speed, float size) {
    for (int i = 0; i < count && int(m_particles.size()) < kMaxParticles; ++i) {
        u32 s = u32(m_particles.size()) * 7919u + u32(m_time * 1000.0f) + u32(i) * 104729u;
        vec3 rnd(hashf(s) * 2.0f - 1.0f, hashf(s + 1) * 2.0f - 1.0f, hashf(s + 2) * 2.0f - 1.0f);
        Particle pt;
        pt.position = p;
        pt.velocity = (glm::normalize(dir + rnd * 0.9f) * (0.4f + hashf(s + 3))) * speed;
        pt.maxLife = pt.life = 0.25f + 0.45f * hashf(s + 4);
        pt.size = size * (0.6f + hashf(s + 5));
        pt.color = color;
        pt.emissive = emissive;
        pt.gravity = emissive ? 3.0f : 6.0f;
        m_particles.push_back(pt);
    }
}

void SamuraiGame::waterEffects(Engine& e, Samurai& s, float dt) {
    float& timer = &s == &m_player ? m_playerSplashT : [&]() -> float& {
        for (Enemy& en : m_enemies)
            if (en.body.get() == &s) return en.splashT;
        return m_playerSplashT;
    }();
    const dvec3 feet = s.feet();
    const dvec3 surf(feet.x, double(s.waterLevel()), feet.z);
    // caida al agua: 70 kg que las columnas de agua tienen que frenar. ICO salpica a partir de 5 unidades por
    // fotograma (1,25 m/s) y pone la salpicadura dos fotogramas por delante del cuerpo
    if (const float v = s.takeSplash(); v > 1.25f) {
        const vec3 hv = s.velocity() * 0.08f;
        e.water.impact(surf + dvec3(hv.x, 0.0, hv.z), 0.30f, 70.0f * v, true);
    }
    timer -= dt;
    const float depth = s.waterDepth();
    const vec3 vel = s.velocity();
    const float speed = glm::length(vec2(vel.x, vel.z));
    // rociones: corriendo con el agua por las espinillas o las rodillas
    if (depth > 0.12f && depth < 1.1f && !s.swimming() && speed > 1.2f && timer <= 0.0f) {
        timer = speed > 3.0f ? 0.12f : 0.22f;
        e.water.droplets(surf + dvec3(vel.x * 0.15, 0.0, vel.z * 0.15), vec3(vel.x * 0.35f, 1.1f + speed * 0.25f, vel.z * 0.35f), speed > 3.0f ? 9 : 5, 0.5f);
    } else if (s.swimming() && speed > 0.5f && timer <= 0.0f) {  // brazadas
        timer = 0.45f;
        e.water.droplets(surf + dvec3(vel.x * 0.4, 0.0, vel.z * 0.4), vec3(0.0f, 1.2f, 0.0f), 5, 0.6f);
    }
}

void SamuraiGame::message(const std::string& text, const vec4& color, float duration) {
    m_messages.push_back({text, color, 0.0f, duration});
    if (m_messages.size() > 4) m_messages.erase(m_messages.begin());
}

// =====================================================================================
// Teclas de desarrollo (graficos / sandbox)
// =====================================================================================
void SamuraiGame::cycleColorPreset(PostSettings& p) {
    m_colorPreset = (m_colorPreset + 1) % 5;
    p.ycbcrGrading = true;
    p.chromaSubsampling = false;
    p.limitedRange = false;
    p.posterizeLevels = 0;
    p.lumaGain = 1.0f;
    const char* name = "Color: neutro";
    switch (m_colorPreset) {
    case 0: p.cbOffset = -0.01f; p.crOffset = 0.012f; p.chromaGain = 1.0f; name = "Color: cálido (por defecto)"; break;
    case 1: p.cbOffset = 0.0f; p.crOffset = 0.0f; p.chromaGain = 1.0f; name = "Color: neutro BT.709"; break;
    case 2: p.cbOffset = 0.03f; p.crOffset = -0.015f; p.chromaGain = 0.85f; name = "Color: invierno (Cb+)"; break;
    case 3: p.cbOffset = -0.035f; p.crOffset = 0.04f; p.chromaGain = 1.2f; name = "Color: atardecer (Cr+)"; break;
    case 4: p.chromaSubsampling = true; p.limitedRange = true; p.chromaGain = 1.1f; name = "Color: vídeo 4:2:0 rango TV"; break;
    }
    message(name, vec4(0.8f, 0.9f, 1.0f, 1.0f), 1.5f);
}

void SamuraiGame::devKeys(Engine& e) {
    Input& in = e.input;
    RenderSettings& s = e.settings;
    auto info = [&](const std::string& t) { message(t, vec4(0.8f, 0.9f, 1.0f, 1.0f), 1.5f); };
    if (in.pressed(Key::F1)) {
        s.applyStyle(VisualStyle((int(s.style) + 1) % int(VisualStyle::Count)));
        e.renderer.applySettings();
        info(std::string("Estilo: ") + toString(s.style));
    }
    if (in.pressed(Key::F2)) {
        s.lighting = LightingMode((int(s.lighting) + 1) % int(LightingMode::Count));
        info(std::string("Iluminación: ") + toString(s.lighting));
    }
    if (in.pressed(Key::F3)) {
        s.post.bloom = BloomMode((int(s.post.bloom) + 1) % int(BloomMode::Count));
        info(toString(s.post.bloom));
    }
    if (in.pressed(Key::F5)) cycleColorPreset(s.post);
    if (in.pressed(Key::Y)) {
        s.post.trails = !s.post.trails;
        info(s.post.trails ? "Trails: sí" : "Trails: no");
    }
    if (in.pressed(Key::F6)) {
        s.post.outlines = !s.post.outlines;
        info(s.post.outlines ? "Contornos: sí" : "Contornos: no");
    }
    if (in.pressed(Key::F7)) {
        s.psxVertexSnap = !s.psxVertexSnap;
        info(s.psxVertexSnap ? "Vértices temblorosos (PSX): sí" : "Vértices temblorosos (PSX): no");
    }
    if (in.pressed(Key::F8)) {
        s.post.depthOfField = !s.post.depthOfField;
        info(s.post.depthOfField ? "Profundidad de campo: sí" : "Profundidad de campo: no");
    }
    if (in.pressed(Key::F9)) {
        VisualStyle st = s.style;
        s.applyPreset(QualityPreset((int(s.preset) + 1) % 5));
        s.applyStyle(st);
        e.renderer.applySettings();
        info(std::string("Calidad: ") + toString(s.preset));
    }
    if (in.pressed(Key::F10)) s.wireframe = !s.wireframe;
    if (in.pressed(Key::F11)) e.window.toggleFullscreen();
    if (in.pressed(Key::F12)) {
        s.vsync = !s.vsync;
        e.renderer.applySettings();
        info(s.vsync ? "VSync: sí" : "VSync: no");
    }
    if (in.pressed(Key::Equal) || in.pressed(Key::KpAdd)) {
        s.post.gamma = std::min(s.post.gamma + 0.1f, 3.5f);
        info(fmt("Gamma: %.1f", s.post.gamma));
    }
    if (in.pressed(Key::Minus) || in.pressed(Key::KpSubtract)) {
        s.post.gamma = std::max(s.post.gamma - 0.1f, 1.0f);
        info(fmt("Gamma: %.1f", s.post.gamma));
    }
    for (int k = 0; k < 4; ++k)
        if (in.pressed(Key::Num1 + k)) {
            s.renderScale = 0.5f + 0.25f * float(k);
            s.fixedInternalHeight = 0;
            e.renderer.applySettings();
            info(fmt("Escala de render: %.0f%%", s.renderScale * 100.0f));
        }
    if (in.pressed(Key::N)) {
        static const int caps[] = {0, 60, 144, 240};
        m_fpsCapIndex = (m_fpsCapIndex + 1) % 4;
        s.maxFps = caps[m_fpsCapIndex];
        info(s.maxFps ? fmt("Límite de FPS: %d", s.maxFps) : std::string("Límite de FPS: no"));
    }
    DayNightCycle& dn = e.dayNight;
    if (in.pressed(Key::LeftBracket)) dn.timeOfDay = std::fmod(dn.timeOfDay + 23.0f, 24.0f);
    if (in.pressed(Key::RightBracket)) dn.timeOfDay = std::fmod(dn.timeOfDay + 1.0f, 24.0f);
    if (in.pressed(Key::T)) {
        static const float scales[] = {0.0f, 60.0f, 600.0f, 3000.0f};
        m_timeScaleIndex = (m_timeScaleIndex + 1) % 4;
        dn.timeScale = scales[m_timeScaleIndex];
        dn.paused = dn.timeScale == 0.0f;
        info(fmt("Velocidad del tiempo: x%.0f", dn.timeScale));
    }
    if (in.pressed(Key::P)) {
        m_userPause = !m_userPause;
        info(m_userPause ? "Física en pausa" : "Física activa");
    }

    // Sandbox
    const dvec3 pp = m_player.position(e.physics);
    const vec3 fwd = e.camera.forward();
    if (in.pressed(Key::G)) {
        dvec3 p = pp + dvec3(vec3(fwd.x, 0, fwd.z) * 6.0f);
        spawnRonin(e, p, -1, u32(m_time * 1000.0f) + 7u, true);
        m_areaCleared = false;
        info("Aparece un ronin");
    }
    if (in.pressed(Key::B)) spawnCrate(e, e.camera.position + dvec3(fwd * 2.5f), fwd * 18.0f);
    if (in.pressed(Key::K)) {
        // Derribo: los ronin cercanos caen como ragdoll y se levantan con animacion
        int n = 0;
        for (Enemy& en : m_enemies)
            if (en.body->alive() && glm::length(vec3(en.body->feet() - m_player.feet())) < 25.0f) {
                en.body->knockDown(e, vec3(fwd.x, 0.3f, fwd.z) * 120.0f, 1.5f);
                ++n;
            }
        info(fmt("Ronin derribados: %d (ragdoll y levantarse)", n));
    }
}

// =====================================================================================
// Render
// =====================================================================================
bool SamuraiGame::project(Engine& e, const dvec3& world, vec2& out) const {
    VkExtent2D ext = e.renderer.outputExtent();
    const Camera& cam = e.camera;
    mat4 vp = perspectiveReversedInfinite(cam.fovY, float(ext.width) / float(std::max(1u, ext.height)), cam.nearPlane) * cam.viewRotation();
    vec4 c = vp * vec4(vec3(world - cam.position), 1.0f);
    if (c.w < 0.2f) return false;
    vec3 ndc = vec3(c) / c.w;
    out = vec2((ndc.x * 0.5f + 0.5f) * float(ext.width), (0.5f - ndc.y * 0.5f) * float(ext.height));
    return std::abs(ndc.x) < 1.2f && std::abs(ndc.y) < 1.2f;
}

void SamuraiGame::drawWorld(Engine& e) {
    Renderer& r = e.renderer;
    for (const Prop& p : m_props) r.drawMesh(p.mesh, p.position, p.rotation, p.scale, p.color);
    drawWaterfalls(e);
    const SkyState& sky = e.dayNight.state();
    const float night = 1.0f - glm::smoothstep(-0.05f, 0.12f, sky.sunDir.y);
    for (const dvec3& l : m_lanternLights) {
        r.drawMesh(m_meshes.lanternLight, l, quat(1, 0, 0, 0), vec3(1.0f), vec4(0.95f, 0.88f, 0.7f, 0.9f),
                   vec3(4.0f, 2.2f, 0.8f) * night);
        if (night > 0.01f) r.addLight(l + dvec3(0.0, 1.27, 0.0), 7.0f, vec3(2.2f, 1.35f, 0.62f));
    }
    for (size_t i = 0; i < m_fires.size(); ++i) {
        float t = m_time * 9.0f + float(i) * 3.0f;
        float flick = 0.8f + 0.2f * std::sin(t) * std::sin(t * 1.7f + 1.0f);
        dvec3 f = m_fires[i];
        r.drawMesh(MeshId::Sphere, f + dvec3(0, 0.3, 0), quat(1, 0, 0, 0), vec3(0.28f, 0.32f * flick, 0.28f), vec4(1, 0.6f, 0.2f, 1),
                   vec3(9.0f, 3.2f, 0.6f) * flick);
        r.drawMesh(MeshId::Sphere, f + dvec3(0, 0.6, 0), quat(1, 0, 0, 0), vec3(0.15f, 0.25f * flick, 0.15f), vec4(1, 0.8f, 0.3f, 1),
                   vec3(12.0f, 6.0f, 1.5f) * flick);
    }
    for (const Crate& c : m_crates) {
        RigidTransform t = e.physics.interpolated(c.body);
        r.drawMesh(m_meshes.crate, t.position, t.rotation, vec3(0.45f), vec4(1, 1, 1, 0.85f));
    }
    for (const Particle& p : m_particles) {
        float k = p.life / p.maxLife;
        vec3 col = p.emissive ? vec3(0.0f) : p.color;
        r.drawMesh(MeshId::Sphere, p.position, quat(1, 0, 0, 0), vec3(p.size * (0.4f + 0.6f * k)), vec4(col, 0.6f),
                   p.emissive ? p.color * k : vec3(0.0f));
    }
}

void SamuraiGame::onRender(Engine& e) {
    if (!m_hideProps) {
        drawWorld(e);
        m_edo.submit(e.renderer, e.camera, e.settings.shadows && e.settings.shadowMaps ? e.settings.shadowDistance * 0.6f : 0.0f);
        m_edo.submitLights(e.renderer, e.camera, m_meshes.lanternLight);
    }
    // Sombra de mancha bajo cada personaje (como en la PS2): se proyecta segun el sol, sin mapas de sombra
    auto blob = [&](const dvec3& pelvis) {
        if (glm::length(vec3(pelvis - e.camera.position)) < 120.0f) e.renderer.addBlobShadow(pelvis - dvec3(0.0, 0.95, 0.0), 0.75f);
    };
    if (!m_hideChars) {
        m_player.draw(e, m_time);
        blob(m_player.position(e.physics));
    }
    for (Enemy& en : m_enemies) {
        if (m_hideChars) break;
        // Cuerpos muy lejanos no se dibujan (la vegetacion ya llena la escena)
        const dvec3 p = en.body->position(e.physics);
        if (glm::length(vec3(p - e.camera.position)) < 400.0f) {
            en.body->draw(e, m_time);
            blob(p);
        }
    }
    if (m_map.isOpen()) {
        const bool flying = m_freeCam;
        m_map.draw(e, flying ? e.camera.position : m_player.position(e.physics), flying ? e.camera.forward() : m_player.forward(), flying,
                   m_mapMarkers);
    } else if (!m_hideHud) {
        drawHud(e);
    }
}

void SamuraiGame::drawHud(Engine& e) {
    UiRenderer& ui = e.renderer.ui();
    const vec2 S = ui.screen();
    const float u = std::max(1.0f, S.y / 540.0f);  // escala de UI segun resolucion
    const vec4 ink(0.04f, 0.03f, 0.03f, 0.55f), red(0.80f, 0.12f, 0.08f, 1.0f), paper(0.96f, 0.93f, 0.85f, 1.0f);

    // Titulo inicial
    if (m_time < 7.0f) {
        float a = glm::smoothstep(0.0f, 1.0f, m_time) * (1.0f - glm::smoothstep(5.5f, 7.0f, m_time));
        ui.textCentered(vec2(S.x * 0.5f, S.y * 0.30f), 6.0f * u, vec4(paper.r, paper.g, paper.b, a), "KIRI");
        ui.rect(vec2(S.x * 0.5f - 90.0f * u, S.y * 0.30f + 30.0f * u), vec2(180.0f * u, 2.0f * u), vec4(red.r, red.g, red.b, a));
        ui.textCentered(vec2(S.x * 0.5f, S.y * 0.30f + 44.0f * u), 1.6f * u, vec4(paper.r, paper.g, paper.b, a * 0.9f),
                        "Angelical Engine - primer hito");
    }

    // Vida y estamina (abajo a la izquierda)
    {
        vec2 p(24.0f * u, S.y - 64.0f * u);
        float w = 180.0f * u;
        ui.rect(p - vec2(8.0f * u, 18.0f * u), vec2(w + 16.0f * u, 54.0f * u), ink);
        ui.text(p - vec2(0.0f, 13.0f * u), 1.4f * u, paper, m_player.name());
        float hp = m_player.health / m_player.maxHealth;
        ui.rect(p, vec2(w, 9.0f * u), vec4(0.15f, 0.02f, 0.02f, 0.9f));
        ui.rect(p, vec2(w * hp, 9.0f * u), red);
        ui.frame(p, vec2(w, 9.0f * u), 1.0f, vec4(0, 0, 0, 0.8f));
        float st = m_player.stamina / m_player.maxStamina;
        vec2 q = p + vec2(0.0f, 14.0f * u);
        ui.rect(q, vec2(w * 0.8f, 5.0f * u), vec4(0.12f, 0.12f, 0.08f, 0.9f));
        ui.rect(q, vec2(w * 0.8f * st, 5.0f * u), vec4(0.92f, 0.86f, 0.55f, 1.0f));
        ui.frame(q, vec2(w * 0.8f, 5.0f * u), 1.0f, vec4(0, 0, 0, 0.8f));
    }

    // Objetivo (arriba a la izquierda); en exploracion, posicion y bioma
    if (m_explore) {
        drawExploreHud(e);
    } else {
        vec2 p(24.0f * u, 22.0f * u);
        ui.rect(p - vec2(8.0f * u, 8.0f * u), vec2(250.0f * u, 38.0f * u), ink);
        ui.rect(p - vec2(8.0f * u, 8.0f * u), vec2(3.0f * u, 38.0f * u), red);
        ui.text(p, 1.5f * u, red, "OBJETIVO");
        std::string obj = m_areaCleared ? "Bosques liberados. Explora libremente."
                                        : fmt("Derrota a los ronin: %d / %d", m_defeated, int(m_enemies.size()));
        ui.text(p + vec2(0.0f, 14.0f * u), 1.3f * u, paper, obj);
    }

    // Hora del dia y FPS (arriba a la derecha)
    {
        float h = e.dayNight.timeOfDay;
        std::string t = fmt("%02d:%02d", int(h), int(std::fmod(h, 1.0f) * 60.0f));
        ui.text(vec2(S.x - ui.textWidth(t, 2.0f * u) - 24.0f * u, 22.0f * u), 2.0f * u, paper, t);
        std::string f = fmt("%.0f FPS", e.fps());
        ui.text(vec2(S.x - ui.textWidth(f, 1.1f * u) - 24.0f * u, 42.0f * u), 1.1f * u, vec4(paper.r, paper.g, paper.b, 0.6f), f);
    }

    // Barras de vida de enemigos cercanos y marca de objetivo fijado
    for (Enemy& en : m_enemies) {
        Samurai& s = *en.body;
        if (!s.alive() || (!en.ai.alerted() && s.health >= s.maxHealth)) continue;
        dvec3 head = s.headPosition(e.physics) + dvec3(0, 0.45, 0);
        if (glm::length(vec3(head - e.camera.position)) > 28.0f) continue;
        vec2 sp;
        if (!project(e, head, sp)) continue;
        float w = 46.0f * u;
        ui.rect(sp - vec2(w * 0.5f, 0.0f), vec2(w, 4.0f * u), vec4(0, 0, 0, 0.6f));
        ui.rect(sp - vec2(w * 0.5f, 0.0f), vec2(w * s.health / s.maxHealth, 4.0f * u), red);
    }
    if (m_lock) {
        vec2 sp;
        if (project(e, m_lock->position(e.physics) + dvec3(0, 0.45, 0), sp)) {
            float k = 7.0f * u + std::sin(m_time * 6.0f) * 1.5f * u;
            ui.frame(sp - vec2(k), vec2(k * 2.0f), 2.0f * u, vec4(1.0f, 0.25f, 0.15f, 0.9f));
        }
    }

    // Mensajes (centro inferior)
    {
        float y = S.y * 0.70f;
        for (const Message& m : m_messages) {
            float a = std::min(1.0f, m.time * 6.0f) * (1.0f - glm::smoothstep(m.duration - 0.5f, m.duration, m.time));
            ui.textCentered(vec2(S.x * 0.5f, y), 2.4f * u, vec4(vec3(m.color), m.color.a * a), m.text);
            y += 22.0f * u;
        }
    }
    if (!m_player.alive() && m_deadTimer > 0.0f) {
        ui.rect(vec2(0.0f), S, vec4(0.15f, 0.0f, 0.0f, 0.25f));
        ui.textCentered(vec2(S.x * 0.5f, S.y * 0.45f), 2.0f * u, paper, fmt("Reapareces en el santuario en %d", int(m_deadTimer) + 1));
    }

    // Ayuda de controles
    if (m_showHelp) {
        static const char* kGameHelp[] = {
            "CONTROLES (ESTILO SAN ANDREAS)",
            "WASD mover - Raton camara - Alt caminar",
            "Espacio esprintar - Shift saltar - V zoom",
            "Clic izq. corte rapido - F corte pesado",
            "Clic der. (mantener) fijar objetivo",
            "  + Shift: guardia (a tiempo = parada)",
            "C esquivar - Clic central mirar atras",
            "Tab liberar raton - H ocultar ayuda",
            "",
            "SANDBOX: G ronin - B lanzar caja - K ragdoll",
            "GRAFICOS: F1 estilo - F2 luz - F3 bloom",
            "F5 color YCbCr - F6 contornos - F7 PSX - F8 DOF",
            "F9 calidad - [ ] hora - T tiempo - Inicio libre",
            "Y trails (estelas)",
            "M mapa (clic der. viajar) - N limite de FPS",
        };
        static const char* explore[] = {
            "EXPLORACIÓN LIBRE",
            "M mapa: rueda zoom, arrastrar, clic der. viajar",
            "Volar: WASD - Raton mirar - Q / E bajar / subir",
            "Shift rapido - Rueda velocidad de vuelo",
            "Inicio: bajar a pie aqui / volver a volar",
            "Tab liberar raton - H ocultar ayuda - Esc salir",
            "",
            "F1 estilo - F9 calidad - [ ] hora - T tiempo",
        };
        const char* const* lines = m_explore ? explore : kGameHelp;
        const size_t count = m_explore ? std::size(explore) : std::size(kGameHelp);
        float lh = 11.0f * u;
        vec2 p(S.x - 380.0f * u, S.y - (float(count) * lh + 30.0f * u));
        ui.rect(p - vec2(10.0f * u), vec2(370.0f * u, float(count) * lh + 18.0f * u), ink);
        for (size_t i = 0; i < count; ++i)
            ui.text(p + vec2(0.0f, float(i) * lh), 1.15f * u, i == 0 ? red : paper, lines[i]);
    }
}

void SamuraiGame::drawExploreHud(Engine& e) {
    UiRenderer& ui = e.renderer.ui();
    const vec2 S = ui.screen();
    const float u = std::max(1.0f, S.y / 540.0f);
    const vec4 ink(0.04f, 0.03f, 0.03f, 0.55f), red(0.80f, 0.12f, 0.08f, 1.0f), paper(0.96f, 0.93f, 0.85f, 1.0f);
    const dvec3 p = m_freeCam ? e.camera.position : m_player.position(e.physics);
    vec2 q(24.0f * u, 22.0f * u);
    ui.rect(q - vec2(8.0f * u, 8.0f * u), vec2(270.0f * u, 50.0f * u), ink);
    ui.rect(q - vec2(8.0f * u, 8.0f * u), vec2(3.0f * u, 50.0f * u), red);
    ui.text(q, 1.5f * u, red, m_freeCam ? "EXPLORACIÓN - VOLANDO" : "EXPLORACIÓN - A PIE");
    if (e.worldMap) {
        double lon, lat;
        e.worldMap->toLonLat(p.x, p.z, lon, lat);
        const float ground = e.terrain->height(p.x, p.z);
        const Biome b = e.worldMap->biome(p.x, p.z);
        ui.text(q + vec2(0.0f, 14.0f * u), 1.3f * u, paper, b == Biome::Ocean ? "Mar" : biomeName(b));
        std::string info = fmt("%.3fN %.3fE - suelo %.0f m", lat, lon, ground);
        if (m_freeCam) info += fmt(" - altura %.0f m", float(p.y) - std::max(ground, 0.0f));
        ui.text(q + vec2(0.0f, 27.0f * u), 1.05f * u, vec4(paper.r, paper.g, paper.b, 0.75f), info);
    }
    if (m_travelPending) ui.textCentered(vec2(S.x * 0.5f, S.y * 0.5f), 2.0f * u, paper, "Viajando...");
}

void SamuraiGame::onShutdown(Engine& e) {
    m_player.destroy(e);
    for (Enemy& en : m_enemies) en.body->destroy(e);
    m_enemies.clear();
    for (Crate& c : m_crates) e.physics.destroyBody(c.body);
    for (BodyId b : m_staticBodies) e.physics.destroyBody(b);
    m_edo.shutdown(e.physics);
    m_crates.clear();
    m_staticBodies.clear();
}
} // namespace game
