#include "EdoCity.h"
#include "MeshHelpers.h"
#include "core/Log.h"
#include "core/Timer.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unordered_set>

namespace game {
namespace {
constexpr float kCell = 128.0f;

// Escala del trazado (coordenadas del primer diseno -> metros). La ciudad es un 58 % de la del primer
// diseno (un 40 % menos que la version anterior, al 80 %): fuera del castillo cada metro del diseno
// vale 0,42 m. El castillo y su primer anillo (hasta 260 m del diseno) solo bajan al 62 %: el palacio,
// el torreon y la escalinata no se encogen y necesitan su recinto. Los edificios conservan su tamano
// real (1:1); calles, rios, canales y fosos se estrechan aparte (ciudad compacta).
constexpr float kS = 0.42f, kSC = 0.62f, kV0 = 260.0f;
constexpr float S1(float v) {
    const float a = v < 0.0f ? -v : v;
    const float r = a <= kV0 ? a * kSC : kV0 * kSC + (a - kV0) * kS;
    return v < 0.0f ? -r : r;
}
vec2 S(float x, float z) { return {S1(x), S1(z)}; }
std::vector<vec2> S(std::initializer_list<vec2> pts) {
    std::vector<vec2> out;
    for (vec2 p : pts) out.push_back(S(p.x, p.y));
    return out;
}
// tamanos (no posiciones) del diseno: a la escala de la ciudad
constexpr float Z1(float v) { return v * kS; }

// Trazado (metros locales: x este, z sur, origen en el centro del castillo). Ciudad compacta pensada
// para recorrerla: tres niveles (meseta del castillo, colina del santuario y ciudad baja junto al rio)
// y un barrio distinto cada 80-120 m.
const vec2 kHonmaru = S(-10.0f, -10.0f);    // centro del honmaru
const vec2 kHonHalf(62.0f, 48.0f);          // borde superior de su muralla (palacio y torreon no se encogen)
const vec2 kInnerHalf(112.0f, 100.0f);      // recinto interior (borde de la muralla)
constexpr float kOuterMoatC = 12.0f;        // semiancho del foso exterior (24 m)
constexpr float kInnerMoatC = 7.0f;         // semiancho del foso interior (14 m)
const vec2 kKeep(-36.0f, 12.0f);            // torreon (en la visual de Surugacho), al fondo del honmaru
// Palacio (desde 1868 el castillo es la residencia del emperador): gran salon en lo alto del honmaru
// mirando al este, sobre una escalinata de tres tramos empinados (32 grados) que sube 20 m del recinto
const vec2 kPalace(14.0f, -8.0f);
constexpr float kStairHalfW = 15.0f, kFlightRun = 10.5f, kLanding = 5.0f;
constexpr int kFlights = 3;
constexpr float kHonRise = 20.0f;           // honmaru sobre el recinto
constexpr float kTrenchC = 8.0f, kTrenchLen = 50.0f;  // trinchera de la puerta norte del honmaru (centro y largo)
constexpr float kNorthGateX = S1(60.0f);    // puerta norte -> cuesta a la colina
constexpr float kOteZ = S1(-70.0f);         // cuesta de Ote (puerta este -> ciudad)
const float kOteX0 = kInnerHalf.x + 2.0f * kOuterMoatC + 7.0f;  // pie de la puerta este, al otro lado del foso
const vec2 kHill = S(110.0f, -590.0f), kHillHalf(44.0f, 34.0f);  // colina del santuario
constexpr float kStairZ = S1(-600.0f), kStairX1 = S1(284.0f);        // escalinata de torii
const vec2 kShrine(kHill.x - 16.0f, kStairZ);
const vec2 kShinobazu = S(-90.0f, -560.0f), kShinobazuR(45.0f, 32.0f);
const vec2 kGardenPond = S(100.0f, 430.0f), kGardenPondR(32.0f, 20.0f);
const vec2 kGardenHalf(70.0f, 42.0f);       // tapia del jardin del litoral
// anchos (compactos): rio, canales, calles
constexpr float kRiverHalf = 18.0f, kCanalHalf = 7.0f;
constexpr float kMainW = 11.0f, kRoadW = 8.0f;
// ciudad baja
constexpr float kMainX = S1(450.0f);        // Tori, la calle mayor (N-S)
constexpr float kKandaZ = S1(-520.0f), kNihonbashiZ = S1(-150.0f), kDockX = S1(600.0f);
constexpr float kAsakusaX = S1(640.0f), kRyogokuZ = S1(-290.0f), kEitaiZ = S1(330.0f);
const vec2 kPlazaHalf(34.0f, 30.0f);
const vec2 kPlaza(S1(790.0f) - kRiverHalf - kPlazaHalf.x - 2.0f, S1(-290.0f));  // hirokoji de Ryogoku, en la orilla
const vec2 kSurugaA = S(725.0f, -465.0f), kSurugaB = S(460.0f, -282.0f);  // apunta al torreon y al Fuji
const vec2 kTsukuda = S(690.0f, 660.0f), kTsukudaHalf(38.0f, 23.0f);
const vec2 kBatteries[2] = {S(230.0f, 730.0f), S(450.0f, 800.0f)};
constexpr float kBatteryHalf = 22.0f;
const vec2 kLogPonds[2] = {S(1015.0f, 60.0f), S(1015.0f, 250.0f)};
const vec2 kLogPondHalf(26.0f, 34.0f);
// Costa curva (de oeste a este, el mar al sur). Entre kQuayX0 y kQuayX1 la ciudad baja acaba en un
// malecon de piedra; al oeste, la meseta cae en acantilado sobre una playa; al este, playa de Fukagawa.
const std::vector<vec2> kCoast = S({{-900, 700}, {-640, 640}, {-420, 602}, {-230, 576}, {-60, 560}, {120, 550}, {300, 536},
                                    {470, 532}, {640, 546}, {760, 572}, {850, 606}, {960, 648}, {1080, 700}, {1250, 760}});
constexpr float kQuayX0 = S1(290.0f), kQuayX1 = S1(790.0f);
// Borde de la meseta (yamanote) sobre la ciudad baja, de norte a sur y luego al oeste: la meseta queda
// a la izquierda del sentido de avance
const std::vector<vec2> kBluff = S({{330, -1500}, {290, -1200}, {262, -1000}, {252, -800}, {240, -640}, {258, -470}, {245, -330},
                                    {262, -180}, {250, -20},  {262, 120},  {250, 250},  {190, 312}, {60, 324},   {-120, 334},
                                    {-330, 320}, {-560, 334}, {-800, 312}});
// Cuestas (zaka) que bajan el talud hacia el este: escalinata de piedra o rampa, con casas escalonadas
struct Zaka {
    float z;
    bool stairs;
    const char* name;
};
const Zaka kZakas[] = {{S1(-430.0f), false, "Kudan-zaka"}, {S1(-300.0f), true, "Otoko-zaka"}, {S1(236.0f), true, "Shio-zaka"}};
// Callejones de escaleras (roji) que trepan el talud entre las cuestas grandes: estrechos, con tramos
// cortos, rellanos con farol y casas pegadas. z en el talud este; x en el talud sur (bajan a la playa).
const float kAlleyStairsZ[] = {S1(-650.0f), S1(-362.0f), S1(-225.0f), S1(38.0f), S1(138.0f)};
const float kAlleyStairsX[] = {S1(-60.0f), S1(-250.0f), S1(-450.0f)};
// Valles (tani) que cortan la meseta: cabecera -> boca; la cota del fondo es relativa a la meseta (cabecera)
// y absoluta en la boca
struct Valley {
    std::vector<vec2> pts;
    float halfW, headDrop, mouth;
};

struct Gate {
    vec2 n;          // normal exterior del lado
    float off;       // posicion a lo largo del lado
    float gap = 0;   // semiancho del hueco (0 = el de la llamada)
};
// Puertas del recinto: Ote-mon (este, hacia la ciudad), sur, norte (hacia la colina) y oeste
const Gate kOuterGates[4] = {{{1, 0}, kOteZ}, {{-1, 0}, 0.0f}, {{0, 1}, S1(40.0f)}, {{0, -1}, kNorthGateX}};
// Honmaru: la escalinata del palacio (este) y la puerta norte. El foso interior no tiene lado este: la
// escalinata sube directamente desde el recinto
const Gate kHonGates[2] = {{{1, 0}, 0.0f, kStairHalfW + 1.0f}, {{0, -1}, 18.0f}};
const Gate kHonMoatGates[2] = {{{1, 0}, 0.0f, 66.0f}, {{0, -1}, 18.0f}};

vec2 perp(vec2 v) { return {-v.y, v.x}; }
float yawFacing(vec2 dir) { return std::atan2(dir.x, dir.y); }   // eje +Z local -> dir
vec2 rot(vec2 v, float yaw) {  // giro de un vector local (x, z) por yaw (convencion de las instancias)
    const float c = std::cos(yaw), s = std::sin(yaw);
    return {v.x * c + v.y * s, -v.x * s + v.y * c};
}
// Centro y semiejes de un lado de un rectangulo (centro c, semiejes h) con normal n
void side(vec2 c, vec2 h, vec2 n, vec2& mid, vec2& along, float& halfLen) {
    mid = c + n * (n.x != 0.0f ? h.x : h.y);
    along = perp(n);
    halfLen = n.x != 0.0f ? h.y : h.x;
}

// Anillo rectangular (achaflanado) partido en tramos por las puertas
std::vector<std::vector<vec2>> ringPieces(vec2 c, vec2 h, const Gate* gates, int ng, float gapHalf) {
    const float ch = 4.0f;
    std::vector<vec2> loop = {{h.x - ch, -h.y}, {h.x, -h.y + ch}, {h.x, h.y - ch}, {h.x - ch, h.y},
                              {-h.x + ch, h.y}, {-h.x, h.y - ch}, {-h.x, -h.y + ch}, {-h.x + ch, -h.y}};
    loop.push_back(loop[0]);
    std::vector<float> acc(loop.size(), 0.0f);
    for (size_t i = 1; i < loop.size(); ++i) acc[i] = acc[i - 1] + glm::length(loop[i] - loop[i - 1]);
    const float total = acc.back();
    auto at = [&](float s) {
        s = std::fmod(s + total, total);
        for (size_t i = 1; i < loop.size(); ++i)
            if (s <= acc[i]) return glm::mix(loop[i - 1], loop[i], (s - acc[i - 1]) / std::max(acc[i] - acc[i - 1], 1e-3f));
        return loop.back();
    };
    auto param = [&](vec2 p) {  // longitud de arco del punto del anillo mas cercano
        float best = 1e30f, bs = 0.0f;
        for (size_t i = 1; i < loop.size(); ++i) {
            const vec2 a = loop[i - 1], b = loop[i];
            const float t = glm::clamp(glm::dot(p - a, b - a) / glm::dot(b - a, b - a), 0.0f, 1.0f);
            const float d = glm::length(a + (b - a) * t - p);
            if (d < best) best = d, bs = acc[i - 1] + t * (acc[i] - acc[i - 1]);
        }
        return bs;
    };
    std::vector<std::pair<float, float>> gs;  // (posicion en el anillo, semiancho del hueco)
    for (int i = 0; i < ng; ++i) {
        const vec2 p = gates[i].n * (gates[i].n.x != 0.0f ? h.x : h.y) + perp(gates[i].n) * gates[i].off;
        gs.push_back({param(p), gates[i].gap > 0.0f ? gates[i].gap : gapHalf});
    }
    std::sort(gs.begin(), gs.end());
    std::vector<std::vector<vec2>> out;
    for (size_t i = 0; i < gs.size(); ++i) {
        const float s0 = gs[i].first + gs[i].second;
        const float s1 = (i + 1 < gs.size() ? gs[i + 1].first : gs[0].first + total) - (i + 1 < gs.size() ? gs[i + 1].second : gs[0].second);
        if (s1 <= s0) continue;
        std::vector<vec2> piece{c + at(s0)};
        for (size_t k = 0; k + 1 < loop.size(); ++k) {
            for (float wrap : {0.0f, total}) {
                const float sk = acc[k] + wrap;
                if (sk > s0 && sk < s1) piece.push_back(c + loop[k]);
            }
        }
        std::sort(piece.begin() + 1, piece.end(), [&](vec2 a, vec2 b) {
            auto sp = [&](vec2 p) { float s = param(p - c); return s < s0 ? s + total : s; };
            return sp(a) < sp(b);
        });
        piece.push_back(c + at(s1));
        out.push_back(piece);
    }
    return out;
}

float segDist(vec2 p, vec2 a, vec2 b) {
    const vec2 ab = b - a;
    const float t = glm::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
    return glm::length(a + ab * t - p);
}

// Distancia a una polilinea: con signo (positivo a la izquierda del avance, perp(d)) y parametro 0..1
struct PolyHit {
    float dist, signedDist, t;
};
PolyHit polyDist(vec2 p, const std::vector<vec2>& pts) {
    float total = 0.0f;
    for (size_t i = 0; i + 1 < pts.size(); ++i) total += glm::length(pts[i + 1] - pts[i]);
    float best = 1e30f, bestAcc = 0.0f, sgn = 1.0f, acc = 0.0f;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const vec2 a = pts[i], ab = pts[i + 1] - a;
        const float len = std::max(glm::length(ab), 1e-4f);
        const float t = glm::clamp(glm::dot(p - a, ab) / (len * len), 0.0f, 1.0f);
        const vec2 q = a + ab * t;
        const float d = glm::length(p - q);
        if (d < best - 1e-3f) {
            best = d;
            bestAcc = acc + t * len;
            sgn = glm::dot(p - q, perp(ab / len)) >= 0.0f ? 1.0f : -1.0f;
        }
        acc += len;
    }
    return {best, sgn * best, total > 0.0f ? bestAcc / total : 0.0f};
}
float sdBox(vec2 p, vec2 h) {
    const vec2 d = glm::abs(p) - h;
    return glm::length(glm::max(d, vec2(0.0f))) + std::min(std::max(d.x, d.y), 0.0f);
}
// x del borde de la meseta a la altura z (tramo norte-sur)
float bluffX(float z) {
    for (size_t i = 0; i + 1 < kBluff.size(); ++i) {
        const vec2 a = kBluff[i], b = kBluff[i + 1];
        if ((z - a.y) * (z - b.y) <= 0.0f && std::abs(b.y - a.y) > 1.0f) return glm::mix(a.x, b.x, (z - a.y) / (b.y - a.y));
    }
    return S1(250.0f);
}
// z de la linea de costa a la abscisa x
float coastZ(float x) {
    for (size_t i = 0; i + 1 < kCoast.size(); ++i) {
        const vec2 a = kCoast[i], b = kCoast[i + 1];
        if (x >= a.x && x <= b.x) return glm::mix(a.y, b.y, (x - a.x) / (b.x - a.x));
    }
    return x < kCoast.front().x ? kCoast.front().y : kCoast.back().y;
}

// ---- trazado curvo: calles, canales y rio dejan de ser rectas de regla ----
// Polilinea doblada de a a b: un arco (amp > 0 hacia perp(b - a)) con una ondulacion encima; los
// extremos quedan fijos y el arranque sale casi recto (los cruces con otras calles quedan en angulo)
std::vector<vec2> bendPath(vec2 a, vec2 b, float amp, float seed, float step = 12.0f) {
    const float len = glm::length(b - a);
    const vec2 d = (b - a) / std::max(len, 1e-3f), n = perp(d);
    const int k = std::max(2, int(std::ceil(len / step)));
    std::vector<vec2> out;
    for (int i = 0; i <= k; ++i) {
        const float t = float(i) / float(k);
        const float o = amp * std::sin(kPi * t) * (0.72f + 0.28f * std::sin(kPi * 3.0f * t + seed));
        out.push_back(a + (b - a) * t + n * o);
    }
    return out;
}
// Suavizado de Chaikin (conserva los extremos)
std::vector<vec2> smoothPath(std::vector<vec2> p, int iters) {
    for (int it = 0; it < iters; ++it) {
        std::vector<vec2> q{p.front()};
        for (size_t i = 0; i + 1 < p.size(); ++i) {
            if (i > 0) q.push_back(glm::mix(p[i], p[i + 1], 0.25f));
            if (i + 2 < p.size()) q.push_back(glm::mix(p[i], p[i + 1], 0.75f));
        }
        q.push_back(p.back());
        p = std::move(q);
    }
    return p;
}
// Punto de la polilinea mas cercano a p (y su tangente)
vec2 nearestOn(const std::vector<vec2>& pts, vec2 p, vec2* tangent = nullptr) {
    float best = 1e30f;
    vec2 bq = pts.front(), bt(1, 0);
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const vec2 a = pts[i], ab = pts[i + 1] - a;
        const float l2 = std::max(glm::dot(ab, ab), 1e-6f);
        const vec2 q = a + ab * glm::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f);
        const float d = glm::length(p - q);
        if (d < best) best = d, bq = q, bt = ab / std::sqrt(l2);
    }
    if (tangent) *tangent = bt;
    return bq;
}
// z de una polilinea que avanza en x, en la abscisa x (y x en la cota z)
float zOn(const std::vector<vec2>& pts, float x) {
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const vec2 a = pts[i], b = pts[i + 1];
        if ((x - a.x) * (x - b.x) <= 0.0f && std::abs(b.x - a.x) > 1e-4f) return glm::mix(a.y, b.y, (x - a.x) / (b.x - a.x));
    }
    return std::abs(x - pts.front().x) < std::abs(x - pts.back().x) ? pts.front().y : pts.back().y;
}
float xOn(const std::vector<vec2>& pts, float z) {
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const vec2 a = pts[i], b = pts[i + 1];
        if ((z - a.y) * (z - b.y) <= 0.0f && std::abs(b.y - a.y) > 1e-4f) return glm::mix(a.x, b.x, (z - a.y) / (b.y - a.y));
    }
    return std::abs(z - pts.front().y) < std::abs(z - pts.back().y) ? pts.front().x : pts.back().x;
}
// Cruce de dos polilineas (el primero); false si no se cortan
bool crossPaths(const std::vector<vec2>& a, const std::vector<vec2>& b, vec2& hit) {
    for (size_t i = 0; i + 1 < a.size(); ++i)
        for (size_t j = 0; j + 1 < b.size(); ++j) {
            const vec2 p = a[i], r = a[i + 1] - p, q = b[j], s = b[j + 1] - q;
            const float den = r.x * s.y - r.y * s.x;
            if (std::abs(den) < 1e-6f) continue;
            const float t = ((q.x - p.x) * s.y - (q.y - p.y) * s.x) / den, u = ((q.x - p.x) * r.y - (q.y - p.y) * r.x) / den;
            if (t >= 0.0f && t <= 1.0f && u >= 0.0f && u <= 1.0f) {
                hit = p + r * t;
                return true;
            }
        }
    return false;
}
// Recorre una polilinea a paso fijo: fn(punto, direccion)
template <class F>
void walkPath(const std::vector<vec2>& pts, float start, float step, F&& fn) {
    float next = start, acc = 0.0f;
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        const vec2 a = pts[i], b = pts[i + 1];
        const float len = glm::length(b - a);
        if (len < 1e-4f) continue;
        const vec2 d = (b - a) / len;
        while (next <= acc + len) {
            fn(a + d * (next - acc), d);
            next += step;
        }
        acc += len;
    }
}
} // namespace

// =====================================================================================
// Relieve de la ciudad: meseta ondulada con valles, talud, ciudad baja con lomas suaves, colina
// del santuario y costa curva. Es una funcion pura (la llama el terreno desde varios hilos).
// =====================================================================================
struct EdoRelief {
    Noise noise{0xED0u};
    float lp = 20.0f, hill = 34.0f;
    struct ReliefCanal {
        std::vector<vec2> pts;
        float half;
        vec2 lo, hi;  // caja (con el margen de la orilla) para descartar rapido
    };
    std::vector<ReliefCanal> canals;
    std::vector<Valley> valleys;

    float n(vec2 l, float scale, float off) const { return noise.fbm(double(l.x) / scale + off, double(l.y) / scale - off * 0.7, 3); }

    float plateau(vec2 l) const {
        float h = lp + 3.2f * n(l, 300.0f, 0.0f) + 1.3f * n(l, 90.0f, 3.0f);
        for (const Valley& v : valleys) {
            const PolyHit hit = polyDist(l, v.pts);
            if (hit.dist > v.halfW) continue;
            const float floor = glm::mix(lp - v.headDrop, v.mouth, hit.t) + 0.6f * n(l, 40.0f, 5.0f);
            h = std::min(h, glm::mix(floor, h, smoothstep(0.22f, 1.0f, hit.dist / v.halfW)));
        }
        // el castillo y la calle de su foso: llanos
        const float wc = 1.0f - smoothstep(0.0f, 60.0f, sdBox(l, kInnerHalf + vec2(2.0f * kOuterMoatC + 24.0f)));
        return glm::mix(h, lp, wc);
    }
    float lowland(vec2 l, float fromBluff) const {
        float h = 3.6f + 2.4f * n(l, 150.0f, 7.0f) + 0.8f * n(l, 48.0f, 11.0f) + 4.0f * (1.0f - smoothstep(0.0f, 120.0f, fromBluff));
        // lomas: Atago (con su santuario arriba), Matsuchi junto al rio, la de Kanda y dos en la orilla este
        // (mas altas y de laderas mas cortas que en el primer trazado: cuestas mas pronunciadas)
        const struct { vec2 c; float r, h; } knolls[] = {{S(530.0f, 185.0f), 32.0f, 13.0f}, {S(737.0f, -655.0f), 15.0f, 8.0f},
                                                        {S(372.0f, -330.0f), 27.0f, 8.0f}, {S(690.0f, 110.0f), 25.0f, 5.5f},
                                                        {S(1000.0f, -330.0f), 32.0f, 6.5f}, {S(1010.0f, 420.0f), 24.0f, 4.5f}};
        for (const auto& k : knolls) h += k.h * (1.0f - smoothstep(0.3f, 1.0f, glm::length(l - k.c) / k.r + 0.05f * n(l, 20.0f, 13.0f)));
        // junto a canales y rio, la orilla queda a la cota de los muelles
        for (const ReliefCanal& c : canals) {
            if (l.x < c.lo.x || l.y < c.lo.y || l.x > c.hi.x || l.y > c.hi.y) continue;
            const float d = polyDist(l, c.pts).dist;
            if (d < c.half + 34.0f) h = glm::mix(h, 3.2f, 1.0f - smoothstep(c.half + 6.0f, c.half + 34.0f, d));
        }
        return std::max(h, 1.6f);
    }
    float city(vec2 l) const {
        const vec2 lw = l + 14.0f * vec2(n(l, 70.0f, 21.0f), n(l, 70.0f, 29.0f));
        const float sd = polyDist(lw, kBluff).signedDist;  // > 0: meseta
        // talud estrecho (la meseta cae 15-20 m en ~35 m): cuestas y escaleras empinadas
        const float halfW = 17.0f + 7.0f * n(l, 200.0f, 33.0f);
        const float t = smoothstep(-halfW, halfW, sd);
        float h = t >= 1.0f ? plateau(l) : t <= 0.0f ? lowland(l, -sd - halfW) : glm::mix(lowland(l, std::max(-sd - halfW, 0.0f)), plateau(l), t);
        // colina del santuario: cima llana y laderas redondeadas
        const float e = glm::length((l - kHill) / kHillHalf) + 0.06f * n(l, 40.0f, 41.0f);
        h = std::max(h, 3.0f + (hill - 3.0f) * (1.0f - smoothstep(1.0f, 1.75f, e)));
        // costa: malecon frente a la ciudad baja, playa y acantilado en el resto
        const float quay = smoothstep(kQuayX0 - 20.0f, kQuayX0 + 10.0f, l.x) * (1.0f - smoothstep(kQuayX1 - 5.0f, kQuayX1 + 15.0f, l.x));
        const vec2 cw = l + (1.0f - quay) * 24.0f * vec2(n(l, 120.0f, 61.0f), n(l, 120.0f, 67.0f));
        const float sea = polyDist(cw, kCoast).signedDist;  // > 0: mar
        const float beachW = glm::mix(32.0f, 2.0f, quay);
        if (sea > -beachW) {
            const float edge = glm::mix(0.8f, h, quay);
            if (sea <= 0.0f) {
                h = glm::mix(h, edge, smoothstep(-beachW, 0.0f, sea));
            } else {
                const float shelf = glm::mix(0.3f, -2.8f, quay);
                h = std::min(glm::mix(edge, shelf, smoothstep(0.0f, glm::mix(12.0f, 2.5f, quay), sea)),
                             glm::mix(shelf, -9.0f, smoothstep(8.0f, 190.0f, sea)));
            }
        }
        // isla de Tsukuda (pescadores)
        const float ei = glm::length((l - kTsukuda) / kTsukudaHalf) + 0.12f * n(l, 30.0f, 51.0f);
        h = glm::mix(h, 2.3f + 0.3f * n(l, 25.0f, 53.0f), 1.0f - smoothstep(0.85f, 1.1f, ei));
        return h;
    }
    float at(vec2 l, float natural) const {
        const float w = 1.0f - smoothstep(0.0f, 180.0f, sdBox(l - S(250.0f, -250.0f), S(1050.0f, 1250.0f)));
        return w <= 0.0f ? natural : glm::mix(natural, city(l), w);
    }
};

// =====================================================================================
// Relieve y agua
// =====================================================================================
void EdoCity::plan(const TerrainGenerator& gen, LandmarkSet& set) {
    auto hAt = [&](vec2 l) { const vec2 w = W(l); return gen.height(w.x, w.y); };
    if (const char* dir = std::getenv("HZ_EDO_DUMP")) {  // relieve natural (antes de los parajes)
        if (FILE* f = std::fopen((std::string(dir) + "/edo_nat.bin").c_str(), "wb")) {
            for (float z = -2400.0f; z < 2000.0f; z += 8.0f)
                for (float x = -1800.0f; x < 2200.0f; x += 8.0f) {
                    const float h = hAt({x, z});
                    std::fwrite(&h, 4, 1, f);
                }
            std::fclose(f);
        }
    }
    float sum = 0.0f;
    int n = 0;
    for (float x = -224.0f; x <= 224.0f; x += 16.0f)
        for (float z = -192.0f; z <= 192.0f; z += 16.0f) sum += hAt({x, z}), ++n;
    // la meseta se eleva 6 m sobre el terreno medido: talud, cuestas y valles mas pronunciados
    m_lp = std::round(glm::clamp(sum / float(n) + 6.0f, 14.0f, 36.0f));
    m_li = m_lp + 5.0f;
    m_lh = m_li + kHonRise;
    m_lw = m_lp - 2.5f;
    m_hill = m_lp + 22.0f;

    // rio Sumida y canales (al nivel del mar), estrechos y curvos: el rio serpentea (meandros marcados y
    // suavizados) y cada canal hace un arco con una ondulacion; ninguno es una recta de regla
    {
        const std::vector<vec2> river = smoothPath(S({{800, -1450}, {752, -1180}, {840, -900}, {762, -640}, {818, -440}, {790, -290},
                                                      {754, -150}, {818, 40}, {768, 280}, {814, 470}, {792, 660}}),
                                                   3);
        const auto kanda = bendPath({S1(300), kKandaZ}, {xOn(river, kKandaZ), kKandaZ}, 8.0f, 1.0f);
        const auto nihon = bendPath({S1(300), kNihonbashiZ}, {xOn(river, kNihonbashiZ), kNihonbashiZ}, -7.0f, 2.5f);
        const auto dock = bendPath({kDockX, zOn(nihon, kDockX)}, {kDockX, S1(545)}, 9.0f, 4.0f);
        const auto tate = bendPath({xOn(river, S1(-120)), S1(-120)}, S(1080, -120), 6.0f, 0.7f);
        const auto wood = bendPath({S1(960), zOn(tate, S1(960))}, S(960, 640), -8.0f, 5.5f);
        m_canals = {
            {river, kRiverHalf, true},
            {kanda, kCanalHalf, false},  // Kanda: separa Asakusa del centro
            {nihon, kCanalHalf, false},  // Nihonbashi
            {dock, kCanalHalf, false},   // canal de los almacenes
            {tate, kCanalHalf, false},   // Tatekawa (orilla este)
            {wood, kCanalHalf, false},   // canal de la madera
        };
    }
    auto relief = std::make_shared<EdoRelief>();
    relief->lp = m_lp;
    relief->hill = m_hill;
    for (const Canal& c : m_canals) {
        vec2 lo(1e30f), hi(-1e30f);
        for (vec2 p : c.pts) lo = glm::min(lo, p), hi = glm::max(hi, p);
        relief->canals.push_back({c.pts, c.halfTop, lo - vec2(c.halfTop + 36.0f), hi + vec2(c.halfTop + 36.0f)});
    }
    relief->valleys = {
        {S({{-430, -300}, {-260, -340}, {-140, -430}, {-90, -530}, {-90, -600}}), 27.0f, 2.5f, m_lp - 10.0f},        // Yanaka: baja al estanque
        {S({{-90, -600}, {-30, -700}, {110, -760}, {250, -795}}), 29.0f, 10.0f, 6.0f},                       // del estanque a la ciudad
        {S({{-560, 30}, {-430, -10}, {-330, 70}, {-260, 170}, {-170, 262}, {-110, 345}}), 25.0f, 2.0f, 6.0f},  // valle del oeste
    };
    m_relief = relief;
    {
        LmCustom c;
        c.min = W(S(-1020.0f, -1720.0f));
        c.max = W(S(1520.0f, 1220.0f));
        c.fn = [relief](vec2 p, float natural, float) {
            return relief->at(p - vec2(float(kOriginX), float(kOriginZ)), natural);
        };
        set.add(std::move(c));
    }
    auto city = [&](vec2 l) { return relief->city(l); };

    auto rect = [&](vec2 c, vec2 h, float level, float falloff, float keep, float rotation = 0.0f, float grade = 0.0f,
                    bool landOnly = true) {
        LmRect r;
        r.center = W(c);
        r.half = h;
        r.level = level;
        r.falloff = falloff;
        r.keepDetail = keep;
        r.rotation = rotation;
        r.grade = grade;
        r.landOnly = landOnly;
        set.add(r);
    };
    // rampa recta de a (cota ya) a b (cota yb)
    auto ramp = [&](vec2 a, vec2 b, float halfW, float ya, float yb, float falloff) {
        const vec2 d = b - a;
        const float len = glm::length(d);
        rect((a + b) * 0.5f, {len * 0.5f, halfW}, (ya + yb) * 0.5f, falloff, 0.0f, std::atan2(d.y, d.x), (yb - ya) / len);
    };
    // recinto y honmaru
    rect({0, 0}, kInnerHalf, m_li, 2.5f, 0.0f);
    rect(kHonmaru, kHonHalf, m_lh, 2.5f, 0.0f);
    // rampas de las puertas sobre el foso exterior (meseta -> recinto) ...
    for (const Gate& g : kOuterGates) {
        const float R = g.n.x != 0.0f ? kInnerHalf.x : kInnerHalf.y;
        const vec2 c = g.n * (R + kOuterMoatC) + perp(g.n) * g.off;
        rect(c, {kOuterMoatC + 6.0f, 7.0f}, (m_li + m_lp) * 0.5f, 1.0f, 0.0f, std::atan2(g.n.y, g.n.x), (m_lp - m_li) / (2.0f * kOuterMoatC + 12.0f));
    }
    // ... la puerta norte del honmaru, en una trinchera entre muros de piedra (20 m en 50 m) ...
    {
        const Gate& g = kHonGates[1];
        const vec2 c = kHonmaru + g.n * (kHonHalf.y + kTrenchC) + perp(g.n) * g.off;
        rect(c, {kTrenchLen * 0.5f, 6.0f}, (m_lh + m_li) * 0.5f, 1.0f, 0.0f, std::atan2(g.n.y, g.n.x), (m_li - m_lh) / kTrenchLen);
    }
    // cuesta de Ote: de la puerta este baja a la ciudad (72 m)
    ramp({kOteX0, kOteZ}, {kOteX0 + 56.0f, kOteZ}, 7.0f, m_lp, city({kOteX0 + 56.0f, kOteZ}), 2.0f);
    // escalinata del tunel de torii: de la ciudad baja a la cima de la colina
    {
        const float x0 = kHill.x + kHillHalf.x;
        ramp({x0, kStairZ}, {kStairX1, kStairZ}, 3.6f, m_hill, city({kStairX1, kStairZ}), 5.0f);
    }
    // cuesta norte (Kitazaka): de la puerta norte del castillo a la colina
    {
        const float z0 = -kInnerHalf.y - 2.0f * kOuterMoatC - 10.0f, z1 = kHill.y + kHillHalf.y;
        ramp({kNorthGateX, z0}, {kNorthGateX, z1}, 5.0f, m_lp, m_hill, 3.0f);
    }
    // Escalinatas. El terreno solo tiene un vertice cada 8 m: bajo las escaleras de barrio se allana una
    // rampa plana y ancha (los peldanos, con tramos mas empinados y rellanos, quedan siempre por encima);
    // la del palacio es un bloque macizo de piedra sobre el recinto llano, sin tocar el terreno.
    m_stairs.clear();
    auto stairway = [&](vec2 a, vec2 b, float halfW, float ya, float yb, int flights, float landing, float parapet, bool grand,
                        float falloff) {
        if (ya > yb) std::swap(a, b), std::swap(ya, yb);  // de abajo arriba
        const float len = glm::length(b - a);
        const float run = (len - float(flights - 1) * landing) / float(flights);
        if (!grand) ramp(a, b, halfW + 7.0f, ya, yb, falloff + 5.0f);
        m_stairs.push_back({a, b, halfW, ya, yb, run, flights, landing, parapet, grand});
    };
    // cuestas del talud (zaka): Kudan-zaka es una rampa; las otras, escalinatas de piedra con rellanos
    for (const Zaka& zk : kZakas) {
        const float xb = bluffX(zk.z);
        const vec2 a(xb - 46.0f, zk.z), b(xb + 46.0f, zk.z);
        if (zk.stairs) stairway(a, b, 3.0f, city(a), city(b), 5, 4.0f, 0.7f, false, 3.0f);
        else ramp(a, b, 4.5f, city(a), city(b), 3.0f);
    }
    // la gran escalinata del palacio: cuatro tramos con tres rellanos, del recinto al honmaru
    {
        const float xTop = kHonmaru.x + kHonHalf.x, run = float(kFlights) * kFlightRun + float(kFlights - 1) * kLanding;
        stairway({xTop + run, kHonmaru.y}, {xTop, kHonmaru.y}, kStairHalfW, m_li, m_lh, kFlights, kLanding, 1.1f, true, 1.0f);
    }
    // escaleras de barrio: a la cima de Atago, a los valles de Yanaka y del oeste, a la loma de Kanda
    auto localStair = [&](vec2 a, vec2 b, float halfW, int flights, float landing) {
        stairway(a, b, halfW, city(a), city(b), flights, landing, 0.0f, false, 2.0f);
    };
    localStair(S(530, 252), S(530, 196), 2.4f, 4, 2.6f);
    localStair(S(-167, -341), S(-195, -379), 2.6f, 3, 2.6f);
    localStair(S(-338, 150), S(-300, 123), 2.6f, 3, 2.6f);
    localStair(S(372, -268), S(372, -310), 2.2f, 3, 2.4f);
    // callejones de escaleras por el talud: de la ciudad baja a la meseta, estrechos (3 m) y con muchos
    // tramos cortos; en el talud sur bajan a la playa de los pescadores
    m_alleyStairs = u32(m_stairs.size());
    for (float z : kAlleyStairsZ) {
        const float xb = bluffX(z);
        // delante del castillo la meseta es estrecha: la escalera acaba en la calle del foso, no dentro
        const float moatR = 2.0f * kOuterMoatC + 14.0f;
        const float top = std::abs(z) < kInnerHalf.y + moatR ? std::max(xb - 30.0f, kInnerHalf.x + moatR) : xb - 30.0f;
        const vec2 a(xb + 34.0f, z), b(top, z);
        const float rise = std::abs(city(b) - city(a));
        localStair(a, b, 1.5f, std::max(3, int(rise / 3.2f)), 2.2f);
    }
    for (float x : kAlleyStairsX) {
        const PolyHit hit = polyDist(vec2(x, S1(320.0f)), kBluff);
        const float zb = S1(320.0f) + hit.signedDist;  // el talud sur corre casi en x (hacia el oeste): la meseta, al norte
        const vec2 a(x, zb + 34.0f), b(x, zb - 30.0f);
        const float rise = std::abs(city(b) - city(a));
        if (rise > 3.0f) localStair(a, b, 1.5f, std::max(3, int(rise / 3.2f)), 2.2f);
    }
    // islas: dos baterias (daiba, fuertes cuadrados de piedra) en la bahia
    for (vec2 b : kBatteries) rect(b, vec2(kBatteryHalf), 2.6f, 3.0f, 0.0f, 0.0f, 0.0f, false);
    // estanques de la madera de Fukagawa
    for (vec2 p : kLogPonds) {
        rect(p, kLogPondHalf, -2.5f, 1.5f, 0.0f);
        WaterBody w;
        w.min = W(p - kLogPondHalf - vec2(2.0f));
        w.max = W(p + kLogPondHalf + vec2(2.0f));
        w.level = 0.02f;
        w.depth = 2.5f;
        w.tint = vec3(0.08f, 0.12f, 0.09f);
        set.addWater(w);
    }

    // fosos: anillo exterior (36 m) e interior (20 m, sin lado este), con calzadas en las puertas
    auto channel = [&](const std::vector<vec2>& pts, float halfFloor, float halfTop, float floor) {
        LmChannel c;
        for (vec2 p : pts) c.points.push_back(W(p));
        c.halfFloor = halfFloor;
        c.halfTop = halfTop;
        c.floor = floor;
        c.wallNoise = 0.0f;
        c.taper = 0.01f;
        set.add(c);
    };
    for (const auto& piece : ringPieces({0, 0}, kInnerHalf + vec2(kOuterMoatC), kOuterGates, 4, 9.0f))
        channel(piece, kOuterMoatC - 2.0f, kOuterMoatC, m_lw - 3.5f);
    for (const auto& piece : ringPieces(kHonmaru, kHonHalf + vec2(kInnerMoatC), kHonMoatGates, 2, 8.0f))
        channel(piece, kInnerMoatC - 2.0f, kInnerMoatC, m_lw - 3.0f);
    {
        WaterBody w;
        w.min = W(-kInnerHalf - vec2(2.0f * kOuterMoatC + 0.5f));  // hasta debajo del muro de fuera, no mas
        w.max = W(kInnerHalf + vec2(2.0f * kOuterMoatC + 0.5f));
        w.level = m_lw;
        w.depth = 3.5f;
        w.tint = vec3(0.05f, 0.13f, 0.08f);
        set.addWater(w);
    }
    for (const Canal& c : m_canals) {
        LmChannel ch;
        for (vec2 p : c.pts) ch.points.push_back(W(p));
        ch.halfTop = c.halfTop;
        ch.halfFloor = c.halfTop - (c.river ? 6.0f : 1.5f);
        ch.floor = c.river ? -9.0f : -6.0f;  // hondos: agua oscura
        ch.wallNoise = c.river ? 2.0f : 0.0f;
        ch.taper = 0.01f;
        set.add(ch);
        for (size_t i = 0; i + 1 < c.pts.size(); i += 4) {  // una caja de agua por cada cuatro tramos
            vec2 lo(1e30f), hi(-1e30f);
            for (size_t k = i; k <= std::min(i + 4, c.pts.size() - 1); ++k) lo = glm::min(lo, c.pts[k]), hi = glm::max(hi, c.pts[k]);
            WaterBody w;
            w.min = W(lo - vec2(c.halfTop + 4.0f));
            w.max = W(hi + vec2(c.halfTop + 4.0f));
            w.level = 0.02f;
            w.depth = c.river ? 9.0f : 6.0f;
            w.tint = c.river ? vec3(0.06f, 0.13f, 0.14f) : vec3(0.06f, 0.12f, 0.10f);
            set.addWater(w);
        }
    }
    // estanque de Shinobazu (al fondo del valle de Yanaka) con la isla de Benten, y el del jardin del litoral
    auto pond = [&](vec2 c, vec2 r, float level, vec2 island) {
        LmBasin b;
        b.center = W(c);
        b.radii = r;
        b.level = level;
        b.depth = 2.0f;
        b.bankSlope = 0.12f;
        set.add(b);
        if (island.x > 0.0f) rect(c, island, level + 0.6f, 3.0f, 0.0f);
        WaterBody w;
        w.min = W(c - r * 1.25f);
        w.max = W(c + r * 1.25f);
        w.level = level - 0.25f;
        w.depth = 2.0f;
        w.tint = vec3(0.07f, 0.14f, 0.09f);
        set.addWater(w);
    };
    m_shinobazuLevel = city(kShinobazu) - 0.6f;
    m_gardenLevel = city(kGardenPond) - 0.6f;
    pond(kShinobazu, kShinobazuR, m_shinobazuLevel, {12.0f, 9.0f});
    pond(kGardenPond, kGardenPondR, m_gardenLevel, {9.0f, 7.0f});
    set.addZone({W(S(380.0f, -120.0f)), S1(950.0f), kLmCity});
    m_reserved.clear();

    // puntos del recorrido (vista, objetivo, altura sobre el suelo)
    m_pois = {
        {"Edo: Surugacho, la calle que mira al torreon y al Fuji", W(kSurugaA + vec2(-2.4f, 2.4f)), W(kKeep), 6.0f},
        {"Edo: el castillo desde lo alto de la cuesta de Ote", W({kOteX0 + 14.0f, kOteZ + 4.0f}), W(kKeep), 2.0f},
        {"Edo: el puente de Nihonbashi y el mercado de pescado", W({kMainX + 6.0f, kNihonbashiZ + 52.0f}), W({kMainX, kNihonbashiZ - 60.0f}), 4.0f},
        {"Edo: el tunel de torii de la colina", W({kStairX1 - 30.0f, kStairZ}), W({kShrine.x, kStairZ}), 2.0f},
        {"Edo: la plaza de los teatros desde el puente de Ryogoku", W({S1(790), kRyogokuZ + 2.0f}), W({S1(665), kRyogokuZ + 10.0f}), 9.0f},
        {"Edo: vista general desde la bahia", W(S(620, 820)), W(S(300, -150)), 70.0f},
        {"Edo: la gran escalinata del palacio", W({kHonmaru.x + kHonHalf.x + 75.0f, kHonmaru.y + 3.0f}), W({kPalace.x, kHonmaru.y}), 2.0f},
        {"Edo: Otoko-zaka, la escalinata del talud", W({bluffX(-300.0f) + 70.0f, -297.0f}), W({bluffX(-300.0f) - 60.0f, -300.0f}), 2.0f},
        {"Edo: la costa y el malecon", W(S(250, 600)), W(S(600, 480)), 14.0f},
    };
    HZ_INFO("Edo: meseta %.0f m, recinto %.0f, honmaru %.0f, fosos %.0f, colina %.0f", m_lp, m_li, m_lh, m_lw, m_hill);
}

// =====================================================================================
// Colocacion
// =====================================================================================
void EdoCity::add(MeshId mesh, MeshId lod, vec2 p, float yaw, float y, float scale, vec3 tint, float lodDist, bool shadow) {
    m_items.push_back({mesh, lod, p, yaw, scale, y, packTint(tint), lodDist, shadow});
}

u32 EdoCity::packTint(vec3 tint) const {
    u32 col = packColorRGBA8(vec4(tint, 0.85f));
    if (m_paintRoof >= 0) {  // instancia pintada: alfa 0xE0 | tejado; bits bajos del rgb = tela y madera
        const u32 r = (col & 0xF8u) | u32(m_paintAccent & 7);
        const u32 g = ((col >> 8) & 0xFEu) | u32((m_paintTrim >> 2) & 1);
        const u32 b = ((col >> 16) & 0xFCu) | u32(m_paintTrim & 3);
        col = r | (g << 8) | (b << 16) | ((0xE0u | u32(m_paintRoof & 15)) << 24);
    }
    return col;
}

void EdoCity::collide(vec2 p, float yaw, float y, vec3 c, vec3 h) {
    const quat q = glm::angleAxis(yaw, vec3(0, 1, 0));
    const vec3 off = q * c;
    m_bodies.push_back(m_engine->physics.createBox(dvec3(p.x + off.x, y + off.y, p.y + off.z), q, h, 1000.0f, false));
}

bool EdoCity::inWater(vec2 l, float margin) const {
    for (const Canal& c : m_canals)
        for (size_t i = 0; i + 1 < c.pts.size(); ++i)
            if (segDist(l, c.pts[i], c.pts[i + 1]) < c.halfTop + margin) return true;
    return false;
}

bool EdoCity::reserved(vec2 l) const {
    for (const vec4& r : m_reserved)
        if (l.x > r.x && l.y > r.y && l.x < r.z && l.y < r.w) return true;
    return false;
}

void EdoCity::build(Engine& e, const JapanMeshes& jm, const FloraMeshes& fm, MeshId boat) {
    (void)fm;
    Timer timer;
    m_engine = &e;
    const float honWallH = m_lh - (m_lw - 3.0f) + 0.6f;  // del fondo del foso interior al patio del honmaru
    e.renderer.beginMeshBatch();  // cientos de mallas (tramos de muro, escaleras): una sola subida al final
    m_m = buildEdoMeshes(e.renderer, honWallH);
    const TerrainGenerator& gen = *e.terrain;
    const EdoMeshes& M = m_m;
    auto H = [&](vec2 l) { const vec2 w = W(l); return gen.height(w.x, w.y); };
    // suelo minimo bajo una huella rectangular (centro, semiejes, giro)
    auto ground = [&](vec2 c, vec2 h, float yaw) {
        float m = H(c);
        for (float sx : {-1.0f, 0.0f, 1.0f})
            for (float sz : {-1.0f, 0.0f, 1.0f}) m = std::min(m, H(c + rot({sx * h.x, sz * h.y}, yaw)));
        return m;
    };
    auto range = [&](vec2 c, vec2 h, float yaw) {
        float lo = 1e30f, hi = -1e30f;
        for (float sx : {-1.0f, 0.0f, 1.0f})
            for (float sz : {-1.0f, 0.0f, 1.0f}) {
                const float v = H(c + rot({sx * h.x, sz * h.y}, yaw));
                lo = std::min(lo, v), hi = std::max(hi, v);
            }
        return vec2(lo, hi);
    };
    // ocupacion (celdas de 1 m) para que nada se solape: calles, plazas y muelles se reservan antes
    std::unordered_set<i64> occ;
    auto key = [](int x, int z) { return (i64(x) << 32) ^ i64(u32(z)); };
    auto footprintCells = [&](vec2 c, vec2 h, float yaw, auto&& fn) {
        const float r = glm::length(h);
        for (int gz = int(std::floor(c.y - r)); gz <= int(std::floor(c.y + r)); ++gz)
            for (int gx = int(std::floor(c.x - r)); gx <= int(std::floor(c.x + r)); ++gx) {
                const vec2 q = rot(vec2(float(gx) + 0.5f, float(gz) + 0.5f) - c, -yaw);
                if (std::abs(q.x) <= h.x + 0.2f && std::abs(q.y) <= h.y + 0.2f)
                    if (!fn(key(gx, gz))) return false;
            }
        return true;
    };
    auto isFree = [&](vec2 c, vec2 h, float yaw) { return footprintCells(c, h, yaw, [&](i64 k) { return !occ.count(k); }); };
    auto claim = [&](vec2 c, vec2 h, float yaw) { footprintCells(c, h, yaw, [&](i64 k) { occ.insert(k); return true; }); };
    auto claimSeg = [&](vec2 a, vec2 b, float halfW) {
        const vec2 d = b - a;
        claim((a + b) * 0.5f, {glm::length(d) * 0.5f, halfW}, std::atan2(-d.y, d.x));
    };
    u32 seed = 1;
    auto rnd = [&]() { return hashf(seed++ * 2654435761u); };
    auto pick = [&](std::initializer_list<float> w) {  // indice segun pesos
        float t = rnd(), acc = 0.0f, total = 0.0f;
        for (float v : w) total += v;
        int i = 0;
        for (float v : w) {
            acc += v / total;
            if (t <= acc) return i;
            ++i;
        }
        return i - 1;
    };

    // Edificio: comprueba agua, solapes y planitud; coloca y da colision
    // En cuesta, el edificio se asienta en lo alto de su huella sobre su zocalo de piedra (las mallas lo
    // llevan hacia abajo): las hileras de casas quedan escalonadas
    float placedY = 0.0f;
    int failWater = 0, failSlope = 0, failLow = 0, failOcc = 0, placedN = 0;
    auto place = [&](MeshId mesh, MeshId lod, vec2 l, float yaw, vec2 half, vec3 bodyC, vec3 bodyH, float maxRange,
                     vec3 tint = vec3(1.0f), bool check = true, float lodDist = 260.0f, float scale = 1.0f) {
        const vec2 rg = range(l, half, yaw);
        if (check) {
            if (inWater(l, glm::length(half) * 0.2f + 2.0f)) return ++failWater, false;
            if (rg.y - rg.x > maxRange) return ++failSlope, false;
            if (rg.x < 0.5f) return ++failLow, false;
        }
        if (!isFree(l, half, yaw)) return ++failOcc, false;
        ++placedN;
        claim(l, half, yaw);
        const float drop = rg.y - rg.x;
        const bool slope = drop > 0.35f;
        const float y = slope ? rg.y - 0.08f : rg.x - 0.12f;
        placedY = y;
        add(mesh, lod, W(l), yaw, y, scale, tint, lodDist);
        if (bodyH.x > 0.0f) {
            collide(W(l), yaw, y, bodyC * scale, bodyH * scale);
            if (slope) collide(W(l), yaw, y, {0, -drop * 0.5f, 0}, {half.x, drop * 0.5f + 0.05f, half.y});  // zocalo
        }
        return true;
    };
    // mobiliario: sin comprobar planitud; se dibuja hasta 'dist' metros
    auto prop = [&](MeshId mesh, vec2 l, float yaw, vec2 half, vec3 bodyH, vec3 tint = vec3(1.0f), float scale = 1.0f,
                    float dist = 220.0f, float y = -1000.0f) {
        if (y < -999.0f && inWater(l, 0.5f)) return false;
        if (y > -999.0f && H(l) < y - 1.5f) return false;  // en el aire, sobre un foso
        if (half.x > 0.0f) {
            if (!isFree(l, half, yaw)) return false;
            claim(l, half, yaw);
        }
        const float yy = y > -999.0f ? y : H(l) - 0.03f;
        add(mesh, mesh, W(l), yaw, yy, scale, tint, -dist, dist > 150.0f);
        if (mesh == jm.lantern || mesh == M.chochin || mesh == M.andon) {  // faroles: se encienden de noche
            const int kind = mesh == jm.lantern ? 0 : mesh == M.chochin ? 1 : 2;
            const vec3 off = kind == 0 ? vec3(0, 1.27f, 0) : kind == 1 ? vec3(0.5f, 2.05f, 0) : vec3(0, 1.83f, 0);
            const vec3 o = glm::angleAxis(yaw, vec3(0, 1, 0)) * (off * scale);
            const vec2 w = W(l);
            m_lamps.push_back({dvec3(w.x, yy, w.y), dvec3(w.x + o.x, yy + o.y, w.y + o.z), yaw, scale, kind});
        }
        if (bodyH.x > 0.0f) collide(W(l), yaw, yy, {0, bodyH.y, 0}, bodyH);
        return true;
    };
    // world.vegetation = 0: sin arboles. Se gastan los mismos numeros aleatorios para que el resto de la
    // ciudad quede exactamente igual, y el sitio del arbol sigue reservado (queda un hueco).
    const bool vegetation = e.config.getBool("world.vegetation", true);
    auto tree = [&](vec2 l, int kind, float scale) {
        if (inWater(l, 3.0f) || !isFree(l, vec2(1.0f), 0.0f)) return;
        claim(l, vec2(1.2f), 0.0f);
        if (!vegetation) {
            for (int k = 0; k < 3; ++k) (void)rnd();
            return;
        }
        const MeshId m0 = kind == 0 ? jm.pine : kind == 1 ? jm.sakura : jm.maple;
        const MeshId m1 = kind == 0 ? jm.pineLod : kind == 1 ? jm.sakuraLod : jm.mapleLod;
        const float y = H(l) - 0.2f;
        m_items.push_back({m0, m1, W(l), rnd() * 6.28f, scale * (0.85f + 0.3f * rnd()), y,
                           packColorRGBA8(vec4(vec3(0.9f + 0.1f * rnd()), 0.85f)), 170.0f, true});
        collide(W(l), 0.0f, y, {0, 2.5f, 0}, {0.35f, 2.5f, 0.35f});
    };
    auto willow = [&](vec2 l) {
        if (inWater(l, 1.0f) || !isFree(l, vec2(1.0f), 0.0f)) return;
        claim(l, vec2(1.2f), 0.0f);
        if (!vegetation) {
            for (int k = 0; k < 3; ++k) (void)rnd();
            return;
        }
        add(M.willow, M.willow, W(l), rnd() * 6.28f, H(l) - 0.1f, 0.9f + 0.3f * rnd(), vec3(0.85f + 0.15f * rnd()), -700.0f);
        collide(W(l), 0.0f, H(l), {0, 2.0f, 0}, {0.3f, 2.0f, 0.3f});
    };
    // puente a lo largo de 'dir' (pasa sobre el agua); colision por tramos siguiendo el arco
    auto bridge = [&](MeshId mesh, vec2 c, vec2 dir, float span, float width, float rise, float y, float scale = 1.0f) {
        span *= scale, width *= scale, rise *= scale;
        const float yaw = std::atan2(-dir.y, dir.x);  // eje X local a lo largo del puente
        add(mesh, mesh, W(c), yaw, y, scale, vec3(1.0f), 0.0f);
        const int pieces = std::max(4, int(span / 8.0f));
        const quat qy = glm::angleAxis(yaw, vec3(0, 1, 0));
        for (int i = 0; i < pieces; ++i) {
            const float x0 = -span * 0.5f + span * float(i) / float(pieces), x1 = x0 + span / float(pieces);
            auto yAt = [&](float x) { const float u = x / (span * 0.5f); return rise * (1.0f - u * u); };
            const float y0 = yAt(x0), y1 = yAt(x1);
            const quat q = qy * glm::angleAxis(std::atan2(y1 - y0, x1 - x0), vec3(0, 0, 1));
            const vec3 mid = qy * vec3((x0 + x1) * 0.5f, (y0 + y1) * 0.5f - 0.25f, 0.0f);
            const vec2 w = W(c);
            m_bodies.push_back(e.physics.createBox(dvec3(w.x + mid.x, y + mid.y, w.y + mid.z), q, vec3((x1 - x0) * 0.5f + 0.2f, 0.25f, width * 0.5f),
                                                   1000.0f, false));
            for (float s : {-1.0f, 1.0f}) {
                const vec3 rm = qy * vec3((x0 + x1) * 0.5f, (y0 + y1) * 0.5f + 0.55f, s * (width * 0.5f - 0.1f));
                m_bodies.push_back(e.physics.createBox(dvec3(w.x + rm.x, y + rm.y, w.y + rm.z), q, vec3((x1 - x0) * 0.5f, 0.55f, 0.08f), 1000.0f, false));
            }
        }
        claim(c, {span * 0.5f + 6.0f, width * 0.5f + 1.0f}, yaw);
    };
    // Lotes de muros: cada tramo (tapia, muralla, muelle) es una pieza continua, y todos los de una celda de
    // dibujo con el mismo tinte se funden en UNA malla (una llamada de dibujo por celda, no una por tramo).
    // Cada tramo recto deja su propio volumen de sombra horneada (m_runOccluders).
    struct Batch {
        i32 cx, cz;
        u32 tint;
        float lodDist;
        MeshData hi, lo;
    };
    std::vector<Batch> batches;
    m_runOccluders.clear();
    auto batch = [&](const MeshData& hi, const MeshData& lo, vec2 local, float yaw, float y, vec3 tint, float lodDist, bool occluder) {
        if (hi.indices.empty()) return;
        const vec2 wp = W(local);
        const i32 cx = i32(std::floor(wp.x / kCell)), cz = i32(std::floor(wp.y / kCell));
        u32 col = packTint(tint);
        // Pieza pintada: su pintura (muro = rgb de la instancia, tejado/madera/tela = paletas de mesh.vert) se
        // hornea en el color de cada vertice (codigo 249) y el lote queda con un color de instancia comun.
        // Las paletas DEBEN coincidir con kRoofPaint, kTrimPaint y kAccentPaint de shaders/mesh.vert.
        const bool painted = (col >> 28) == 0xEu;
        vec3 pWall(1.0f), pRoof(1.0f), pTrim(1.0f), pAccent(1.0f);
        if (painted) {
            static const vec3 kRoofP[16] = {{0.50f, 0.52f, 0.57f}, {0.25f, 0.26f, 0.29f}, {0.20f, 0.34f, 0.64f}, {0.28f, 0.58f, 0.47f},
                                            {0.68f, 0.25f, 0.15f}, {0.64f, 0.45f, 0.28f}, {0.27f, 0.33f, 0.52f}, {0.16f, 0.42f, 0.45f},
                                            {0.70f, 0.54f, 0.22f}, {0.40f, 0.40f, 0.43f}, {0.45f, 0.33f, 0.52f}, {0.38f, 0.49f, 0.26f},
                                            {0.66f, 0.38f, 0.36f}, {0.40f, 0.34f, 0.30f}, {0.19f, 0.21f, 0.42f}, {0.74f, 0.30f, 0.14f}};
            static const vec3 kTrimP[8] = {{1.05f, 0.88f, 0.70f}, {0.45f, 0.33f, 0.25f}, {1.10f, 0.42f, 0.28f}, {0.28f, 0.27f, 0.30f},
                                           {0.55f, 0.62f, 0.80f}, {0.62f, 0.78f, 0.55f}, {1.20f, 0.62f, 0.30f}, {1.00f, 1.00f, 1.00f}};
            static const vec3 kAccentP[8] = {{0.17f, 0.22f, 0.48f}, {0.52f, 0.33f, 0.18f}, {1.00f, 1.00f, 1.00f}, {0.66f, 0.18f, 0.12f},
                                             {0.22f, 0.38f, 0.26f}, {0.17f, 0.16f, 0.19f}, {0.80f, 0.62f, 0.26f}, {0.40f, 0.22f, 0.42f}};
            pWall = vec3(float(col & 255u), float((col >> 8) & 255u), float((col >> 16) & 255u)) / 255.0f;
            pRoof = kRoofP[(col >> 24) & 15u] / 0.95f;
            pTrim = kTrimP[((col >> 16) & 3u) | (((col >> 8) & 1u) << 2)];
            pAccent = kAccentP[col & 7u];
            col = 0xE0FFFFFFu;
        }
        Batch* bt = nullptr;
        for (Batch& k : batches)
            if (k.cx == cx && k.cz == cz && k.tint == col && k.lodDist == lodDist) { bt = &k; break; }
        if (!bt) batches.push_back({cx, cz, col, lodDist, {}, {}}), bt = &batches.back();
        const quat q = glm::angleAxis(yaw, vec3(0, 1, 0));
        const vec3 t(wp.x - float(cx) * kCell, y, wp.y - float(cz) * kCell);  // relativo a la esquina de la celda
        auto append = [&](MeshData& dst, const MeshData& src) {
            const u32 base = u32(dst.vertices.size());
            for (MeshVertex v : src.vertices) {
                v.position = q * v.position + t;
                v.normal = q * v.normal;
                const u32 code = v.color >> 24;
                if (painted && code >= 250u && code <= 254u && code != 252u) {
                    const vec3 p = code == 250u ? pAccent : code == 251u ? pWall : code == 253u ? pTrim : pRoof;
                    const vec3 rgb = vec3(float(v.color & 255u), float((v.color >> 8) & 255u), float((v.color >> 16) & 255u)) / 255.0f * p;
                    v.color = packColorRGBA8(vec4(glm::clamp(rgb, vec3(0.0f), vec3(1.0f)), 249.0f / 255.0f));
                }
                dst.vertices.push_back(v);
            }
            for (u32 i : src.indices) dst.indices.push_back(base + i);
        };
        append(bt->hi, hi);
        if (lodDist > 0.0f) append(bt->lo, lo.indices.empty() ? hi : lo);
        if (occluder) {
            vec3 mn(1e30f), mx(-1e30f);
            for (const MeshVertex& v : hi.vertices) mn = glm::min(mn, v.position), mx = glm::max(mx, v.position);
            const vec3 bc = (mn + mx) * 0.5f, bh = (mx - mn) * 0.5f;
            if (bh.y >= 0.4f) {
                const float co = std::cos(yaw), si = std::sin(yaw);
                ShadowOccluder o;
                o.center = dvec2(double(wp.x) + double(co * bc.x + si * bc.z), double(wp.y) + double(-si * bc.x + co * bc.z));
                o.half = vec2(bh.x, bh.z);
                o.cosYaw = co, o.sinYaw = si;
                o.base = y + mn.y, o.top = y + mx.y;
                m_runOccluders.push_back(o);
            }
        }
    };
    // Linea de tapias entre dos puntos locales: UNA malla por tramo (buildWallRun) que sigue el terreno,
    // sin trozos de 12 m solapados. La colision sigue por trozos (cajas planas).
    auto dobeiLine = [&](vec2 a, vec2 b, MeshId mesh, MeshId lod, vec3 tint = vec3(1.0f)) {
        (void)mesh, (void)lod;
        const float len = glm::length(b - a);
        if (len < 1.0f) return;
        const vec2 d = (b - a) / len;
        const float yaw = std::atan2(-d.y, d.x);
        // perfil del suelo cada 4 m, simplificado (Douglas-Peucker, 25 cm): solo se corta la malla donde
        // la pendiente cambia de verdad; un tramo llano o de pendiente uniforme no lleva ni un corte
        const int ns = std::max(2, int(std::ceil(len / 4.0f)) + 1);
        std::vector<vec2> prof;
        for (int i = 0; i < ns; ++i) {
            const float u = float(i) / float(ns - 1);
            prof.push_back({(u - 0.5f) * len, ground(a + d * (len * u), {0.6f, 0.4f}, yaw) - 0.1f});
        }
        const vec2 mid = (a + b) * 0.5f;
        float y0 = 1e30f, y1 = -1e30f;
        for (const vec2& q : prof) y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
        for (vec2& q : prof) q.y -= y0;
        std::vector<char> keepPt(prof.size(), 0);
        keepPt.front() = keepPt.back() = 1;
        std::vector<std::pair<size_t, size_t>> stack{{0, prof.size() - 1}};
        while (!stack.empty()) {
            const auto [i0, i1] = stack.back();
            stack.pop_back();
            float worst = 0.0f;
            size_t wi = i0;
            for (size_t i = i0 + 1; i < i1; ++i) {
                const float yl = glm::mix(prof[i0].y, prof[i1].y, (prof[i].x - prof[i0].x) / (prof[i1].x - prof[i0].x));
                if (std::abs(prof[i].y - yl) > worst) worst = std::abs(prof[i].y - yl), wi = i;
            }
            if (worst > 0.25f) keepPt[wi] = 1, stack.push_back({i0, wi}), stack.push_back({wi, i1});
        }
        std::vector<vec2> off;
        if (y1 - y0 > 0.25f)
            for (size_t i = 0; i < prof.size(); ++i)
                if (keepPt[i]) off.push_back(prof[i]);
        batch(buildWallRun(WallRunKind::Dobei, len, off, false), buildWallRun(WallRunKind::Dobei, len, off, true), mid, yaw, y0, tint,
              260.0f, true);
        const int nd = std::max(1, int(std::round(len / 12.0f)));
        for (int i = 0; i < nd; ++i) {
            const vec2 p = a + d * ((float(i) + 0.5f) * len / float(nd));
            const float y = ground(p, {len / float(nd) * 0.5f, 0.4f}, yaw) - 0.1f;
            collide(W(p), yaw, y, {0, 1.3f, 0}, {len / float(nd) * 0.5f, 1.3f, 0.35f});
        }
    };

    // =========================================================================== castillo
    // Trozos consecutivos (centros t con paso 'sp', los saltados por puertas cortan) -> tramos [t0, t1]
    auto runsOf = [](const std::vector<std::pair<float, bool>>& segs, float sp) {
        std::vector<vec2> runs;
        for (const auto& [t, keep] : segs) {
            if (!keep) continue;
            if (!runs.empty() && std::abs(t - sp * 0.5f - runs.back().y) < 0.05f) runs.back().y = t + sp * 0.5f;
            else runs.push_back({t - sp * 0.5f, t + sp * 0.5f});
        }
        return runs;
    };
    // Murallas en anillo: cada lado entre puertas es UNA malla (buildWallRun); colision por trozos
    auto wallRing = [&](vec3 stone, vec2 c, vec2 h, float yBase, bool faceIn, const Gate* gates, int ng, float gap, float bodyH,
                        float bodyBack) {
        for (vec2 n : {vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1)}) {
            vec2 mid, along;
            float hl;
            side(c, h, n, mid, along, hl);
            const int count = int(std::ceil(hl * 2.0f / 12.0f));
            const float sp = hl * 2.0f / float(count);
            const float yaw = yawFacing(faceIn ? -n : n);
            std::vector<std::pair<float, bool>> segs;
            for (int i = 0; i < count; ++i) {
                const float t = -hl + (float(i) + 0.5f) * sp;
                bool skip = false;
                for (int g = 0; g < ng; ++g)
                    if (gates[g].n == n && std::abs(t - gates[g].off) < (gates[g].gap > 0.0f ? gates[g].gap : gap)) skip = true;
                segs.push_back({t, !skip});
                if (!skip && bodyH > 0.0f)
                    collide(W(mid + along * t), yaw, yBase, {0, bodyH * 0.5f, -bodyBack * 0.5f}, {sp * 0.5f + 0.2f, bodyH * 0.5f, bodyBack * 0.5f + 0.5f});
            }
            for (const vec2 r : runsOf(segs, sp)) {
                // el eje X de la malla va por 'along' girado segun el yaw: el centro del tramo y su largo bastan
                const float len = r.y - r.x + 0.4f;
                batch(buildWallRun(WallRunKind::Stone, len, {}, false, stone), {}, mid + along * ((r.x + r.y) * 0.5f), yaw, yBase, vec3(1.0f),
                      0.0f, true);
            }
        }
    };
    wallRing({honWallH, honWallH * 0.26f, 3.0f}, kHonmaru, kHonHalf, m_lh - honWallH, false, kHonGates, 2, 9.0f, honWallH, 3.0f);
    wallRing({5.8f, 2.0f, 2.0f}, {0, 0}, kInnerHalf, m_li - 5.8f, false, kOuterGates, 4, 10.0f, 5.8f, 2.0f);
    {  // contraescarpa del foso interior (sin lado este: alli esta la escalinata)
        const Gate cg[2] = {{{1, 0}, 0.0f, 200.0f}, kHonGates[1]};
        wallRing({5.8f, 2.0f, 2.0f}, kHonmaru, kHonHalf + vec2(2.0f * kInnerMoatC), m_li - 5.8f, true, cg, 2, 9.0f, 0.0f, 0.0f);
    }
    // remate ancho: llega hasta donde el terreno (un vertice cada 8 m) ya ha subido a la calle
    wallRing({3.8f, 0.4f, 3.0f}, {0, 0}, kInnerHalf + vec2(2.0f * kOuterMoatC), m_lp - 3.8f, true, kOuterGates, 4, 10.0f, 0.0f, 0.0f);
    auto dobeiRing = [&](vec2 c, vec2 h, float y, const Gate* gates, int ng, float gap, float cornerSkip) {
        for (vec2 n : {vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1)}) {
            vec2 mid, along;
            float hl;
            side(c, h - vec2(0.8f), n, mid, along, hl);
            const int count = int(std::floor((hl - cornerSkip) * 2.0f / 12.0f));
            std::vector<std::pair<float, bool>> segs;
            for (int i = 0; i < count; ++i) {
                const float t = -(hl - cornerSkip) + (float(i) + 0.5f) * 12.0f;
                bool skip = false;
                for (int g = 0; g < ng; ++g)
                    if (gates[g].n == n && std::abs(t - gates[g].off) < gap) skip = true;
                segs.push_back({t, !skip});
                if (!skip) collide(W(mid + along * t), yawFacing(n), y, {0, 1.3f, 0}, {6.0f, 1.3f, 0.35f});
            }
            for (const vec2 r : runsOf(segs, 12.0f)) {
                batch(buildWallRun(WallRunKind::CastleDobei, r.y - r.x, {}, false), {}, mid + along * ((r.x + r.y) * 0.5f), yawFacing(n),
                      y - 0.1f, vec3(1.0f), 0.0f, true);
            }
        }
    };
    dobeiRing({0, 0}, kInnerHalf, m_li, kOuterGates, 4, 16.0f, 14.0f);
    for (vec2 s : {vec2(1, 1), vec2(-1, 1), vec2(1, -1), vec2(-1, -1)}) {
        const vec2 p = s * (kInnerHalf - vec2(7.0f));
        add(M.yagura2, M.yagura2, W(p), yawFacing(glm::normalize(s)), m_li - 0.1f, 1.0f, vec3(1.0f), 0.0f);
        collide(W(p), yawFacing(glm::normalize(s)), m_li, {0, 4.0f, 0}, {5.0f, 4.0f, 4.5f});
        claim(p, {7, 7}, 0.0f);
    }
    {  // honmaru: torreon sobre su base, Fujimi-yagura, torres de esquina, yagura largas y tapias
        const vec2 fj = kHonmaru + vec2(-kHonHalf.x + 10.0f, kHonHalf.y - 9.0f);
        add(M.fujimi, M.fujimi, W(fj), yawFacing({0, 1}), m_lh - 0.1f, 1.0f, vec3(1.0f), 0.0f);
        collide(W(fj), yawFacing({0, 1}), m_lh, {0, 6.0f, 0}, {7.0f, 6.0f, 6.0f});
        for (vec2 s : {vec2(1, 1), vec2(1, -1), vec2(-1, -1)}) {
            const vec2 p = kHonmaru + s * (kHonHalf - vec2(6.0f));
            add(M.yagura2, M.yagura2, W(p), yawFacing(glm::normalize(s)), m_lh - 0.1f, 1.0f, vec3(1.0f), 0.0f);
            collide(W(p), yawFacing(glm::normalize(s)), m_lh, {0, 4.0f, 0}, {5.0f, 4.0f, 4.5f});
        }
        for (float x : {-44.0f, 46.0f}) {
            const vec2 p = kHonmaru + vec2(x, -kHonHalf.y + 4.0f);
            add(M.tamon, M.tamon, W(p), yawFacing({0, -1}), m_lh - 0.1f, 1.0f, vec3(1.0f), 0.0f);
            collide(W(p), 0.0f, m_lh, {0, 2.2f, 0}, {12.0f, 2.2f, 3.5f});
        }
        for (vec2 n : {vec2(1, 0), vec2(-1, 0), vec2(0, 1)}) {
            vec2 mid, along;
            float hl;
            side(kHonmaru, kHonHalf - vec2(0.8f), n, mid, along, hl);
            std::vector<std::pair<float, bool>> segs;
            for (float t = -hl + 18.0f; t < hl - 18.0f; t += 12.0f) {
                bool skip = false;
                for (const Gate& g : kHonGates)
                    if (g.n == n && std::abs(t - g.off) < (g.gap > 0.0f ? g.gap + 3.0f : 14.0f)) skip = true;
                if (n == vec2(0, 1) && t < -hl + 28.0f) skip = true;
                segs.push_back({t, !skip});
                if (!skip) collide(W(mid + along * t), yawFacing(n), m_lh, {0, 1.3f, 0}, {6.0f, 1.3f, 0.35f});
            }
            for (const vec2 r : runsOf(segs, 12.0f)) {
                batch(buildWallRun(WallRunKind::CastleDobei, r.y - r.x, {}, false), {}, mid + along * ((r.x + r.y) * 0.5f), yawFacing(n),
                      m_lh - 0.1f, vec3(1.0f), 0.0f, true);
            }
        }
        // palacio: gran salon sobre su podio mirando a la escalinata, patio de grava con faroles y puerta
        add(M.palace, M.palace, W(kPalace), yawFacing({1, 0}), m_lh - 0.05f, 1.0f, vec3(1.0f), 0.0f);
        collide(W(kPalace), yawFacing({1, 0}), m_lh, {0, 0.45f, 0}, {25.0f, 0.45f, 15.5f});            // podio
        collide(W(kPalace), yawFacing({1, 0}), m_lh, {0, 6.0f, -0.5f}, {21.0f, 5.0f, 12.0f});          // salon
        {   // escalones del podio: rampa inclinada para el personaje
            const quat q = glm::angleAxis(yawFacing({1, 0}), vec3(0, 1, 0)) * glm::angleAxis(-0.3f, vec3(1, 0, 0));
            const vec2 sp = W(kPalace + vec2(17.2f, 0.0f));
            m_bodies.push_back(e.physics.createBox(dvec3(sp.x, m_lh + 0.25f, sp.y), q, vec3(7.0f, 0.2f, 2.0f), 1000.0f, false));
        }
        claim(kPalace, {16.5f, 26.0f}, 0.0f);
        const float xTop = kHonmaru.x + kHonHalf.x, zS = kHonmaru.y;
        const vec2 pg(xTop - 5.5f, zS);
        add(M.palaceGate, M.palaceGate, W(pg), yawFacing({1, 0}), m_lh - 0.05f, 1.0f, vec3(1.0f), 0.0f);
        for (float s : {-1.0f, 1.0f}) collide(W(pg), yawFacing({1, 0}), m_lh, {s * 7.6f, 3.2f, 0}, {1.6f, 3.2f, 2.6f});
        for (float s : {-1.0f, 1.0f}) {  // tapias entre la puerta y los pretiles de la escalinata
            const vec2 p(xTop - 0.8f, zS + s * 15.0f);
            add(M.castleDobei, M.castleDobei, W(p), yawFacing({1, 0}), m_lh - 0.1f, 1.0f, vec3(1.0f), 0.0f);
            collide(W(p), yawFacing({1, 0}), m_lh, {0, 1.3f, 0}, {6.0f, 1.3f, 0.35f});
        }
        claim(pg, {4.0f, 12.0f}, 0.0f);
        for (float x = pg.x - 9.0f; x > kPalace.x + 19.0f; x -= 7.0f)
            for (float s : {-1.0f, 1.0f}) prop(jm.lantern, {x, zS + s * 11.0f}, 0.0f, {0.6f, 0.6f}, {0.4f, 1.0f, 0.4f}, vec3(1.0f), 1.2f, 300.0f, m_lh);
        add(M.tenshudai, M.tenshudai, W(kKeep), 0.0f, m_lh - 0.05f, 1.0f, vec3(1.0f), 0.0f);
        collide(W(kKeep), 0.0f, m_lh, {0, 5.25f, 0}, {21.0f, 5.25f, 18.0f});
        // a escala 1,35 llena su base (41 x 34 m): la cima queda a 56 m sobre el honmaru, visible desde toda la ciudad
        add(M.tenshu, M.tenshu, W(kKeep), 0.0f, m_lh + 10.4f, 1.35f, vec3(1.0f), 0.0f);
        collide(W(kKeep), 0.0f, m_lh + 10.4f, {0, 17.5f, 0}, {20.0f, 17.5f, 16.8f});
        claim(kKeep, {24, 21}, 0.0f);
        // patio del honmaru: arboles y faroles de piedra delante del torreon
        for (int i = 0; i < 8; ++i) tree(kHonmaru + vec2(-60.0f + rnd() * 50.0f, -40.0f + rnd() * 70.0f), rnd() < 0.7f ? 0 : 1, 1.0f);
    }
    for (const Gate& g : kOuterGates) {
        const float R = g.n.x != 0.0f ? kInnerHalf.x : kInnerHalf.y;
        const float yaw = yawFacing(g.n);
        const vec2 gp = g.n * (R - 9.0f) + perp(g.n) * g.off;
        add(M.castleGate, M.castleGate, W(gp), yaw, m_li - 0.1f, 1.0f, vec3(1.0f), 0.0f);
        for (float s : {-1.0f, 1.0f}) collide(W(gp), yaw, m_li, {s * 8.5f, 2.6f, 0}, {5.0f, 2.6f, 4.5f});
        collide(W(gp), yaw, m_li, {0, 7.2f, 0}, {13.5f, 2.0f, 4.5f});
        const vec2 kp = g.n * (R + 2.0f * kOuterMoatC + 7.0f) + perp(g.n) * g.off;
        add(M.koraimon, M.koraimon, W(kp), yaw, m_lp - 0.1f, 1.0f, vec3(1.0f), 0.0f);
        for (float s : {-1.0f, 1.0f}) collide(W(kp), yaw, m_lp, {s * 2.8f, 2.6f, 0}, {0.3f, 2.6f, 0.4f});
        claim(gp, {14, 6}, yaw);
        claim(g.n * (R + kOuterMoatC + 4.0f) + perp(g.n) * g.off, {kOuterMoatC + 10.0f, 9.0f}, std::atan2(-g.n.y, g.n.x));
    }
    for (const Gate& g : kHonGates) {
        if (g.gap > 0.0f) continue;  // la escalinata
        const float R = g.n.x != 0.0f ? kHonHalf.x : kHonHalf.y;
        const float yaw = yawFacing(g.n);
        // cota de la rampa (centro a R + kTrenchC, kHonRise en kTrenchLen) a una distancia r del centro del honmaru
        auto rampY = [&](float r) {
            return glm::clamp((m_lh + m_li) * 0.5f - (r - (R + kTrenchC)) * kHonRise / kTrenchLen, m_li, m_lh);
        };
        const vec2 gp = kHonmaru + g.n * (R - 4.0f) + perp(g.n) * g.off;
        const float ramp = rampY(R - 4.0f);
        add(M.castleGate, M.castleGate, W(gp), yaw, ramp, 1.0f, vec3(1.0f), 0.0f);
        for (float s : {-1.0f, 1.0f}) collide(W(gp), yaw, ramp, {s * 8.5f, 2.6f, 0}, {5.0f, 2.6f, 4.5f});
        collide(W(gp), yaw, ramp, {0, 7.2f, 0}, {13.5f, 2.0f, 4.5f});
        const float rk = R + kTrenchC + kTrenchLen * 0.5f + 3.0f;  // koraimon al pie de la trinchera
        const vec2 kp = kHonmaru + g.n * rk + perp(g.n) * g.off;
        add(M.koraimon, M.koraimon, W(kp), yaw, rampY(rk) - 0.1f, 1.0f, vec3(1.0f), 0.0f);
        for (float s : {-1.0f, 1.0f}) collide(W(kp), yaw, rampY(rk), {s * 2.8f, 2.6f, 0}, {0.3f, 2.6f, 0.4f});
        for (float s : {-1.0f, 1.0f})
            for (float r : {R - 20.0f, R - 8.0f}) {
                const vec2 p = kHonmaru + g.n * r + perp(g.n) * (g.off + s * 6.0f);
                add(M.wallBank, M.wallBank, W(p), yawFacing(-perp(g.n) * s), m_lh - 3.7f, 1.0f, vec3(1.0f), 0.0f);
            }
        claim(kHonmaru + g.n * (R + 4.0f) + perp(g.n) * g.off, {26, 8}, std::atan2(-g.n.y, g.n.x));
    }
    // escalinatas de piedra (la del palacio, las cuestas del talud y las de barrio) sobre sus rampas del terreno
    for (size_t si = 0; si < m_stairs.size(); ++si) {
        const StairRun& st = m_stairs[si];
        const bool alley = si >= m_alleyStairs;
        const float len = glm::length(st.b - st.a), rise = st.yb - st.ya;
        const vec2 d = (st.b - st.a) / len;
        const float yaw = std::atan2(-d.y, d.x);  // eje +X local -> d
        const MeshId mesh = buildStairs(e.renderer, st.run, rise, st.halfW, st.flights, st.landing, st.parapet, st.grand);
        add(mesh, mesh, W(st.a), yaw, st.ya + 0.03f, 1.0f, vec3(0.92f + 0.08f * rnd()), st.grand ? 0.0f : -500.0f);
        claimSeg(st.a - d * 3.0f, st.b + d * 3.0f, st.halfW + (st.parapet > 0.0f ? 1.6f : 0.8f));
        if (!st.grand) {  // caminos pisados al pie y en la cima; en los callejones, un farol arriba
            m_paths.push_back({st.a - d * 9.0f, st.a, st.halfW + 0.8f});
            m_paths.push_back({st.b, st.b + d * 12.0f, st.halfW + 0.8f});
            if (alley) prop(M.andon, st.b + d * 2.0f + perp(d) * (st.halfW + 0.9f), yaw, {0, 0}, {0.15f, 1.1f, 0.15f});
        }
        const quat qy = glm::angleAxis(yaw, vec3(0, 1, 0));
        const vec2 wa = W(st.a);
        const float rf = rise / float(st.flights);
        float lx = 0.0f, ly = 0.0f;
        for (int f = 0; f < st.flights; ++f) {
            for (int part = 0; part < 2; ++part) {
                const bool flight = part == 0;
                if (!flight && f + 1 == st.flights) break;
                const float l = flight ? st.run : st.landing, dy = flight ? rf : 0.0f;
                {   // superficie de paso: plano inclinado por los peldanos (o el rellano)
                    const quat q = qy * glm::angleAxis(std::atan2(dy, l), vec3(0, 0, 1));
                    const float lift = flight ? rf / std::max(1.0f, std::round(rf / (st.grand ? 0.26f : 0.19f))) * 0.5f : 0.0f;
                    const vec3 mid = qy * vec3(lx + l * 0.5f, ly + dy * 0.5f + lift - 0.25f, 0.0f);
                    m_bodies.push_back(e.physics.createBox(dvec3(wa.x + mid.x, st.ya + mid.y, wa.y + mid.z), q,
                                                           vec3(std::sqrt(l * l + dy * dy) * 0.5f + 0.05f, 0.25f, st.halfW), 1000.0f, false));
                }
                if (st.parapet > 0.0f) {  // pretiles: cajas inclinadas por tramo (no se cae por los lados)
                    const quat q = qy * glm::angleAxis(std::atan2(dy, l), vec3(0, 0, 1));
                    for (float s : {-1.0f, 1.0f}) {
                        const vec3 mid = qy * vec3(lx + l * 0.5f, ly + dy * 0.5f + st.parapet * 0.5f, s * (st.halfW + 0.35f));
                        m_bodies.push_back(e.physics.createBox(dvec3(wa.x + mid.x, st.ya + mid.y, wa.y + mid.z), q,
                                                               vec3(l * 0.5f + 0.3f, st.parapet * 0.5f + 0.3f, 0.4f), 1000.0f, false));
                    }
                }
                if (!flight && !st.grand && (alley || f % 2 == 0)) {  // rellano: farol de poste a un lado (alterna)
                    const float s = (f % 2) ? 1.0f : -1.0f;
                    const vec2 lp = st.a + rot(vec2(lx + l * 0.5f, s * (st.halfW + 0.4f)), yaw);
                    prop(M.andon, lp, yaw, {0, 0}, {0.15f, 1.1f, 0.15f}, vec3(1.0f), 1.0f, 300.0f, st.ya + ly);
                }
                if (flight && (st.grand || f == 0)) {  // faroles de piedra al pie y en cada rellano
                    for (float s : {-1.0f, 1.0f}) {
                        const vec2 lp = st.a + rot(vec2(lx - (f == 0 ? 2.5f : st.landing * 0.5f), s * (st.halfW - (st.grand ? 1.5f : -1.2f))), yaw);
                        prop(jm.lantern, lp, 0.0f, {0, 0}, {0.4f, 1.0f, 0.4f}, vec3(1.0f), st.grand ? (f == 0 ? 1.7f : 1.2f) : 0.8f, 400.0f,
                             st.ya + ly);
                    }
                }
                lx += l;
                ly += dy;
            }
        }
    }
    // recinto: Ninomaru (este), Nishinomaru (oeste), jardin de Fukiage (sur) y arboleda de Kitanomaru (norte)
    place(M.goten, M.gotenLod, S(125, 55), yawFacing({-1, 0}), {14, 10}, {0, 2.2f, 0}, {12.0f, 2.2f, 8.0f}, 99.0f, vec3(1.0f), false);
    place(M.nagayaMon, M.nagayaMonLod, S(150, 115), yawFacing({-1, 0}), {10, 3.2f}, {0, 2.5f, 0}, {10.0f, 2.5f, 3.0f}, 99.0f, vec3(1.0f), false);
    place(M.goten, M.gotenLod, {-kInnerHalf.x + 16.0f, S1(-20.0f)}, yawFacing({1, 0}), {14, 10}, {0, 2.2f, 0}, {12.0f, 2.2f, 8.0f}, 99.0f, vec3(1.0f), false);
    place(M.kura, M.kuraLod, S(-150, 40), yawFacing({1, 0}), {2.9f, 3.9f}, {0, 3.3f, 0}, {2.9f, 3.3f, 3.9f}, 99.0f, vec3(1.0f), false);
    {   // arboledas del recinto: al sur y al norte del foso del honmaru
        const float zs = kHonmaru.y + kHonHalf.y + 2.0f * kInnerMoatC + 6.0f, zn = kHonmaru.y - kHonHalf.y - 2.0f * kInnerMoatC - 4.0f;
        const float tx = kInnerHalf.x - 12.0f;
        for (int i = 0; i < 30; ++i) tree({-tx + rnd() * (2.0f * tx - 40.0f), zs + rnd() * (kInnerHalf.y - 10.0f - zs)}, pick({5, 2, 3}), 1.05f);
        for (int i = 0; i < 20; ++i) tree({-tx + rnd() * 2.0f * tx, zn - rnd() * (zn + kInnerHalf.y - 10.0f)}, pick({4, 4, 2}), 1.0f);
        for (int i = 0; i < 8; ++i) prop(jm.lantern, {-80.0f + 20.0f * float(i), zs - 2.0f}, 0.0f, {0.6f, 0.6f}, {0.4f, 1.0f, 0.4f});
    }

    // =========================================================================== barrio samurai
    int yashikiCount = 0;
    // Colores de cada casa, con paletas por barrio: muro (rgb de la instancia, tambien el barro), tejado
    // (16 tonos: tejas de plata, carbon, vidriadas azules y verdes, rojas de Sekishu, barro, cobre...),
    // madera (cipres, tostada, bengara, laca negra...) y tela del noren segun el oficio. Prepara la pintura
    // de la proxima pieza (m_paint*, shaders/mesh.vert) y devuelve el tinte del muro.
    enum Style { Merchant, Craft, Dock, Temple, Buke, Mixed };
    static const vec3 kWallPal[11] = {
        {1.00f, 1.00f, 1.00f},  // 0 blanco
        {1.00f, 0.93f, 0.80f},  // 1 crema
        {0.96f, 0.80f, 0.52f},  // 2 ocre
        {0.96f, 0.68f, 0.54f},  // 3 salmon (lavado de bengara)
        {0.98f, 0.84f, 0.80f},  // 4 rosa palido
        {0.74f, 0.82f, 0.92f},  // 5 azul grisaceo
        {0.76f, 0.86f, 0.70f},  // 6 verde salvia
        {0.84f, 0.84f, 0.86f},  // 7 gris perla
        {0.34f, 0.33f, 0.36f},  // 8 negro (kuro-shikkui)
        {0.84f, 0.54f, 0.40f},  // 9 terracota
        {0.92f, 0.78f, 0.50f},  // 10 arcilla amarilla
    };
    struct Palette {
        float wall[11], roof[16], trim[8];
    };
    static const Palette kPal[6] = {
        // Merchant: blancos y negros de las grandes tiendas, tejados de plata, carbon, azul y rojo
        {{3, 3, 2, 1, 1, 0.5f, 0.3f, 1, 2.5f, 0.5f, 0.5f}, {3, 2, 1.5f, 0.5f, 1.5f, 1, 1, 0.5f, 1, 0, 0.3f, 0.2f, 0.3f, 0.6f, 1, 0.5f}, {1, 2, 1.5f, 2, 0.5f, 0.3f, 0.5f, 0}},
        // Craft: ocres, terracotas y barro; tejas rojas, de barro y musgo
        {{1, 1.5f, 2.5f, 2, 1, 0.5f, 1, 0.5f, 0.5f, 2, 2}, {1, 1, 0.5f, 0.5f, 2, 2, 0.5f, 0.5f, 1.5f, 0, 0.5f, 1.5f, 0.8f, 1.5f, 0.5f, 1}, {1.5f, 2, 2, 0.5f, 0.5f, 1, 1.5f, 0}},
        // Dock: almacenes blancos y negros, tejas oscuras
        {{3, 1, 0.5f, 0.3f, 0, 0.5f, 0, 1.5f, 3, 0.3f, 0.3f}, {3, 3, 0.5f, 0, 0.5f, 0.5f, 1.5f, 0.3f, 0.3f, 0, 0, 0, 0, 1, 1, 0}, {0.5f, 2, 0.5f, 3, 1, 0, 0, 0}},
        // Temple
        {{3, 1.5f, 0.5f, 0, 0, 0, 0, 1, 0, 0, 0}, {2, 2, 0, 2, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0}, {0, 1, 3, 2, 0, 0, 0, 0}},
        // Buke: residencias de samurai, sobrias; azules y verdes vidriados
        {{3, 2, 0.5f, 0.3f, 0.5f, 1.5f, 0.8f, 1.5f, 0.5f, 0, 0}, {2.5f, 2, 1.5f, 1, 0.3f, 0.3f, 1.5f, 0.8f, 0.3f, 0, 0.3f, 0.3f, 0, 0.5f, 1.5f, 0.2f}, {0.5f, 1.5f, 0.5f, 2.5f, 1.5f, 0.5f, 0, 0}},
        // Mixed: de todo
        {{2, 2, 1.5f, 1.5f, 1, 1, 1, 1, 1, 1, 1}, {1.5f, 1.5f, 1, 0.6f, 1.2f, 1.2f, 1, 0.6f, 1, 0, 0.6f, 0.8f, 0.6f, 1, 1, 0.6f}, {1, 1.5f, 1.5f, 1, 0.8f, 0.8f, 1, 0}},
    };
    auto pickW = [&](const float* w, int n) {
        float total = 0.0f;
        for (int i = 0; i < n; ++i) total += w[i];
        float t = rnd() * total;
        for (int i = 0; i < n; ++i) {
            if (t < w[i]) return i;
            t -= w[i];
        }
        return n - 1;
    };
    auto paintHouse = [&](Style st) {
        const Palette& P = kPal[st];
        m_paintRoof = pickW(P.roof, 16);
        m_paintTrim = pickW(P.trim, 8);
        m_paintAccent = pick({3, 2, 1.2f, 1.5f, 1, 1, 0.8f, 0.6f});
        return kWallPal[pickW(P.wall, 11)] * (0.9f + 0.1f * rnd());
    };
    auto yashiki = [&](vec2 c, float yaw, float Wd, float D) {
        const vec2 half(Wd * 0.5f, D * 0.5f);
        if (inWater(c, glm::length(half) * 0.5f)) return false;
        const vec2 rg = range(c, half, yaw);
        if (rg.y - rg.x > 3.0f || rg.x < 1.0f) return false;
        if (!isFree(c, half, yaw)) return false;
        auto at = [&](vec2 l) { return c + rot(l, yaw); };
        const vec3 tint = paintHouse(Buke);  // toda la residencia con los mismos colores
        const int nSeg = std::max(1, int(Wd / 20.0f));
        for (int i = 0; i < nSeg; ++i) {
            const vec2 l(-Wd * 0.5f + 10.0f + float(i) * 20.0f + (Wd - float(nSeg) * 20.0f) * 0.5f, D * 0.5f - 3.0f);
            const bool gate = i == nSeg / 2;
            const vec2 p = at(l);
            const float y = ground(p, {10, 3}, yaw) - 0.1f;
            add(gate ? M.yashikiGate : M.nagayaMon, M.nagayaMonLod, W(p), yaw, y, 1.0f, tint);
            if (gate)
                for (float s : {-1.0f, 1.0f}) collide(W(p), yaw, y, {s * 6.0f, 2.5f, 0}, {4.0f, 2.5f, 3.0f});
            else
                collide(W(p), yaw, y, {0, 2.5f, 0}, {10.0f, 2.5f, 3.0f});
        }
        const float fx = float(nSeg) * 10.0f;
        if (fx < half.x - 1.0f)  // tapia hasta las esquinas si la fachada no llega
            for (float s : {-1.0f, 1.0f}) dobeiLine(at({s * fx, half.y - 0.6f}), at({s * half.x, half.y - 0.6f}), M.dobei, M.dobeiLod, tint);
        dobeiLine(at({-half.x, half.y - 0.6f}), at({-half.x, -half.y}), M.dobei, M.dobeiLod, tint);
        dobeiLine(at({half.x, half.y - 0.6f}), at({half.x, -half.y}), M.dobei, M.dobeiLod, tint);
        dobeiLine(at({-half.x, -half.y}), at({half.x, -half.y}), M.dobei, M.dobeiLod, tint);
        claim(c, half, yaw);
        const vec2 gp = at({0.0f, -D * 0.1f});
        const float gy = ground(gp, {14, 10}, yaw) - 0.1f;
        add(M.goten, M.gotenLod, W(gp), yaw, gy, std::min(1.0f, Wd / 60.0f), tint);
        collide(W(gp), yaw, gy, vec3(0, 2.2f, 0) * std::min(1.0f, Wd / 60.0f), vec3(12.0f, 2.2f, 8.0f) * std::min(1.0f, Wd / 60.0f));
        if (Wd > 50.0f) {
            const vec2 kp = at({half.x - 6.0f, -half.y + 6.0f});
            const float ky = ground(kp, {3, 4}, yaw) - 0.1f;
            add(M.kura, M.kuraLod, W(kp), yaw, ky, 1.0f, tint);
            collide(W(kp), yaw, ky, {0, 3.3f, 0}, {2.9f, 3.3f, 3.9f});
        }
        m_paintRoof = -1;
        for (int i = 0; i < int(Wd / 12.0f); ++i) {  // jardin: pinos y arces asomando por encima de la tapia
            const vec2 p = at({-half.x + 4.0f + rnd() * (Wd - 8.0f), D * 0.5f - 9.0f - rnd() * 6.0f});
            const MeshId m0 = rnd() < 0.55f ? jm.pine : rnd() < 0.5f ? jm.maple : jm.sakura;
            const MeshId m1 = m0 == jm.pine ? jm.pineLod : m0 == jm.maple ? jm.mapleLod : jm.sakuraLod;
            const float yaw = rnd() * 6.28f, sc = 0.75f + 0.3f * rnd();
            if (vegetation) m_items.push_back({m0, m1, W(p), yaw, sc, H(p) - 0.2f, packColorRGBA8(vec4(vec3(1.0f), 0.85f)), 170.0f, true});
        }
        ++yashikiCount;
        return true;
    };
    {  // calles de tapias blancas alrededor del foso: residencias de tamanos distintos mirando al castillo
        const float moatOut = 2.0f * kOuterMoatC, street = 12.0f;
        auto rowOf = [&](vec2 from, vec2 to, vec2 face) {  // 'face' = hacia la calle del foso
            const vec2 d = glm::normalize(to - from);
            const float len = glm::length(to - from);
            float t = 0.0f;
            while (t < len - 30.0f) {
                const float Wd = 40.0f + 12.0f * float(int(rnd() * 3.0f)), D = 40.0f + 8.0f * float(int(rnd() * 3.0f));
                const vec2 c = from + d * (t + Wd * 0.5f) - face * (D * 0.5f);
                if (yashiki(c, yawFacing(face), Wd, D)) t += Wd + 4.0f;
                else t += 10.0f;
            }
        };
        const float ex = kInnerHalf.x + moatOut + street, ez = kInnerHalf.y + moatOut + street;
        rowOf({-ex - 60.0f, ez}, {ex - 20.0f, ez}, {0, -1});           // sur
        rowOf({-ex, -ez + 10.0f}, {-ex, ez + 60.0f}, {1, 0});          // oeste
        rowOf({-ex - 70.0f, -ez}, {kNorthGateX - 16.0f, -ez}, {0, 1}); // norte (hasta la cuesta)
        rowOf({kNorthGateX + 16.0f, -ez}, {ex, -ez}, {0, 1});
        rowOf({-ex - 68.0f, -ez + 10.0f}, {-ex - 68.0f, ez + 60.0f}, {-1, 0});  // segunda calle al oeste (mira afuera)
        // calle mayor del barrio samurai: dojo y casa de guardia
        place(M.goten, M.gotenLod, {-ex - 36.0f, ez + 36.0f}, yawFacing({1, 0}), {13, 9}, {0, 2.2f, 0}, {12.0f, 2.2f, 8.0f}, 3.0f, vec3(0.9f));
    }

    // =========================================================================== colina del santuario
    {
        // tunel de torii por la escalinata (de la ciudad a la cima) y en la cima hasta el santuario
        const float x0 = kHill.x + kHillHalf.x;
        claimSeg({kStairX1 + 8.0f, kStairZ}, {kShrine.x, kStairZ}, 3.4f);
        for (float x = kStairX1 - 1.5f; x > kShrine.x + 14.0f; x -= 2.4f) {
            const vec2 p(x, kStairZ);
            add(M.torii, M.torii, W(p), kPi * 0.5f, H(p) - 0.15f, 1.0f, vec3(0.9f + 0.1f * rnd()), -380.0f);
            for (float s : {-1.0f, 1.0f}) collide(W(p), 0.0f, H(p), {0, 1.6f, s * 1.2f}, {0.14f, 1.6f, 0.14f});
        }
        add(jm.torii, jm.torii, W({kStairX1 + 6.0f, kStairZ}), kPi * 0.5f, H({kStairX1 + 6.0f, kStairZ}) - 0.1f, 1.5f, vec3(1.0f), 0.0f);
        // santuario (mira al este, a la escalinata), pagoda y pabellon del mirador
        const vec2 sh = kShrine;
        add(M.hondo, M.hondo, W(sh), yawFacing({1, 0}), ground(sh, {11, 9}, 0.0f) - 0.2f, 0.55f, vec3(1.0f), 0.0f);
        collide(W(sh), yawFacing({1, 0}), ground(sh, {11, 9}, 0.0f), {0, 2.2f, 0}, {9.4f, 2.2f, 7.4f});
        claim(sh, {12, 11}, 0.0f);
        const vec2 pg(kHill.x - 30.0f, kHill.y - 20.0f);
        add(M.pagoda5, M.pagoda5, W(pg), 0.0f, ground(pg, {5, 5}, 0.0f) - 0.2f, 1.0f, vec3(1.0f), 0.0f);
        collide(W(pg), 0.0f, ground(pg, {5, 5}, 0.0f), {0, 14.0f, 0}, {4.0f, 14.0f, 4.0f});
        claim(pg, {6, 6}, 0.0f);
        // mirador sobre la ciudad: casa de te, bancos, sombrillas, zorros y santuarios menores
        const vec2 lk(x0 - 10.0f, kHill.y - 22.0f);
        place(M.machiya[3], M.machiyaLod[3], lk + vec2(-10, -6), yawFacing({1, 0}), {2.7f, 5.0f}, {0, 1.7f, 0}, {2.7f, 1.7f, 5.0f}, 2.0f);
        for (int i = 0; i < 3; ++i) {
            prop(M.bench, lk + vec2(2.0f, -10.0f + 6.0f * float(i)), yawFacing({1, 0}), {1.0f, 0.5f}, {0.95f, 0.26f, 0.4f});
            prop(M.parasol, lk + vec2(3.6f, -8.0f + 6.0f * float(i)), 0.0f, {0, 0}, {0, 0, 0});
        }
        for (int i = 0; i < 7; ++i)
            prop(M.hokora, kShrine + vec2(-6.0f + 4.0f * float(i % 4), (i < 4 ? -20.0f : 20.0f)), yawFacing({0, i < 4 ? 1.0f : -1.0f}), {0.8f, 0.8f},
                 {0.7f, 0.7f, 0.6f});
        for (float s : {-1.0f, 1.0f})
            for (int i = 0; i < 5; ++i) prop(jm.lantern, {x0 - 8.0f - 9.0f * float(i), kStairZ + s * 4.5f}, 0.0f, {0.6f, 0.6f}, {0.4f, 1.0f, 0.4f});
        for (int i = 0; i < 60; ++i) {
            const vec2 p = kHill + vec2((rnd() * 2.0f - 1.0f) * kHillHalf.x * 0.95f, (rnd() * 2.0f - 1.0f) * kHillHalf.y * 0.95f);
            tree(p, pick({4, 3, 3}), 1.0f);
        }
        // cuesta norte del castillo: cerezos a ambos lados
        for (float z = -kInnerHalf.y - 2.0f * kOuterMoatC - 20.0f; z > kHill.y + kHillHalf.y; z -= 14.0f)
            for (float s : {-1.0f, 1.0f}) tree({kNorthGateX + s * 9.0f, z}, 1, 0.9f);
        // estanque de Shinobazu: isla con el pabellon de Benten, puente y cerezos
        const float lv = m_shinobazuLevel - 0.25f;
        add(M.hondo, M.hondo, W(kShinobazu), 0.0f, lv + 0.5f, 0.28f, vec3(1.0f), 0.0f);
        collide(W(kShinobazu), 0.0f, lv + 0.5f, {0, 1.2f, 0}, {5.0f, 1.2f, 4.0f});
        bridge(M.bridgeCanal, kShinobazu + vec2(0, kShinobazuR.y * 0.62f), {0, 1}, 34.0f, 5.6f, 1.4f, lv + 0.5f, 1.0f);
        for (int i = 0; i < 36; ++i) {
            const float a = rnd() * 6.2832f, r = 1.1f + rnd() * 0.35f;
            const vec2 p = kShinobazu + vec2(std::cos(a) * kShinobazuR.x * r, std::sin(a) * kShinobazuR.y * r);
            if (rnd() < 0.3f) willow(p);
            else tree(p, 1, 1.0f);
        }
    }

    // =========================================================================== calles, plazas y muelles
    // reservas: calles principales, plazas, muelles de los canales (antes de cualquier manzana)
    // Calles mayores: polilineas que se doblan (ninguna es una recta de regla, salvo Surugacho, que
    // apunta al torreon y al Fuji, y la subida a la Kaminarimon); los puentes van donde cruzan el agua
    const std::vector<vec2>& river = m_canals[0].pts;
    const std::vector<vec2>& kanda = m_canals[1].pts;
    const std::vector<vec2>& nihon = m_canals[2].pts;
    const std::vector<vec2>& dock = m_canals[3].pts;
    const std::vector<vec2>& tate = m_canals[4].pts;
    const std::vector<vec2>& wood = m_canals[5].pts;
    struct Road {
        std::vector<vec2> pts;
        float w;
    };
    const float kandaAtMain = zOn(kanda, kMainX), kandaAtAsakusa = zOn(kanda, kAsakusaX);
    std::vector<vec2> mainSouth = bendPath({kMainX, kandaAtMain + 10.0f}, {kMainX, coastZ(kMainX) - 10.0f}, 9.0f, 0.3f);
    std::vector<vec2> ote = {{kOteX0, kOteZ}};  // la cuesta de Ote es recta (rampa del terreno); luego se dobla
    for (vec2 p : bendPath({kOteX0 + 56.0f, kOteZ}, {xOn(river, kOteZ) - kRiverHalf - 6.0f, kOteZ}, 6.0f, 2.2f)) ote.push_back(p);
    const std::vector<vec2> eastR = bendPath({xOn(river, kRyogokuZ) + kRiverHalf + 4.0f, kRyogokuZ}, {S1(1065.0f), kRyogokuZ}, 7.0f, 1.4f);
    const std::vector<vec2> eastE = bendPath({xOn(river, kEitaiZ) + kRiverHalf + 4.0f, kEitaiZ}, {S1(1065.0f), kEitaiZ}, -6.0f, 3.1f);
    const std::vector<vec2> east900 = bendPath(S(900.0f, -560.0f), S(900.0f, 480.0f), 10.0f, 0.9f);
    std::vector<Road> roads = {
        {mainSouth, kMainW},                                                                                  // Tori: la calle mayor
        {bendPath({kMainX, S1(-760.0f)}, {kMainX, kandaAtMain - 10.0f}, -5.0f, 4.2f), kRoadW},               // sigue hacia Asakusa
        {ote, kRoadW + 2.0f},                                                                                 // Ote-dori: del castillo al rio
        {{kSurugaA, kSurugaB}, kRoadW},                                                                       // Surugacho
        {{{kAsakusaX, kandaAtAsakusa - 8.0f}, {kAsakusaX, kandaAtAsakusa - 26.0f}}, kRoadW},                  // del puente a la Kaminarimon
        {eastR, kRoadW},                                                                                      // orilla este
        {eastE, kRoadW},
        {east900, kRoadW - 1.0f},
    };
    // paseo maritimo: sigue la costa curva a 12 m del malecon
    std::vector<vec2> prom;
    for (float x = kQuayX0 - 20.0f; x <= S1(1075.0f); x += 16.0f) prom.push_back({x, coastZ(x) - 12.0f});
    roads.push_back({prom, 9.0f});
    // cuestas del talud
    for (const Zaka& zk : kZakas) roads.push_back({{{bluffX(zk.z) - 48.0f, zk.z}, {bluffX(zk.z) + 54.0f, zk.z}}, zk.stairs ? 6.0f : 8.0f});
    // sauces a lo largo de canales y rio (antes de reservar los muelles: quedan en el borde)
    for (const Canal& c : m_canals)
        walkPath(c.pts, 9.0f, c.river ? 22.0f : 16.0f, [&](vec2 p, vec2 d) {
            for (float s : {-1.0f, 1.0f})
                if (rnd() < 0.55f) {
                    const vec2 q = p + d * (rnd() * 4.0f) + perp(d) * s * (c.halfTop + 2.2f);
                    if (H(q) < 5.0f) willow(q);
                }
        });
    for (const Road& r : roads)
        for (size_t i = 0; i + 1 < r.pts.size(); ++i) {
            claimSeg(r.pts[i], r.pts[i + 1], r.w * 0.5f);
            m_paths.push_back({r.pts[i], r.pts[i + 1], r.w * 0.5f + 0.6f});
        }
    // Kudan-zaka (la cuesta sin escalones): faroles de poste a los lados, alternando
    for (const Zaka& zk : kZakas)
        if (!zk.stairs) {
            const float xb = bluffX(zk.z);
            int k = 0;
            for (float x = xb - 42.0f; x <= xb + 42.0f; x += 14.0f, ++k) {
                const float s = (k % 2) ? 1.0f : -1.0f;
                prop(M.andon, {x, zk.z + s * 5.4f}, 0.0f, {0.3f, 0.3f}, {0.15f, 1.1f, 0.15f});
            }
        }
    for (const Canal& c : m_canals)
        for (size_t i = 0; i + 1 < c.pts.size(); ++i) claimSeg(c.pts[i], c.pts[i + 1], c.halfTop + 4.0f);

    // puentes: donde la calle corta el canal (o en el punto dado), a lo ancho del agua
    auto bridgeOn = [&](const std::vector<vec2>& water, vec2 approx, MeshId mesh, float span, float width, float rise) {
        vec2 t;
        const vec2 c = nearestOn(water, approx, &t);
        bridge(mesh, c, perp(t), span, width, rise, kLow + 0.05f);
        return c;
    };
    auto bridgeX = [&](const std::vector<vec2>& water, const std::vector<vec2>& road, vec2 fallback, MeshId mesh, float span, float width,
                       float rise) {
        vec2 hit;
        return bridgeOn(water, crossPaths(road, water, hit) ? hit : fallback, mesh, span, width, rise);
    };
    const vec2 nihonbashiAt = bridgeX(nihon, mainSouth, {kMainX, zOn(nihon, kMainX)}, M.nihonbashi, 28.0f, 8.0f, 2.2f);
    bridgeOn(kanda, {kMainX, kandaAtMain}, M.bridgeCanal, 24.0f, 5.0f, 1.3f);
    bridgeOn(kanda, {kAsakusaX, kandaAtAsakusa}, M.bridgeCanal, 24.0f, 5.0f, 1.3f);
    bridgeOn(nihon, {S1(660.0f), zOn(nihon, S1(660.0f))}, M.bridgeCanal, 24.0f, 5.0f, 1.3f);
    bridgeX(dock, ote, {kDockX, kOteZ}, M.bridgeCanal, 24.0f, 5.0f, 1.3f);
    bridgeOn(dock, {xOn(dock, S1(250.0f)), S1(250.0f)}, M.bridgeCanal, 24.0f, 5.0f, 1.3f);
    bridgeX(tate, east900, S(900.0f, -120.0f), M.bridgeCanal, 24.0f, 5.0f, 1.3f);
    bridgeX(wood, eastE, {S1(960.0f), kEitaiZ}, M.bridgeCanal, 24.0f, 5.0f, 1.3f);
    bridgeOn(wood, {xOn(wood, S1(60.0f)), S1(60.0f)}, M.bridgeCanal, 24.0f, 5.0f, 1.3f);
    auto riverX = [&](float z) { return xOn(river, z); };
    bridgeOn(river, {riverX(kRyogokuZ), kRyogokuZ}, M.ryogoku, 60.0f, 7.0f, 2.8f);
    bridgeOn(river, {riverX(kEitaiZ), kEitaiZ}, M.ryogoku, 60.0f, 7.0f, 2.8f);
    // del puente de Ote al rio la calle sigue al otro lado del canal: el tramo sobre el agua es el puente

    // muelles de piedra en canales, rio y costa, y barcas
    for (const Canal& c : m_canals) {
        // muelle de piedra: por cada orilla, tramos continuos que siguen la curva (una malla por tramo; se
        // corta donde la orilla deja de ser muelle: puentes, rampas, otra agua)
        for (float s : {-1.0f, 1.0f}) {
            std::vector<vec2> run, front;
            auto flush = [&]() {
                if (run.size() >= 2) {
                    vec2 o(0.0f);
                    for (const vec2& p : run) o += p;
                    o /= float(run.size());
                    std::vector<vec2> rel;
                    for (const vec2& p : run) rel.push_back(p - o);
                    batch(buildQuayRun(rel, front, 3.8f, 0.4f), {}, o, 0.0f, kLow + 0.3f - 3.8f, vec3(1.0f), 0.0f, false);
                }
                run.clear(), front.clear();
            };
            walkPath(c.pts, 0.5f, 6.0f, [&](vec2 m, vec2 d) {
                const vec2 nrm = perp(d) * s;
                const vec2 p = m + nrm * c.halfTop;
                const float hb = H(p + nrm * 3.0f);
                if (hb < 2.0f || hb > 4.6f || inWater(p + nrm * 3.0f, 0.0f)) return flush();
                run.push_back(p);
                front.push_back(-nrm);
            });
            flush();
        }
        walkPath(c.pts, 20.0f, c.river ? 34.0f : 46.0f, [&](vec2 m, vec2 d) {
            const vec2 p = m + d * (rnd() * 10.0f) + perp(d) * ((rnd() - 0.5f) * c.halfTop * 1.2f);
            if (H(p) > -1.0f) return;
            m_items.push_back({boat, boat, W(p), std::atan2(-d.y, d.x) + (rnd() - 0.5f) * 0.3f, c.river ? 1.5f : 1.15f, -0.06f,
                               packColorRGBA8(vec4(vec3(0.85f), 0.85f)), 0.0f, true});
        });
    }
    // malecon de piedra frente a la ciudad baja, siguiendo la costa (al oeste y al este, playas)
    for (size_t i = 0; i + 1 < kCoast.size(); ++i) {
        const vec2 a = kCoast[i], b = kCoast[i + 1];
        const float len = glm::length(b - a);
        const vec2 d = (b - a) / len, sea = -perp(d);
        for (float t = 6.2f; t < len; t += 12.4f) {
            const vec2 p = a + d * t;
            if (p.x < kQuayX0 + 4.0f || p.x > kQuayX1 - 8.0f || inWater(p, 1.0f)) continue;
            const float top = H(p - sea * 2.5f);
            add(M.wallBank, M.wallBank, W(p), yawFacing(sea), top + 0.3f - 3.8f, 1.0f, vec3(1.0f), 0.0f);
            collide(W(p), yawFacing(sea), top, {0, 0.6f, 0.2f}, {6.4f, 0.6f, 0.15f});
        }
    }

    // =========================================================================== fachadas
    const vec3 noren[] = {{0.16f, 0.2f, 0.45f}, {0.5f, 0.32f, 0.18f}, {1.0f, 1.0f, 1.0f}, {0.62f, 0.2f, 0.12f},
                          {0.22f, 0.36f, 0.26f}, {0.18f, 0.17f, 0.2f}, {0.75f, 0.6f, 0.3f}};
    // delante de la tienda solo lo que se apoya en el suelo (letrero de pie, barriles, cubos, banco):
    // el noren y el letrero van en la malla de la casa (no hay piezas que atraviesen la fachada)
    int blocks = 0, sentos = 0;
    auto dress = [&](vec2 p, vec2 face, float wv, Style st) {
        const float yaw = yawFacing(face);
        const vec2 front = p + face * 5.0f, side = perp(face);
        const float r = rnd();
        if (r < 0.12f) {  // sakaya: barriles de sake
            prop(M.barrels, front + face * 1.2f - side * (wv * 0.25f), yaw, {1.1f, 0.4f}, {1.0f, 0.7f, 0.35f});
        } else if (r < 0.35f) {
            prop(M.kanban, front + face * 0.9f + side * (wv * 0.36f), yaw, {0.4f, 0.4f}, {0.3f, 0.95f, 0.25f}, noren[pick({1, 1, 1, 1, 0, 0, 1})]);
        } else if (r < 0.42f) {
            prop(M.buckets, front + face * 1.0f + side * (wv * 0.3f), 0.0f, {0.6f, 0.6f}, {0.55f, 0.6f, 0.55f});
        } else if (r < 0.55f && st == Craft) {  // talleres: barriles, madera apoyada o fardos a la puerta
            const int k = pick({2, 1, 1});
            prop(k == 0 ? M.barrels : k == 1 ? M.lumber : M.rice, front + face * 1.3f, yaw, {1.2f, 0.5f}, {1.0f, 0.7f, 0.35f}, vec3(1.0f),
                 k == 1 ? 0.45f : 1.0f);
        } else if (r < 0.6f) {
            prop(M.bench, front + face * 1.0f, yaw, {0, 0}, {0, 0, 0});
        }
    };
    // Hilera de fachadas a lo largo de una calle curva: cada casa se apoya en la cuerda de su tramo y
    // mira a la calle (left: la calle queda a la izquierda del avance, perp(d)); los edificios, detras
    std::vector<std::pair<std::vector<vec2>, int>> rowLog;  // depuracion (HZ_EDO_DUMP): hileras y casas puestas
    auto frontRowPath = [&](const std::vector<vec2>& pts, bool left, Style st) {
        rowLog.push_back({pts, 0});
        const size_t logI = rowLog.size() - 1;
        std::vector<float> acc{0.0f};
        for (size_t i = 0; i + 1 < pts.size(); ++i) acc.push_back(acc.back() + glm::length(pts[i + 1] - pts[i]));
        const float len = acc.back();
        auto at = [&](float s) {
            s = glm::clamp(s, 0.0f, len);
            size_t i = 1;
            while (i + 1 < acc.size() && acc[i] < s) ++i;
            return glm::mix(pts[i - 1], pts[i], (s - acc[i - 1]) / std::max(acc[i] - acc[i - 1], 1e-4f));
        };
        // la casa ocupa la cuerda [t, t + w]: centro, direccion y normal hacia la calle
        auto frame = [&](float t, float w, vec2& mid, vec2& d, vec2& face) {
            const vec2 a = at(t), b = at(t + w);
            d = glm::length(b - a) > 1e-3f ? glm::normalize(b - a) : vec2(1, 0);
            face = left ? perp(d) : -perp(d);
            mid = (a + b) * 0.5f;
        };
        float t = 0.0f;
        while (t < len - 4.0f) {
            vec2 mid, d, face;
            frame(t, 5.8f, mid, d, face);
            const bool waterSide = inWater(mid + face * 12.0f, 2.0f);
            if (st == Dock || waterSide) {  // almacenes kura (algunos negros de tres plantas)
                if (t + 5.8f > len) break;
                const vec2 p = mid - face * 3.9f;
                const float yaw = yawFacing(face);
                const bool black = rnd() < 0.3f;
                const vec3 tint = paintHouse(Dock);
                const bool ok = place(black ? M.kuroKura : M.kura, black ? M.kuroKuraLod : M.kuraLod, p, yaw, {2.9f, 3.9f}, {0, black ? 4.8f : 3.3f, 0},
                                      {2.9f, black ? 4.8f : 3.3f, 3.9f}, 2.5f, tint);
                m_paintRoof = -1;
                if (ok) {
                    if (rnd() < 0.25f) prop(rnd() < 0.5f ? M.rice : M.barrels, p + face * 5.4f + d * 1.5f, yawFacing(d), {1.2f, 0.5f}, {1.0f, 0.7f, 0.45f});
                    t += 5.8f + (rnd() < 0.3f ? 1.5f : 0.6f);
                } else {
                    t += 1.0f;
                }
                continue;
            }
            // fachadas: machiya de 1-2 plantas (4 anchos), casa de tres plantas, posada, almacen negro,
            // casa de tablas y casa de barro; cada barrio con su mezcla
            struct Facade {
                MeshId mesh, lod;
                float w, depth, bodyH;
                bool shop;  // tienda abierta: noren en la malla, color de tela por oficio
            };
            const Facade fac[] = {
                {M.machiya[0], M.machiyaLod[0], 5.4f, 5.0f, 2.6f, false}, {M.machiya[1], M.machiyaLod[1], 7.2f, 5.0f, 2.6f, true},
                {M.machiya[2], M.machiyaLod[2], 9.0f, 5.0f, 2.6f, true},  {M.machiya[3], M.machiyaLod[3], 5.4f, 5.0f, 1.7f, false},
                {M.machiya3, M.machiya3Lod, 7.2f, 5.0f, 4.8f, true},      {M.hatago, M.hatagoLod, 12.0f, 5.0f, 3.2f, true},
                {M.kuroKura, M.kuroKuraLod, 5.8f, 3.9f, 4.8f, false},     {M.itabuki, M.itabukiLod, 6.4f, 3.6f, 1.4f, false},
                {M.tsuchikabe, M.tsuchikabeLod, 7.0f, 4.0f, 2.0f, false},
            };
            int v;
            if (st == Craft) v = pick({4, 1, 0, 5, 1, 0, 0, 3, 2});
            else if (st == Merchant) v = pick({1, 4, 3, 1, 3, 2, 2, 0, 0});
            else v = pick({4, 3, 1, 3, 2, 2, 1, 2, 2});
            if (t + fac[v].w > len + 0.3f) {
                if (len - t >= 5.4f) v = 0;
                else break;
            }
            const Facade& F = fac[v];
            frame(t, F.w, mid, d, face);
            vec2 p = mid - face * F.depth;
            const float yaw = yawFacing(face);
            const vec3 tint = paintHouse(st);
            // si choca (calle curva, esquina), se retranquea un poco antes de rendirse
            bool ok = false;
            for (float back : {0.0f, 1.2f, 2.4f}) {
                p = mid - face * (F.depth + back);
                if ((ok = place(F.mesh, F.lod, p, yaw, {F.w * 0.5f, F.depth}, {0, F.bodyH, 0}, {F.w * 0.5f, F.bodyH, F.depth}, 3.2f, tint))) break;
            }
            m_paintRoof = -1;
            if (ok) {
                ++rowLog[logI].second;
                if (F.shop || rnd() < 0.4f) dress(p + face * (F.depth - 5.0f), face, F.w, st);
                t += F.w + (rnd() < 0.12f ? 0.6f : 0.0f);
            } else {
                t += 1.0f;
            }
        }
    };
    // hilera recta (from -> to), con 'face' hacia la calle
    auto frontRow = [&](vec2 from, vec2 to, vec2 face, Style st) {
        frontRowPath({from, to}, glm::dot(face, perp(to - from)) > 0.0f, st);
    };
    // Surugacho: la calle en diagonal, con grandes tiendas a ambos lados mirando al torreon y al Fuji
    {
        const vec2 d = glm::normalize(kSurugaB - kSurugaA), n = perp(d);
        for (float s : {-1.0f, 1.0f}) {
            const vec2 off = n * s * 5.5f;
            if (s > 0) frontRow(kSurugaA + off + d * 4.0f, kSurugaB + off - d * 4.0f, -n * s, Merchant);
            else frontRow(kSurugaB + off - d * 4.0f, kSurugaA + off + d * 4.0f, -n * s, Merchant);
        }
        for (float t = 30.0f; t < glm::length(kSurugaB - kSurugaA) - 20.0f; t += 60.0f)
            prop(M.buckets, kSurugaA + d * t + n * 4.0f, 0.0f, {0.6f, 0.6f}, {0.55f, 0.6f, 0.55f});
    }
    // fachadas al paseo maritimo (ciudad baja)
    {
        const float riverMouth = xOn(river, coastZ(xOn(river, S1(500.0f))) - 12.0f);
        std::vector<vec2> run;
        auto flush = [&]() {
            if (run.size() >= 2) {
                const float mx = (run.front().x + run.back().x) * 0.5f;
                frontRowPath(run, true, mx > kDockX && mx < riverMouth ? Dock : Mixed);
            }
            run.clear();
        };
        for (size_t i = 0; i < prom.size(); ++i) {
            const vec2 a = prom[i];
            const bool gap = std::abs(a.x - xOn(dock, a.y)) < 14.0f || std::abs(a.x - xOn(mainSouth, a.y)) < 12.0f ||
                             std::abs(a.x - riverMouth) < kRiverHalf + 14.0f;
            if (gap) {
                flush();
                continue;
            }
            const vec2 d = glm::normalize(prom[std::min(i + 1, prom.size() - 1)] - prom[i > 0 ? i - 1 : 0]);
            run.push_back(a - perp(d) * 5.2f);  // la calle queda al sur (mar): fachadas al norte
        }
        flush();
    }

    // =========================================================================== lugares con nombre
    // Nihonbashi: el tablon de edictos al sur del puente y el mercado de pescado al norte
    {  // al pie sur del puente: el tablon de edictos, puestos de comida, faroles y un sauce
        const vec2 c(xOn(mainSouth, nihonbashiAt.y + 22.0f), nihonbashiAt.y + 22.0f);
        claim(c, {20, 9}, 0.0f);
        prop(M.kosatsu, c + vec2(-14.0f, 2.0f), yawFacing({1, -1}), {0, 0}, {3.4f, 1.5f, 1.2f}, vec3(1.0f), 1.0f, 300.0f);
        prop(M.buckets, c + vec2(15.0f, 5.0f), 0.0f, {0, 0}, {0.55f, 0.6f, 0.55f});
        for (int i = 0; i < 3; ++i) prop(M.yatai, c + vec2(10.0f + 3.5f * float(i), -3.0f + 2.5f * float(i)), yawFacing({-1, 0}), {0, 0}, {1.0f, 0.6f, 0.6f});
        for (float s : {-1.0f, 1.0f}) prop(jm.lantern, c + vec2(s * 6.0f, -12.0f), 0.0f, {0, 0}, {0.4f, 1.0f, 0.4f});
        for (int i = 0; i < 2; ++i) {
            prop(M.bench, c + vec2(-17.0f + 3.0f * float(i), -6.0f), yawFacing({1, 0}), {0, 0}, {0.95f, 0.26f, 0.4f});
            prop(M.chochin, c + vec2(-8.0f + 16.0f * float(i), 8.0f), yawFacing({0, -1}), {0, 0}, {0, 0, 0});
        }
    }
    for (float x = nihonbashiAt.x + 20.0f; x < xOn(river, nihonbashiAt.y) - kRiverHalf - 14.0f; x += 13.0f) {
        vec2 t;
        const vec2 q = nearestOn(nihon, {x, zOn(nihon, x)}, &t);
        const vec2 n = t.x > 0.0f ? -perp(t) : perp(t);  // hacia el norte (lejos del agua)
        const vec2 p = q + n * (kCanalHalf + 4.0f + 3.4f);
        const float yaw = yawFacing(-n);
        prop(M.fishShed, p, yaw, {6.3f, 3.3f}, {0, 0, 0}, vec3(0.9f + 0.1f * rnd()), 1.0f, 260.0f);
        for (float s : {-1.0f, 1.0f}) collide(W(p), yaw, H(p), {s * 5.6f, 1.4f, 0}, {0.12f, 1.4f, 2.4f});
        if (rnd() < 0.5f) prop(M.barrels, p + vec2(rnd() * 6.0f - 3.0f, -5.5f), rnd() * 6.28f, {1.1f, 0.5f}, {1.0f, 0.7f, 0.4f});
    }
    // la calle mayor: mobiliario pegado a las fachadas (cubos contra incendios, puestos, carteles, bancos con sombrilla),
    // sin tocar los cruces, el puente ni la plaza; el centro queda libre para circular
    for (float z = kandaAtMain + 24.0f; z < coastZ(kMainX) - 30.0f; z += 15.0f + 8.0f * rnd()) {
        if (std::abs(z - nihonbashiAt.y) < 34.0f || std::abs(z - kOteZ) < 10.0f || std::abs(z - kSurugaB.y) < 12.0f) continue;
        const float s = rnd() < 0.5f ? -1.0f : 1.0f;
        const float x = xOn(mainSouth, z), dx = xOn(mainSouth, z + 2.0f) - xOn(mainSouth, z - 2.0f);
        const vec2 side = glm::normalize(vec2(4.0f, -dx));  // normal de la calle (hacia +x)
        const vec2 p = vec2(x, z) + side * s * (kMainW * 0.5f - 0.3f);
        const float yaw = yawFacing(-side * s);
        switch (pick({3, 2, 2, 2})) {
            case 0: prop(M.buckets, p, yaw, {0, 0}, {0.55f, 0.6f, 0.55f}); break;
            case 1: prop(M.yatai, p + vec2(-s * 0.6f, 0), yaw, {0, 0}, {1.0f, 0.6f, 0.6f}); break;
            case 2: prop(M.kanban, p, yaw, {0, 0}, {0.4f, 0.8f, 0.2f}); break;
            default:
                prop(M.bench, p, yaw, {0, 0}, {0.95f, 0.26f, 0.4f});
                prop(M.parasol, p + vec2(s * 0.8f, 1.2f), 0.0f, {0, 0}, {0, 0, 0}, rnd() < 0.5f ? vec3(0.85f, 0.2f, 0.15f) : vec3(0.2f, 0.3f, 0.6f));
                break;
        }
    }
    // Hirokoji de Ryogoku: barracas de espectaculos, puestos, casas de te; dos teatros al sur
    {
        const vec2 c = kPlaza;
        claim(c, kPlazaHalf, 0.0f);
        for (int i = 0; i < 3; ++i) {
            const vec2 p = c + vec2(-30.0f + 30.0f * float(i), -kPlazaHalf.y + 8.0f);
            prop(M.tent, p, yawFacing({0, 1}), {0, 0}, {6.0f, 2.2f, 4.0f}, vec3(0.85f + 0.15f * rnd()), 1.0f, 400.0f);
            for (float s : {-1.0f, 1.0f})
                prop(M.nobori, p + vec2(s * 7.5f, 5.0f), 0.0f, {0, 0}, {0, 0, 0},
                     pick({1, 1, 1}) == 0 ? vec3(0.85f, 0.2f, 0.15f) : rnd() < 0.5f ? vec3(0.2f, 0.3f, 0.6f) : vec3(1.0f), 1.0f, 300.0f);
        }
        for (int i = 0; i < 9; ++i) {
            const vec2 p = c + vec2(-30.0f + rnd() * 56.0f, -8.0f + rnd() * 22.0f);
            prop(M.yatai, p, rnd() * 6.28f, {1.6f, 1.2f}, {1.0f, 0.6f, 0.6f});
        }
        for (int i = 0; i < 4; ++i) {  // casas de te junto a la cabeza del puente
            const vec2 p = c + vec2(kPlazaHalf.x - 6.0f, -20.0f + 10.0f * float(i));
            prop(M.bench, p, yawFacing({-1, 0}), {1.0f, 0.5f}, {0.95f, 0.26f, 0.4f});
            prop(M.parasol, p + vec2(1.6f, 1.0f), 0.0f, {0, 0}, {0, 0, 0});
        }
        for (float x = -30.0f; x <= 30.0f; x += 12.0f) prop(M.chochin, c + vec2(x, kPlazaHalf.y - 2.0f), yawFacing({0, -1}), {0, 0}, {0, 0, 0});
        for (int i = 0; i < 2; ++i) {
            const vec2 p = c + vec2(-24.0f + 50.0f * float(i), kPlazaHalf.y + 12.0f);
            place(M.theatre, M.theatre, p, yawFacing({0, -1}), {14.0f, 11.0f}, {0, 4.3f, 0}, {14.0f, 4.3f, 11.0f}, 2.0f, vec3(1.0f), true, 0.0f);
            for (float s : {-1.0f, 1.0f})
                for (int k = 0; k < 3; ++k)
                    prop(M.nobori, p + vec2(s * (4.0f + 3.0f * float(k)), -12.5f), 0.0f, {0, 0}, {0, 0, 0},
                         k == 1 ? vec3(0.85f, 0.2f, 0.15f) : vec3(1.0f), 1.0f, 300.0f);
        }
        prop(M.firetower, c + vec2(-kPlazaHalf.x + 4.0f, -kPlazaHalf.y + 4.0f), 0.0f, {0, 0}, {1.2f, 6.0f, 1.2f}, vec3(1.0f), 1.0f, 1200.0f);
    }
    // Asakusa: Kaminarimon, Nakamise, Hozomon, hondo y pagoda
    {
        const float ax = kAsakusaX, kz = kandaAtAsakusa;
        auto gy = [&](vec2 p, vec2 h) { return ground(p, h, 0.0f) - 0.1f; };
        const vec2 km(ax, kz - 30.0f), hz(ax, kz - 72.0f), hd(ax, kz - 110.0f), pg(ax - 30.0f, kz - 98.0f);
        add(M.kaminarimon, M.kaminarimon, W(km), 0.0f, gy(km, {7, 3}), 1.0f, vec3(1.0f), 0.0f);
        for (float x : {-5.5f, -2.0f, 2.0f, 5.5f}) collide(W(km), 0.0f, gy(km, {7, 3}), {x, 3.2f, 0}, {0.6f, 3.2f, 2.5f});
        // la Kaminarimon no esta sola: tiendas de recuerdos a ambos lados de la calle del puente y una fachada
        // continua a lo largo del recinto, con la puerta como unico hueco (se ve el farol rojo desde el puente)
        frontRow({ax - 5.5f, kz - kCanalHalf - 5.0f}, {ax - 5.5f, km.y + 5.0f}, {1, 0}, Merchant);
        frontRow({ax + 5.5f, km.y + 5.0f}, {ax + 5.5f, kz - kCanalHalf - 5.0f}, {-1, 0}, Merchant);
        frontRow({ax - 44.0f, km.y - 5.0f}, {ax - 13.0f, km.y - 5.0f}, {0, 1}, Merchant);
        frontRow({ax + 13.0f, km.y - 5.0f}, {ax + 44.0f, km.y - 5.0f}, {0, 1}, Merchant);
        for (float s : {-1.0f, 1.0f}) prop(M.nobori, km + vec2(s * 10.5f, 5.0f), 0.0f, {0, 0}, {0, 0, 0}, vec3(0.9f, 0.2f, 0.15f), 1.0f, 300.0f);
        add(M.sanmon, M.sanmon, W(hz), 0.0f, gy(hz, {12, 5}), 1.0f, vec3(1.0f), 0.0f);
        for (float x : {-11.0f, -5.5f, 5.5f, 11.0f}) collide(W(hz), 0.0f, gy(hz, {12, 5}), {x, 6.0f, 0}, {0.6f, 6.0f, 4.5f});
        add(M.hondo, M.hondo, W(hd), 0.0f, gy(hd, {19, 15}), 1.0f, vec3(1.0f), 0.0f);
        collide(W(hd), 0.0f, gy(hd, {19, 15}), {0, 4.0f, 0}, {17.0f, 4.0f, 13.5f});
        add(M.pagoda5, M.pagoda5, W(pg), 0.0f, gy(pg, {5, 5}), 1.0f, vec3(1.0f), 0.0f);
        collide(W(pg), 0.0f, gy(pg, {5, 5}), {0, 14.0f, 0}, {4.0f, 14.0f, 4.0f});
        for (float z = km.y - 8.0f; z > hz.y + 8.0f; z -= 5.4f)
            for (float s : {-1.0f, 1.0f}) {
                const vec2 p(ax + s * 8.5f, z);
                const float yaw = yawFacing({-s, 0});
                add(M.stall, M.stall, W(p), yaw, gy(p, {2.5f, 2.5f}), 1.0f, vec3(0.9f + 0.1f * rnd()));
                collide(W(p), yaw, gy(p, {2.5f, 2.5f}), {0, 1.3f, -0.6f}, {2.4f, 1.3f, 1.4f});
                if (rnd() < 0.35f) prop(M.chochin, p + vec2(-s * 2.6f, 0), yawFacing({-s, 0}), {0, 0}, {0, 0, 0});
            }
        for (int i = 0; i < 4; ++i)
            for (float s : {-1.0f, 1.0f}) prop(jm.lantern, {ax + s * 9.0f, hz.y - 11.0f - float(i) * 6.0f}, 0.0f, {0, 0}, {0.4f, 1.0f, 0.4f});
        for (int i = 0; i < 3; ++i) prop(M.yatai, {ax + 24.0f + rnd() * 10.0f, hz.y - 18.0f - 7.0f * float(i)}, rnd() * 6.28f, {1.6f, 1.2f}, {1.0f, 0.6f, 0.6f});
        prop(M.buckets, {ax + 12.0f, hz.y - 10.0f}, 0.0f, {0.6f, 0.6f}, {0.55f, 0.6f, 0.55f});
        for (int i = 0; i < 14; ++i) tree({ax - 40.0f + rnd() * 80.0f, hd.y - 26.0f + rnd() * 10.0f}, pick({3, 4, 2}), 1.0f);
        for (int i = 0; i < 6; ++i) tree({ax + 24.0f + rnd() * 12.0f, hd.y - 14.0f + rnd() * 44.0f}, 1, 1.0f);
        claim({ax, hz.y - 8.0f}, {42, 58}, 0.0f);
    }
    // orilla este: sala de sumo frente al puente, estanques de la madera y santuario de Hachiman con su feria
    {
        const vec2 sm(riverX(kRyogokuZ + 30.0f) + kRiverHalf + 22.0f, kRyogokuZ + 30.0f);
        place(M.hondo, M.hondo, sm, yawFacing({0, -1}), {12, 10}, {0, 4.0f, 0}, {17.0f, 4.0f, 13.5f}, 2.0f, vec3(1.0f), true, 0.0f, 0.62f);
        for (int i = 0; i < 6; ++i)
            prop(M.nobori, sm + vec2(-15.0f + 6.0f * float(i), -16.0f), 0.0f, {0, 0}, {0, 0, 0},
                 i % 2 ? vec3(0.2f, 0.3f, 0.6f) : vec3(0.95f, 0.9f, 0.8f), 1.0f, 300.0f);
        for (vec2 p : kLogPonds) {
            for (int i = 0; i < 7; ++i) {
                const vec2 q = p + vec2((rnd() - 0.5f) * kLogPondHalf.x * 1.4f, (rnd() - 0.5f) * kLogPondHalf.y * 1.5f);
                add(M.logs, M.logs, W(q), rnd() * 6.28f, -0.05f, 1.0f, vec3(0.9f + 0.1f * rnd()), -400.0f);
            }
            for (float z = -kLogPondHalf.y + 6.0f; z < kLogPondHalf.y - 4.0f; z += 8.0f)
                for (float s : {-1.0f, 1.0f}) {
                    const vec2 q = p + vec2(s * (kLogPondHalf.x + 4.5f), z);
                    if (prop(M.lumber, q, yawFacing({-s, 0}), {3.2f, 1.0f}, {3.0f, 2.3f, 0.8f}, vec3(0.9f + 0.1f * rnd()))) continue;
                }
        }
        const vec2 hm = S(905.0f, 425.0f);
        place(M.hondo, M.hondo, hm, yawFacing({0, -1}), {12, 10}, {0, 4.0f, 0}, {17.0f, 4.0f, 13.5f}, 2.0f, vec3(1.0f), true, 0.0f, 0.55f);
        add(jm.torii, jm.torii, W(hm + vec2(0, -34.0f)), 0.0f, H(hm + vec2(0, -34.0f)) - 0.1f, 1.3f, vec3(1.0f), 0.0f);
        for (int i = 0; i < 4; ++i)
            for (float s : {-1.0f, 1.0f}) prop(jm.lantern, hm + vec2(s * 5.0f, -28.0f + 5.0f * float(i)), 0.0f, {0, 0}, {0.4f, 1.0f, 0.4f});
        for (int i = 0; i < 10; ++i) prop(M.yatai, hm + vec2(-24.0f + rnd() * 48.0f, -44.0f + rnd() * 14.0f), rnd() * 6.28f, {1.6f, 1.2f}, {1.0f, 0.6f, 0.6f});
        for (int i = 0; i < 8; ++i) prop(M.nobori, hm + vec2(-26.0f + 7.4f * float(i), -52.0f), 0.0f, {0, 0}, {0, 0, 0}, vec3(0.9f, 0.2f, 0.15f), 1.0f, 300.0f);
        for (int i = 0; i < 18; ++i) tree(hm + vec2(-40.0f + rnd() * 80.0f, 10.0f + rnd() * 20.0f), pick({3, 2, 1}), 1.0f);
        // la feria del santuario: barracas de espectaculos a los lados, casetas de te y un escenario de kagura
        for (float s : {-1.0f, 1.0f}) {
            for (int i = 0; i < 2; ++i) {
                const vec2 p = hm + vec2(s * 31.0f, -42.0f + 16.0f * float(i));
                prop(M.tent, p, yawFacing({-s, 0}), {4.5f, 3.5f}, {6.0f, 2.2f, 4.0f}, vec3(0.85f + 0.15f * rnd()), 1.0f, 400.0f);
                prop(M.nobori, p + vec2(-s * 6.0f, 5.5f), 0.0f, {0, 0}, {0, 0, 0}, noren[pick({1, 2, 1, 1, 0, 1})], 1.0f, 300.0f);
            }
            for (int i = 0; i < 3; ++i) {
                const vec2 p = hm + vec2(s * 14.0f, -12.0f + 7.0f * float(i));
                prop(M.bench, p, yawFacing({-s, 0}), {1.0f, 0.4f}, {1.0f, 0.3f, 0.4f});
                if (i == 1) prop(M.parasol, p + vec2(s * 1.5f, 0), 0.0f, {0, 0}, {0, 0, 0}, vec3(0.85f, 0.2f, 0.15f));
            }
        }
        prop(M.chochin, hm + vec2(0, -30.0f), 0.0f, {0, 0}, {0, 0, 0}, vec3(1.0f), 1.6f, 300.0f);
        claim(hm, {40, 60}, 0.0f);
    }
    // litoral: faro y embarcaderos, jardin del litoral, isla de los pescadores y baterias
    {
        prop(M.lighthouse, {kDockX + 22.0f, coastZ(kDockX + 22.0f) - 5.0f}, 0.0f, {2.4f, 2.4f}, {2.2f, 3.5f, 2.2f}, vec3(1.0f), 1.0f, 1200.0f);
        for (float x : {S1(380.0f), S1(520.0f), S1(700.0f)}) {
            const float cz = coastZ(x), top = H({x, cz - 3.0f});
            const float yaw = std::atan2(coastZ(x + 5.0f) - coastZ(x - 5.0f), 10.0f);  // perpendicular a la costa
            add(M.pier, M.pier, W({x, cz}), -yaw, top - 3.1f, 1.0f, vec3(0.9f + 0.1f * rnd()), -400.0f);
            collide(W({x, cz}), -yaw, top - 0.1f, {0, 0, 6.0f}, {1.6f, 0.1f, 6.0f});
            for (float s : {-1.0f, 1.0f})
                m_items.push_back({boat, boat, W({x + s * 4.5f, cz + 7.0f + 4.0f * rnd()}), kPi * 0.5f + (rnd() - 0.5f) * 0.4f, 1.2f, -0.06f,
                                   packColorRGBA8(vec4(vec3(0.85f), 0.85f)), 0.0f, true});
        }
        for (float x = kQuayX0; x < S1(1060.0f); x += 15.0f)  // pinos del paseo
            if (rnd() < 0.7f) tree({x + rnd() * 4.0f, coastZ(x) - 6.0f}, 0, 0.9f);
        // playas: pinos torcidos, barcas varadas y redes
        for (float x = S1(-600.0f); x < S1(1250.0f); x += 11.0f) {
            if (x > kQuayX0 - 30.0f && x < kQuayX1 + 20.0f) continue;
            const float cz = coastZ(x);
            if (rnd() < 0.45f) tree({x + rnd() * 6.0f, cz - 30.0f - rnd() * 25.0f}, 0, 0.75f + 0.3f * rnd());
            if (rnd() < 0.12f) {
                const vec2 p(x, cz - 6.0f - rnd() * 8.0f);
                if (H(p) > 0.3f && H(p) < 2.5f)
                    m_items.push_back({boat, boat, W(p), kPi * 0.5f + (rnd() - 0.5f) * 0.8f, 1.1f, H(p) - 0.15f,
                                       packColorRGBA8(vec4(vec3(0.8f), 0.8f)), 0.0f, true});
            }
            if (rnd() < 0.05f) prop(M.dyeRack, {x, cz - 20.0f}, yawFacing({0, 1}), {3.4f, 0.4f}, {3.0f, 4.5f, 0.2f}, vec3(0.45f, 0.38f, 0.3f), 0.7f, 500.0f);
        }
        // jardin del litoral (Hama-goten): tapia, estanque con isla y casa de te, pinos y arces
        const vec2 gc = kGardenPond;
        const vec2 gh = kGardenHalf;
        dobeiLine(gc + vec2(-gh.x, -gh.y), gc + vec2(gh.x, -gh.y), M.dobei, M.dobeiLod);
        dobeiLine(gc + vec2(-gh.x, -gh.y), gc + vec2(-gh.x, gh.y - 8.0f), M.dobei, M.dobeiLod);
        dobeiLine(gc + vec2(gh.x, -gh.y), gc + vec2(gh.x, gh.y - 8.0f), M.dobei, M.dobeiLod);
        add(M.chaya, M.chayaLod, W(gc), 0.0f, m_gardenLevel + 0.35f, 1.0f, vec3(1.0f), 0.0f);
        collide(W(gc), 0.0f, m_gardenLevel + 0.35f, {0, 1.5f, 0}, {4.0f, 1.5f, 3.2f});
        bridge(M.bridgeCanal, gc + vec2(kGardenPondR.x * 0.6f, 0), {1, 0}, 24.0f, 5.0f, 1.3f, m_gardenLevel + 0.35f, 0.75f);
        for (int i = 0; i < 30; ++i) {
            const vec2 p = gc + vec2((rnd() * 2.0f - 1.0f) * (gh.x - 6.0f), -gh.y + 6.0f + rnd() * (2.0f * gh.y - 12.0f));
            const vec2 q = (p - gc) / kGardenPondR;
            if (glm::dot(q, q) < 1.5f) continue;
            tree(p, pick({5, 1, 3}), 0.95f);
        }
        claim(gc, gh, 0.0f);
        // isla de Tsukuda: casas de pescadores, redes tendidas, santuario y barcas
        const vec2 tc = kTsukuda;
        for (int i = 0; i < 4; ++i) {
            const vec2 p = tc + vec2(-30.0f + 20.0f * float(i), -12.0f);
            prop(M.nagaya, p, rnd() < 0.5f ? 0.0f : kPi, {9.0f, 2.6f}, {9.0f, 1.4f, 2.5f}, vec3(0.9f + 0.1f * rnd()), 1.0f, 900.0f, H(p) - 0.12f);
        }
        for (int i = 0; i < 4; ++i)
            prop(M.dyeRack, tc + vec2(-36.0f + 18.0f * float(i), 10.0f), 0.0f, {3.4f, 0.4f}, {3.0f, 4.5f, 0.2f}, vec3(0.45f, 0.38f, 0.3f), 0.7f, 500.0f);
        prop(M.hokora, tc + vec2(40.0f, 0.0f), yawFacing({-1, 0}), {1, 1}, {0.7f, 0.7f, 0.6f});
        add(M.torii, M.torii, W(tc + vec2(34.0f, 0.0f)), kPi * 0.5f, H(tc + vec2(34.0f, 0.0f)) - 0.1f, 1.0f, vec3(1.0f), -380.0f);
        for (int i = 0; i < 8; ++i) {
            const float a = float(i) * 0.785f;
            m_items.push_back({boat, boat, W(tc + vec2(std::cos(a) * (kTsukudaHalf.x + 14.0f), std::sin(a) * (kTsukudaHalf.y + 12.0f))), a + kPi * 0.5f, 1.2f,
                               -0.06f, packColorRGBA8(vec4(vec3(0.85f), 0.85f)), 0.0f, true});
        }
        for (int i = 0; i < 6; ++i) tree(tc + vec2(-45.0f + rnd() * 90.0f, 18.0f + rnd() * 8.0f), 0, 0.9f);
        // baterias: recinto cuadrado de piedra con pinos
        for (vec2 b : kBatteries) {
            for (vec2 n : {vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1)})
                for (float t = -kBatteryHalf + 6.2f; t < kBatteryHalf; t += 12.4f) {
                    const vec2 p = b + n * kBatteryHalf + perp(n) * t;
                    add(M.wallBank, M.wallBank, W(p), yawFacing(n), 2.6f + 0.3f - 3.8f, 1.0f, vec3(1.0f), 0.0f);
                }
            for (int i = 0; i < 10; ++i) tree(b + vec2((rnd() - 0.5f) * 50.0f, (rnd() - 0.5f) * 50.0f), 0, 0.8f);
            prop(M.nagaya, b, 0.0f, {9.0f, 2.6f}, {9.0f, 1.4f, 2.5f}, vec3(1.0f), 1.0f, 900.0f);
        }
        // playa oeste: casas de te de paja y casas de pescadores mirando al mar
        for (float x = S1(-330.0f); x < S1(-60.0f); x += 9.0f + 6.0f * rnd()) {
            const vec2 p(x, coastZ(x) - 44.0f - 8.0f * rnd());
            const bool tea = rnd() < 0.55f;
            const bool ok = tea ? place(M.chaya, M.chayaLod, p, yawFacing({0, 1}), {4.2f, 3.4f}, {0, 1.5f, 0}, {4.0f, 1.5f, 3.2f}, 2.5f, vec3(0.9f + 0.1f * rnd()))
                                : place(M.itabuki, M.itabukiLod, p, yawFacing({0, 1}), {3.2f, 3.6f}, {0, 1.4f, 0}, {3.0f, 1.4f, 3.4f}, 2.5f, vec3(0.9f + 0.1f * rnd()));
            if (!ok) continue;
            if (tea && rnd() < 0.7f) {
                prop(M.bench, p + vec2(0, 5.2f), 0.0f, {0, 0}, {0, 0, 0});
                if (rnd() < 0.5f) prop(M.parasol, p + vec2(1.5f, 6.0f), 0.0f, {0, 0}, {0, 0, 0});
                if (rnd() < 0.5f) prop(M.chochin, p + vec2(-2.6f, 3.8f), yawFacing({0, 1}), {0, 0}, {0, 0, 0});
            }
        }
    }
    // talud entre la meseta y la ciudad baja: cerezos y pinos (menos en las cuestas)
    for (size_t i = 0; i + 1 < kBluff.size(); ++i) {
        const vec2 a = kBluff[i], b = kBluff[i + 1];
        const float len = glm::length(b - a);
        const vec2 d = (b - a) / len;
        for (float t = 0.0f; t < len; t += 6.0f) {
            const vec2 p = a + d * t + perp(d) * ((rnd() - 0.5f) * 40.0f);
            const float h = H(p);
            const vec2 rg = range(p, {2, 2}, 0.0f);
            if (rg.y - rg.x > 0.9f && h > 4.0f && h < m_lp + 3.0f && !inWater(p, 3.0f)) tree(p, pick({4, 3, 1}), 0.95f);
        }
    }
    // torres de vigia: una por barrio, hitos para orientarse
    for (vec2 p : {S(330, -470), S(560, 140), S(1010, -420), S(320, 330), S(700, 60)})
        prop(M.firetower, p, 0.0f, {1.6f, 1.6f}, {1.2f, 6.0f, 1.2f}, vec3(1.0f), 1.0f, 1200.0f);

    // =========================================================================== manzanas por barrios
    // Cada borde del barrio puede seguir una calle mayor, un canal o el rio (su eje y su semiancho con
    // margen): las manzanas se adaptan a la curva y las hileras no chocan con el agua ni con la calzada
    struct Edge {
        const std::vector<vec2>* pts = nullptr;
        float half = 0.0f;
    };
    struct District {
        vec2 lo, hi;     // extension
        vec2 pitch;      // paso de la reticula (manzana + calle)
        float street;    // ancho de calle
        Style style;
        Edge w = {}, e = {}, n = {}, s = {};
    };
    const Edge eMain{&mainSouth, kMainW * 0.5f + 0.6f}, eRiver{&river, kRiverHalf + 4.6f};
    const Edge eKanda{&kanda, kCanalHalf + 4.6f}, eNihon{&nihon, kCanalHalf + 4.6f}, eDock{&dock, kCanalHalf + 4.6f};
    const Edge eTate{&tate, kCanalHalf + 4.6f}, eWood{&wood, kCanalHalf + 4.6f}, eOte{&ote, kRoadW * 0.5f + 1.6f};
    const Edge e900{&east900, (kRoadW - 1.0f) * 0.5f + 0.6f}, eEastR{&eastR, kRoadW * 0.5f + 0.6f}, eEastE{&eastE, kRoadW * 0.5f + 0.6f};
    const Edge eProm{&prom, 4.5f + 0.6f};
    const District districts[] = {
        // manzanas compactas (paso 44-58 m) y calles estrechas (4,5-9 m); W, E, N, S = bordes curvos
        {S(292, -505), S(442, -168), {56, 46}, 6.5f, Craft, {}, eMain, eKanda, eNihon},              // Kanda: artesanos y tintoreros
        {S(458, -505), S(760, -168), {52, 48}, 7.0f, Merchant, eMain, eRiver, eKanda, eNihon},       // Nihonbashi norte (diagonal y plaza)
        {S(292, -134), {S1(442), kOteZ}, {56, 50}, 7.0f, Mixed, {}, eMain, eNihon, eOte},            // Kyobashi: banos, almacenes y talleres
        {{S1(292), kOteZ}, S(442, 478), {56, 50}, 7.0f, Mixed, {}, eMain, eOte, eProm},
        {S(458, -134), {S1(588), kOteZ}, {50, 52}, 7.0f, Merchant, eMain, eDock, eNihon, eOte},      // Ginza
        {{S1(458), kOteZ}, S(588, 478), {50, 52}, 7.0f, Merchant, eMain, eDock, eOte, eProm},
        {S(612, -134), {S1(760), kOteZ}, {56, 52}, 7.0f, Dock, eDock, eRiver, eNihon, eOte},         // muelles de los almacenes
        {{S1(612), kOteZ}, S(760, 478), {56, 52}, 7.0f, Dock, eDock, eRiver, eOte, eProm},
        {S(292, -760), S(580, -532), {58, 48}, 6.5f, Temple, {}, {}, {}, eKanda},                    // Asakusa: calle de templos
        {S(700, -760), S(760, -532), {44, 48}, 6.5f, Mixed, {}, eRiver, {}, eKanda},
        {S(904, -560), {S1(1065), kRyogokuZ}, {48, 52}, 7.0f, Buke, e900, {}, {}, eEastR},           // Honjo: residencias pequenas
        {{S1(904), kRyogokuZ}, S(1065, -132), {48, 52}, 7.0f, Buke, e900, {}, eEastR, eTate},
        {S(904, -108), {S1(960), kEitaiZ}, {48, 50}, 7.0f, Mixed, e900, eWood, eTate, eEastE},       // Fukagawa
        {{S1(904), kEitaiZ}, S(960, 478), {48, 50}, 7.0f, Mixed, e900, eWood, eEastE, {}},
        {{S1(960), S1(-108)}, {S1(1065), kEitaiZ}, {48, 50}, 7.0f, Mixed, eWood, {}, eTate, eEastE},
        {{S1(960), kEitaiZ}, S(1065, 478), {48, 50}, 7.0f, Mixed, eWood, {}, eEastE, {}},
        // ciudad alta de los samuraes en la meseta: al norte (entre el foso y la colina) y al sur (sobre la terraza)
        {S(-200, -470), S(36, -250), {54, 50}, 7.0f, Buke},
        {S(-480, -470), S(-212, -240), {56, 48}, 6.5f, Temple},    // Yanaka: templos en las laderas del valle
        {S(-620, -230), S(-380, 190), {50, 48}, 6.5f, Mixed},      // pueblo de la meseta oeste, entre valles y escaleras
        {S(86, -470), S(226, -250), {56, 50}, 7.0f, Buke},
        {S(-330, 212), S(226, 298), {56, 50}, 7.0f, Buke},
    };
    // orilla este: hilera de casas entre el rio y la calle de Honjo, mirando a la calle
    {
        std::vector<vec2> side;
        for (size_t i = 0; i < east900.size(); ++i) {
            const vec2 d = glm::normalize(east900[std::min(i + 1, east900.size() - 1)] - east900[i > 0 ? i - 1 : 0]);
            side.push_back(east900[i] + perp(d) * ((kRoadW - 1.0f) * 0.5f + 0.6f));
        }
        frontRowPath(side, false, Mixed);
    }
    for (const District& D : districts) {
        const int nx = std::max(1, int((D.hi.x - D.lo.x) / D.pitch.x)), nz = std::max(1, int((D.hi.y - D.lo.y) / D.pitch.y));
        const vec2 cell((D.hi.x - D.lo.x) / float(nx), (D.hi.y - D.lo.y) / float(nz));
        // reticula irregular y curva: las lineas interiores se desplazan hasta un 12 % y se doblan en arco
        // (con una ondulacion) entre un 9 y un 18 % del paso; las del borde del barrio quedan rectas (lindan con
        // calles mayores, canales y tapias). Cada calle tiene su ancho.
        const u32 ds = u32(D.lo.x * 7.0f + D.lo.y * 13.0f);
        auto baseX = [&](int i) { return D.lo.x + cell.x * (float(i) + ((i > 0 && i < nx) ? (hashf(ds + u32(i) * 31u) - 0.5f) * 0.25f : 0.0f)); };
        auto baseZ = [&](int j) { return D.lo.y + cell.y * (float(j) + ((j > 0 && j < nz) ? (hashf(ds + u32(j) * 57u + 9u) - 0.5f) * 0.25f : 0.0f)); };
        auto signedAmp = [&](float c, u32 h) {  // entre el 9 y el 18 % del paso, a un lado u otro
            const float r = hashf(h);
            return c * (0.09f + 0.09f * hashf(h + 1u)) * (r < 0.5f ? -1.0f : 1.0f);
        };
        auto ampX = [&](int i) { return (i > 0 && i < nx) ? signedAmp(cell.x, ds + u32(i) * 17u + 3u) : 0.0f; };
        auto ampZ = [&](int j) { return (j > 0 && j < nz) ? signedAmp(cell.y, ds + u32(j) * 23u + 7u) : 0.0f; };
        auto bendAt = [&](float u, float amp, float ph) { return amp * std::sin(kPi * u) * (0.72f + 0.28f * std::sin(kPi * 3.0f * u + ph)); };
        // bordes: rectos o siguiendo su calle/canal; las lineas interiores reparten la curva de los bordes
        auto edgeXAt = [&](const Edge& E, float def, float z) { return E.pts ? xOn(*E.pts, z) : def; };
        auto edgeZAt = [&](const Edge& E, float def, float x) { return E.pts ? zOn(*E.pts, x) : def; };
        auto lineX = [&](int i, float z) {
            const float f = (baseX(i) - D.lo.x) / (D.hi.x - D.lo.x);
            const float b = glm::mix(edgeXAt(D.w, D.lo.x, z) - D.lo.x, edgeXAt(D.e, D.hi.x, z) - D.hi.x, f);
            return baseX(i) + b + bendAt(glm::clamp((z - D.lo.y) / (D.hi.y - D.lo.y), 0.0f, 1.0f), ampX(i), float(i) * 1.7f);
        };
        auto lineZ = [&](int j, float x) {
            const float f = (baseZ(j) - D.lo.y) / (D.hi.y - D.lo.y);
            const float b = glm::mix(edgeZAt(D.n, D.lo.y, x) - D.lo.y, edgeZAt(D.s, D.hi.y, x) - D.hi.y, f);
            return baseZ(j) + b + bendAt(glm::clamp((x - D.lo.x) / (D.hi.x - D.lo.x), 0.0f, 1.0f), ampZ(j), float(j) * 2.3f);
        };
        // semiancho de cada calle (k par = linea x i = k / 2; impar = linea z); en un borde con calle
        // mayor o canal, el de esa calle o canal
        auto halfW = [&](u32 k) {
            const bool isX = (k & 1u) == 0u;
            const int idx = int(k / 2u);
            const Edge* E = isX ? (idx == 0 ? &D.w : idx == nx ? &D.e : nullptr) : (idx == 0 ? &D.n : idx == nz ? &D.s : nullptr);
            if (E && E->pts) return E->half;
            return D.street * (0.35f + 0.3f * hashf(ds + k * 91u + 5u));
        };
        // cruce de la linea x i con la linea z j (desplazado ox, oz: esquinas de manzana)
        auto corner = [&](int i, int j, float ox, float oz) {
            float x = baseX(i) + ox, z = baseZ(j) + oz;
            for (int k = 0; k < 5; ++k) x = lineX(i, z) + ox, z = lineZ(j, x) + oz;
            return vec2(x, z);
        };
        // tramo de calle muestreado (cada 7 m): a lo largo de la linea z j, o de la linea x i
        auto edgeZ = [&](int j, float oz, float x0, float x1) {
            const int k = std::max(1, int(std::abs(x1 - x0) / 7.0f));
            std::vector<vec2> pts;
            for (int s = 0; s <= k; ++s) {
                const float x = glm::mix(x0, x1, float(s) / float(k));
                pts.push_back({x, lineZ(j, x) + oz});
            }
            return pts;
        };
        auto edgeX = [&](int i, float ox, float z0, float z1) {
            const int k = std::max(1, int(std::abs(z1 - z0) / 7.0f));
            std::vector<vec2> pts;
            for (int s = 0; s <= k; ++s) {
                const float z = glm::mix(z0, z1, float(s) / float(k));
                pts.push_back({lineX(i, z) + ox, z});
            }
            return pts;
        };
        // calles del barrio: tierra pisada (mascara de suelo) y faroles de poste en algunos cruces
        for (int i = 0; i <= nx; ++i) {
            if ((i == 0 && D.w.pts) || (i == nx && D.e.pts)) continue;
            const auto pts = edgeX(i, 0.0f, D.lo.y, D.hi.y);
            for (size_t k = 0; k + 1 < pts.size(); ++k) m_paths.push_back({pts[k], pts[k + 1], halfW(u32(i) * 2u) + 0.5f});
        }
        for (int j = 0; j <= nz; ++j) {
            if ((j == 0 && D.n.pts) || (j == nz && D.s.pts)) continue;
            const auto pts = edgeZ(j, 0.0f, D.lo.x, D.hi.x);
            for (size_t k = 0; k + 1 < pts.size(); ++k) m_paths.push_back({pts[k], pts[k + 1], halfW(u32(j) * 2u + 1u) + 0.5f});
        }
        {
            const float pLamp = (D.style == Merchant || D.style == Temple) ? 0.5f : 0.3f;
            for (int j = 0; j <= nz; ++j)
                for (int i = 0; i <= nx; ++i) {
                    const u32 h = ds * 7u + u32(i) * 131u + u32(j) * 977u;
                    if (hashf(h) > pLamp) continue;
                    const float sx = hashf(h + 1u) < 0.5f ? -1.0f : 1.0f, sz = hashf(h + 2u) < 0.5f ? -1.0f : 1.0f;
                    const vec2 p = corner(i, j, sx * (halfW(u32(i) * 2u) - 0.7f), sz * (halfW(u32(j) * 2u + 1u) - 0.7f));
                    if (!inWater(p, 1.5f)) prop(M.andon, p, hashf(h + 3u) * 6.28f, {0.3f, 0.3f}, {0.15f, 1.1f, 0.15f});
                }
        }
        for (int j = 0; j < nz; ++j)
            for (int i = 0; i < nx; ++i) {
                const float hx0 = halfW(u32(i) * 2u), hx1 = halfW(u32(i + 1) * 2u);
                const float hz0 = halfW(u32(j) * 2u + 1u), hz1 = halfW(u32(j + 1) * 2u + 1u);
                // esquinas de la manzana curva y caja inscrita (templos, residencias y patio)
                const vec2 c00 = corner(i, j, hx0, hz0), c10 = corner(i + 1, j, -hx1, hz0);
                const vec2 c01 = corner(i, j + 1, hx0, -hz1), c11 = corner(i + 1, j + 1, -hx1, -hz1);
                const float zm = (c00.y + c01.y) * 0.5f, xm = (c00.x + c10.x) * 0.5f;
                const float bx0 = std::max({c00.x, c01.x, lineX(i, zm) + hx0}), bx1 = std::min({c10.x, c11.x, lineX(i + 1, zm) - hx1});
                const float bz0 = std::max({c00.y, c10.y, lineZ(j, xm) + hz0}), bz1 = std::min({c01.y, c11.y, lineZ(j + 1, xm) - hz1});
                if (bx1 - bx0 < 12.0f || bz1 - bz0 < 12.0f) continue;
                const vec2 bc((bx0 + bx1) * 0.5f, (bz0 + bz1) * 0.5f), bh((bx1 - bx0) * 0.5f, (bz1 - bz0) * 0.5f);
                if (inWater(bc, 4.0f)) continue;
                if (D.style != Buke) {  // manzana en cuesta: solo si la pendiente deja escalonar las casas
                    const vec2 rg = range(bc, bh * 0.8f, 0.0f);
                    if (rg.y - rg.x > 9.0f || rg.x < 0.6f) continue;
                }
                ++blocks;
                if (D.style == Temple) {  // templo pequeno: tapias, puerta, sala, cementerio y arboles
                    if (!isFree(bc, bh * 0.6f, 0.0f)) continue;
                    dobeiLine({bx0, bz0}, {bx1, bz0}, M.dobei, M.dobeiLod);
                    dobeiLine({bx0, bz0}, {bx0, bz1}, M.dobei, M.dobeiLod);
                    dobeiLine({bx1, bz0}, {bx1, bz1}, M.dobei, M.dobeiLod);
                    dobeiLine({bx0, bz1}, {bc.x - 4.0f, bz1}, M.dobei, M.dobeiLod);
                    dobeiLine({bc.x + 4.0f, bz1}, {bx1, bz1}, M.dobei, M.dobeiLod);
                    add(M.koraimon, M.koraimon, W({bc.x, bz1}), 0.0f, H({bc.x, bz1}) - 0.1f, 0.8f, vec3(1.0f), -400.0f);
                    if (rnd() < 0.5f)
                        place(M.hondo, M.hondo, bc + vec2(0, -bh.y * 0.2f), 0.0f, {9, 8}, {0, 4.0f, 0}, {17.0f, 4.0f, 13.5f}, 3.0f, vec3(0.92f + 0.08f * rnd()),
                              true, 0.0f, 0.42f);
                    else  // sala con tejado de cobre
                        place(M.copperHall, M.copperHall, bc + vec2(0, -bh.y * 0.2f), 0.0f, {9.5f, 9.0f}, {0, 2.9f, 0}, {9.0f, 2.9f, 8.0f}, 3.0f,
                              vec3(0.92f + 0.08f * rnd()), true, 0.0f);
                    if (rnd() < 0.6f)  // campanario
                        place(M.shoro, M.shoro, {bx1 - 6.0f, bz1 - 7.0f}, 0.0f, {3.4f, 3.4f}, {0, 2.5f, 0}, {3.2f, 2.5f, 3.2f}, 3.0f, vec3(1.0f), true, 0.0f);
                    prop(M.graves, {bc.x + bh.x * 0.55f, bz0 + 7.0f}, 0.0f, {5.0f, 3.5f}, {0, 0, 0});
                    prop(M.graves, {bc.x - bh.x * 0.55f, bz0 + 7.0f}, 0.0f, {5.0f, 3.5f}, {0, 0, 0});
                    for (int k = 0; k < 6; ++k) tree(bc + vec2((rnd() - 0.5f) * bh.x * 1.6f, bh.y * (0.3f + 0.4f * rnd())), pick({3, 3, 2}), 0.85f);
                    if (rnd() < 0.5f) prop(jm.lantern, {bc.x - 4.0f, bz1 - 6.0f}, 0.0f, {0.5f, 0.5f}, {0.4f, 1.0f, 0.4f});
                    claim(bc, bh, 0.0f);
                    continue;
                }
                if (D.style == Buke) {
                    const float r = rnd();
                    const vec2 rg = range(bc, bh * 0.8f, 0.0f);
                    const bool flat = rg.y - rg.x < 1.5f && bh.x > 18.0f && bh.y > 18.0f && isFree(bc, bh * 0.9f, 0.0f);
                    if (flat && r < 0.14f) {  // dojo de esgrima: tapia, puerta, sala y patio de practica con postes
                        dobeiLine({bx0, bz0}, {bx1, bz0}, M.dobei, M.dobeiLod);
                        dobeiLine({bx0, bz0}, {bx0, bz1}, M.dobei, M.dobeiLod);
                        dobeiLine({bx1, bz0}, {bx1, bz1}, M.dobei, M.dobeiLod);
                        dobeiLine({bx0, bz1}, {bc.x - 4.0f, bz1}, M.dobei, M.dobeiLod);
                        dobeiLine({bc.x + 4.0f, bz1}, {bx1, bz1}, M.dobei, M.dobeiLod);
                        add(M.yashikiGate, M.yashikiGate, W({bc.x, bz1}), 0.0f, H({bc.x, bz1}) - 0.1f, 0.8f, vec3(1.0f), -400.0f);
                        place(M.goten, M.gotenLod, bc + vec2(0, -bh.y * 0.35f), 0.0f, {10, 6}, {0, 2.5f, 0}, {7.0f, 2.5f, 4.5f}, 1.5f, vec3(0.95f), true,
                              0.0f, 0.5f);
                        for (float s : {-1.0f, 1.0f}) {  // bancos a los lados del patio y estandartes de la escuela a la puerta
                            prop(M.bench, bc + vec2(s * (bh.x - 5.0f), bh.y * 0.15f), yawFacing({-s, 0}), {1.0f, 0.4f}, {1.0f, 0.3f, 0.4f});
                            prop(M.nobori, {bc.x + s * 6.0f, bz1 + 1.5f}, 0.0f, {0, 0}, {0, 0, 0}, vec3(0.95f, 0.92f, 0.85f), 1.0f, 300.0f);
                        }
                        prop(M.buckets, {bx1 - 4.0f, bz1 - 4.0f}, 0.0f, {0.6f, 0.6f}, {0.5f, 0.5f, 0.5f});
                        for (int k = 0; k < 3; ++k) tree({bx0 + 5.0f, bz0 + 6.0f + float(k) * 7.0f}, 0, 0.8f);
                        claim(bc, bh, 0.0f);
                        continue;
                    }
                    if (flat && r < 0.24f) {  // bosquecillo sagrado: torii, camino de linternas, santuario y arboles grandes
                        const vec2 sh(bc.x, bc.y - bh.y * 0.45f);
                        prop(M.hokora, sh, yawFacing({0, 1}), {1.2f, 1.2f}, {0.8f, 0.8f, 0.7f}, vec3(1.0f), 1.6f);
                        add(M.torii, M.torii, W({bc.x, bz1 - 2.0f}), 0.0f, H({bc.x, bz1}) - 0.1f, 1.1f, vec3(1.0f), -300.0f);
                        add(M.torii, M.torii, W({bc.x, (bz1 + sh.y) * 0.5f}), 0.0f, H(bc) - 0.1f, 0.9f, vec3(1.0f), -300.0f);
                        for (float t = 0.25f; t < 0.9f; t += 0.3f)
                            for (float s : {-1.0f, 1.0f}) prop(jm.lantern, {bc.x + s * 3.5f, glm::mix(bz1, sh.y, t)}, 0.0f, {0.4f, 0.4f}, {0.4f, 1.0f, 0.4f});
                        for (int k = 0; k < 16; ++k) {
                            const vec2 q = bc + vec2((rnd() - 0.5f) * bh.x * 1.8f, (rnd() - 0.5f) * bh.y * 1.8f);
                            if (std::abs(q.x - bc.x) > 6.0f) tree(q, pick({0, 3, 1, 2}), 1.0f);
                        }
                        claim(bc, bh, 0.0f);
                        continue;
                    }
                    // dos residencias pequenas espalda con espalda; si no caben (calles curvas, cuesta),
                    // la manzana se llena de casas como las demas
                    const bool y0 = yashiki(bc + vec2(0, bh.y * 0.5f), yawFacing({0, 1}), bh.x * 2.0f - 2.0f, bh.y - 1.0f);
                    const bool y1 = yashiki(bc - vec2(0, bh.y * 0.5f), yawFacing({0, -1}), bh.x * 2.0f - 2.0f, bh.y - 1.0f);
                    if (y0 || y1) continue;
                }
                // callejon (roji) desde el lado sur (o norte) hasta el patio interior
                const float rs = rnd() < 0.5f ? 1.0f : -1.0f;
                const vec2 rojiA(bc.x + (rnd() - 0.5f) * bh.x * 0.5f, bc.y + rs * bh.y);
                const bool roji = bh.y > 18.0f && D.style != Dock;
                const bool through = roji && rnd() < 0.4f;  // atajo de calle a calle
                const vec2 rojiB(rojiA.x, through ? bc.y - rs * bh.y : bc.y);
                if (roji) claimSeg(rojiA, rojiB, 1.3f);
                // hileras a lo largo de los cuatro lados curvos, mirando a la calle (o al canal)
                frontRowPath(edgeZ(j + 1, -hz1, c01.x, c11.x), true, D.style);
                frontRowPath(edgeZ(j, hz0, c10.x, c00.x), true, D.style);
                frontRowPath(edgeX(i + 1, -hx1, c11.y - 10.0f, c10.y + 10.0f), true, D.style);
                frontRowPath(edgeX(i, hx0, c00.y + 10.0f, c01.y - 10.0f), true, D.style);
                // patio interior
                const vec2 ih(bh.x - 11.0f, bh.y - 11.0f);
                if (ih.x < 4.0f || ih.y < 4.0f) continue;
                if (D.style == Dock) {
                    for (int k = 0; k < 4; ++k)
                        prop(pick({2, 2, 1}) == 0 ? M.rice : rnd() < 0.5f ? M.barrels : M.lumber, bc + vec2((rnd() - 0.5f) * ih.x * 1.6f, (rnd() - 0.5f) * ih.y * 1.6f),
                             rnd() * 6.28f, {3.2f, 1.2f}, {1.2f, 0.8f, 0.6f});
                    continue;
                }
                if (roji) {  // nagaya a ambos lados del callejon; al fondo el pozo y el santuario del barrio
                    const float zEnd = through ? rojiB.y + rs * 10.0f : bc.y - rs * 2.0f;
                    for (float s : {-1.0f, 1.0f}) {
                        const vec2 p(rojiA.x + s * 4.0f, (rojiA.y - rs * 10.0f + zEnd) * 0.5f);
                        const float len = std::abs(rojiA.y - rs * 10.0f - zEnd);
                        if (len > 12.0f)
                            place(M.nagaya, M.nagayaLod, p, yawFacing({-s, 0}), {2.6f, 9.0f}, {0, 1.4f, 0}, {9.0f, 1.4f, 2.5f}, 1.2f, vec3(0.9f + 0.1f * rnd()),
                                  true, 180.0f, 1.0f);
                    }
                    const vec2 end = through ? vec2(rojiA.x + 4.0f, bc.y) : vec2(rojiA.x, zEnd - rs * 3.0f);
                    if (through) {
                        prop(rnd() < 0.5f ? M.hokora : M.well, end, yawFacing({-1, 0}), {1.0f, 1.0f}, {0.7f, 0.7f, 0.6f});
                    } else if (rnd() < 0.55f) {
                        prop(M.hokora, end, yawFacing({0, rs}), {1.0f, 1.0f}, {0.7f, 0.7f, 0.6f});
                        add(M.torii, M.torii, W(end + vec2(0, rs * 3.0f)), 0.0f, H(end) - 0.1f, 0.75f, vec3(1.0f), -200.0f);
                    } else {
                        prop(M.well, end, 0.0f, {1.0f, 1.0f}, {0.7f, 0.4f, 0.7f});
                    }
                    prop(M.kido, rojiA - vec2(0, rs * 0.5f), 0.0f, {0, 0}, {0, 0, 0}, vec3(1.0f), 0.5f, 200.0f);
                    if (through) prop(M.kido, rojiB + vec2(0, rs * 0.5f), 0.0f, {0, 0}, {0, 0, 0}, vec3(1.0f), 0.5f, 200.0f);
                }
                if (D.style == Craft) {  // telas de los tintoreros, altas: se ven por encima de los tejados
                    for (int k = 0; k < 2; ++k)
                        prop(M.dyeRack, bc + vec2((rnd() - 0.5f) * ih.x * 1.4f, (rnd() - 0.5f) * ih.y * 1.2f), rnd() < 0.5f ? 0.0f : kPi * 0.5f, {3.4f, 0.4f},
                             {3.0f, 4.5f, 0.2f}, noren[pick({4, 2, 2, 1, 1, 0, 1})], 1.0f, 600.0f);
                    if (rnd() < 0.5f) prop(M.lumber, bc + vec2((rnd() - 0.5f) * ih.x, (rnd() - 0.5f) * ih.y), rnd() * 6.28f, {3.2f, 1.0f}, {3.0f, 2.3f, 0.8f});
                }
                if (D.style == Mixed && sentos < 3 && rnd() < 0.3f)
                    if (place(M.sento, M.sento, bc, rnd() < 0.5f ? 0.0f : kPi, {7.5f, 6.5f}, {0, 2.8f, 0}, {7.0f, 2.8f, 6.0f}, 1.2f, vec3(1.0f), true, 0.0f)) ++sentos;
                if (rnd() < 0.6f)
                    place(M.kura, M.kuraLod, bc + vec2(rnd() < 0.5f ? -ih.x + 3.0f : ih.x - 3.0f, 0), kPi * 0.5f, {2.9f, 3.9f}, {0, 3.3f, 0}, {2.9f, 3.3f, 3.9f}, 1.2f);
                for (int k = 0; k < 2; ++k)
                    if (rnd() < 0.5f) tree(bc + vec2((rnd() - 0.5f) * ih.x * 1.6f, (rnd() - 0.5f) * ih.y * 1.6f), pick({2, 2, 1}), 0.8f);
            }
    }

    // ---------------- Celdas de dibujo ----------------
    std::sort(m_items.begin(), m_items.end(), [](const Item& a, const Item& b) { return a.mesh < b.mesh; });
    auto cellOf = [&](vec2 p) { return std::pair<i32, i32>(i32(std::floor(p.x / kCell)), i32(std::floor(p.y / kCell))); };
    // =========================================================================== suelo: hierba, caminos y humedad
    // Mascara RGBA8 a 2 m por texel sobre el circulo de la ciudad (terrain.frag): r = perfil de camino pisado,
    // g = hierba (donde no hay casas: taludes, meseta, solares), b = humedad (canales, ciudad baja), a = semiancho
    {
        // senderos que serpentean por la hierba: lo alto del talud (une las cimas de los callejones) y la colina
        auto trail = [&](const std::vector<vec2>& pts, float hw, float wig, float sd) {
            float acc = 0.0f;
            vec2 prev = pts.front();
            for (size_t i = 0; i + 1 < pts.size(); ++i) {
                const vec2 a = pts[i], b = pts[i + 1];
                const float len = glm::length(b - a);
                if (len < 1e-3f) continue;
                const vec2 d = (b - a) / len, n = perp(d);
                for (float t = 5.0f; t <= len; t += 5.0f) {
                    acc += 5.0f;
                    const float o = wig * (std::sin(acc * 0.045f + sd) * 0.65f + std::sin(acc * 0.13f + sd * 1.7f) * 0.35f);
                    const vec2 q = a + d * t + n * o;
                    m_paths.push_back({prev, q, hw * (0.85f + 0.3f * hashf(u32(acc * 3.0f + sd * 100.0f)))});
                    prev = q;
                }
            }
        };
        {
            std::vector<vec2> pts;
            for (float z = S1(-700.0f); z <= S1(280.0f); z += 40.0f) pts.push_back({bluffX(z) - 36.0f, z});
            trail(pts, 1.4f, 6.0f, 1.0f);
        }
        trail({kShrine, kHill + vec2(kHillHalf.x * 0.95f, 0.0f)}, 1.3f, 5.0f, 2.0f);
        trail({kShrine, kHill + vec2(0.0f, kHillHalf.y * 0.95f)}, 1.3f, 5.0f, 3.0f);
        trail({kShrine, kHill + vec2(-kHillHalf.x * 0.8f, kHillHalf.y * 0.55f)}, 1.2f, 6.0f, 4.0f);

        const vec2 c0 = S(380.0f, -120.0f);
        const float R = S1(950.0f), kT = 2.0f;
        const vec2 lo = c0 - vec2(R);
        const int n = int(std::ceil(2.0f * R / kT));
        const size_t N = size_t(n) * size_t(n);
        std::vector<float> pr(N, 0.0f), pa(N, 0.0f), wet(N, 0.0f), oc(N, 0.0f);
        auto texelC = [&](int x, int z) { return lo + (vec2(float(x), float(z)) + 0.5f) * kT; };
        auto stampSeg = [&](vec2 a, vec2 b, float hw, auto&& fn) {
            const vec2 mn = glm::min(a, b) - vec2(hw), mx = glm::max(a, b) + vec2(hw);
            const int x0 = std::max(0, int((mn.x - lo.x) / kT)), x1 = std::min(n - 1, int((mx.x - lo.x) / kT));
            const int z0 = std::max(0, int((mn.y - lo.y) / kT)), z1 = std::min(n - 1, int((mx.y - lo.y) / kT));
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) fn(size_t(z) * size_t(n) + size_t(x), segDist(texelC(x, z), a, b));
        };
        for (const PathSeg& p : m_paths)
            stampSeg(p.a, p.b, p.halfW, [&](size_t i, float d) {
                if (d >= p.halfW) return;
                pr[i] = std::max(pr[i], 1.0f - d / p.halfW);
                pa[i] = std::max(pa[i], p.halfW / 16.0f);
            });
        for (const Canal& c : m_canals)
            for (size_t k = 0; k + 1 < c.pts.size(); ++k)
                stampSeg(c.pts[k], c.pts[k + 1], c.halfTop + 16.0f, [&](size_t i, float d) {
                    wet[i] = std::max(wet[i], 1.0f - glm::clamp((d - c.halfTop) / 16.0f, 0.0f, 1.0f));
                });
        // ocupacion: celdas de 1 m reservadas (casas, tapias, calles mayores, muelles) por texel, difuminada
        for (const i64 k : occ) {
            const int gx = int(k >> 32), gz = int(i32(u32(k)));
            const int x = int((float(gx) + 0.5f - lo.x) / kT), z = int((float(gz) + 0.5f - lo.y) / kT);
            if (x >= 0 && z >= 0 && x < n && z < n) oc[size_t(z) * size_t(n) + size_t(x)] += 0.25f;
        }
        std::vector<float> tmp(N, 0.0f);
        for (int pass = 0; pass < 2; ++pass) {  // caja de 5 texeles en x y luego en z
            const std::vector<float>& src = pass == 0 ? oc : tmp;
            std::vector<float>& dst = pass == 0 ? tmp : oc;
            for (int z = 0; z < n; ++z)
                for (int x = 0; x < n; ++x) {
                    float s = 0.0f;
                    for (int k = -2; k <= 2; ++k) {
                        const int xx = pass == 0 ? std::clamp(x + k, 0, n - 1) : x, zz = pass == 0 ? z : std::clamp(z + k, 0, n - 1);
                        s += src[size_t(zz) * size_t(n) + size_t(xx)];
                    }
                    dst[size_t(z) * size_t(n) + size_t(x)] = s * 0.2f;
                }
        }
        // alturas cada 4 m para la pendiente
        const int nh = n / 2 + 2;
        std::vector<float> hg(size_t(nh) * size_t(nh));
        for (int z = 0; z < nh; ++z)
            for (int x = 0; x < nh; ++x) hg[size_t(z) * size_t(nh) + size_t(x)] = H(lo + vec2(float(x), float(z)) * 4.0f);
        std::vector<u32> rgba(N);
        auto u8c = [](float v) { return u32(glm::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        for (int z = 0; z < n; ++z)
            for (int x = 0; x < n; ++x) {
                const size_t i = size_t(z) * size_t(n) + size_t(x);
                const vec2 p = texelC(x, z);
                const int hx = std::min(x / 2, nh - 2), hz = std::min(z / 2, nh - 2);
                const float h00 = hg[size_t(hz) * size_t(nh) + size_t(hx)];
                const float gxS = (hg[size_t(hz) * size_t(nh) + size_t(hx + 1)] - h00) * 0.25f;
                const float gzS = (hg[size_t(hz + 1) * size_t(nh) + size_t(hx)] - h00) * 0.25f;
                const float slope = std::sqrt(gxS * gxS + gzS * gzS);
                const float fade = 1.0f - glm::smoothstep(R * 0.82f, R, glm::length(p - c0));
                float g = 0.6f - oc[i] * 1.5f;                          // solares y patios sin casas
                g += 0.35f * glm::smoothstep(0.12f, 0.35f, slope);       // taludes y laderas: hierba
                g += h00 > m_lp - 3.0f ? 0.12f : 0.0f;                   // la meseta, mas verde que la ciudad baja
                float b = wet[i];
                if (h00 < 2.6f) b = std::max(b, 0.45f);                  // ciudad baja casi a nivel del mar
                g += 0.25f * b;
                if (pr[i] > 0.0f) g = std::max(g, 0.62f * (1.0f - glm::smoothstep(0.05f, 0.4f, pr[i])));  // hierba en el borde de las calles
                g = std::max(g, 0.02f);
                rgba[i] = u8c(pr[i] * fade) | (u8c(g * fade) << 8) | (u8c(b * fade) << 16) | (u8c(pa[i]) << 24);
            }
        const vec2 wlo = W(lo);
        if (!std::getenv("HZ_NO_GROUND_MASK")) e.renderer.setGroundMask(double(wlo.x), double(wlo.y), kT, u32(n), u32(n), rgba);
    }

    for (Batch& bt : batches) {  // lotes de muros: centrados en su propio centro (caja de celda ajustada)
        vec3 mn(1e30f), mx(-1e30f);
        for (const MeshVertex& v : bt.hi.vertices) mn = glm::min(mn, v.position), mx = glm::max(mx, v.position);
        const vec3 c((mn.x + mx.x) * 0.5f, 0.0f, (mn.z + mx.z) * 0.5f);
        for (MeshData* d : {&bt.hi, &bt.lo})
            for (MeshVertex& v : d->vertices) v.position -= c;
        const MeshId hi = e.renderer.registerMesh(bt.hi, "edo_muros_celda");
        const MeshId lo = bt.lodDist > 0.0f ? e.renderer.registerMesh(bt.lo, "edo_muros_celda_lod") : hi;
        const vec2 p(float(bt.cx) * kCell + c.x, float(bt.cz) * kCell + c.z);
        m_items.push_back({hi, lo, p, 0.0f, 1.0f, 0.0f, bt.tint, bt.lodDist, true, false});
    }
    HZ_INFO("Edo: %zu lotes de muros (una malla por celda y tinte), %zu volumenes de sombra de tramo", batches.size(), m_runOccluders.size());
    const MeshLibrary& lib = e.renderer.meshes();
    for (const Item& it : m_items) {
        const auto [cx, cz] = cellOf(it.p);
        Cell* c = nullptr;
        for (Cell& k : m_cells)
            if (k.cx == cx && k.cz == cz) { c = &k; break; }
        if (!c) {
            m_cells.push_back({cx, cz, dvec3(double(cx) * kCell, 0.0, double(cz) * kCell)});
            c = &m_cells.back();
        }
        Cell::Group* g = nullptr;
        for (Cell::Group& k : c->groups)
            if (k.mesh == it.mesh && k.lod == it.lod && k.lodDist == it.lodDist && k.shadow == it.shadow && k.volume == it.volume) { g = &k; break; }
        if (!g) {
            c->groups.push_back({it.mesh, it.lod, it.lodDist, it.shadow, it.volume, {}});
            g = &c->groups.back();
        }
        InstanceData d{};
        d.offset = vec3(float(double(it.p.x) - c->origin.x), it.y, float(double(it.p.y) - c->origin.z));
        d.yaw = it.yaw;
        d.scale = it.scale;
        d.tint = it.tint;
        d.wind = (it.mesh == jm.pine || it.mesh == jm.sakura || it.mesh == jm.maple || it.mesh == M.willow) ? 0.6f
                 : (it.mesh == M.nobori || it.mesh == M.dyeRack || it.mesh == M.chochin) ? 0.5f : 0.0f;
        d.lean = 0.0f;
        g->inst.push_back(d);
        const MeshRange& mr = lib.range(it.mesh);
        c->minY = std::min(c->minY, it.y + mr.boundsMin.y * it.scale);
        c->maxY = std::max(c->maxY, it.y + mr.boundsMax.y * it.scale);
        // cuanto sobresale la pieza de su celda (no su tamano: un lote de muros grande pero dentro de la celda no
        // agranda la caja de recorte)
        const float rr = std::max({std::abs(mr.boundsMin.x), std::abs(mr.boundsMax.x), std::abs(mr.boundsMin.z),
                                   std::abs(mr.boundsMax.z)}) * it.scale;
        const float lx = float(double(it.p.x) - c->origin.x), lz = float(double(it.p.y) - c->origin.z);
        c->radius = std::max({c->radius, rr - lx, lx + rr - kCell, rr - lz, lz + rr - kCell});
    }
    m_count = m_items.size();
    // Volcado para disenar el trazado (tools: plano cenital): HZ_EDO_DUMP=carpeta
    if (const char* dir = std::getenv("HZ_EDO_DUMP")) {
        if (FILE* f = std::fopen((std::string(dir) + "/edo_h.bin").c_str(), "wb")) {
            for (float z = -850.0f; z < 900.0f; z += 2.0f)
                for (float x = -500.0f; x < 1150.0f; x += 2.0f) {
                    const float h = H({x, z});
                    std::fwrite(&h, 4, 1, f);
                }
            std::fclose(f);
        }
        if (FILE* f = std::fopen((std::string(dir) + "/edo_occ.bin").c_str(), "wb")) {  // ocupacion, 1 m, x -500..1150, z -850..900
            std::vector<unsigned char> bits(1650 * 1750, 0);
            for (int z = -850; z < 900; ++z)
                for (int x = -500; x < 1150; ++x)
                    if (occ.count(key(x, z))) bits[size_t(z + 850) * 1650 + size_t(x + 500)] = 1;
            std::fwrite(bits.data(), 1, bits.size(), f);
            std::fclose(f);
        }
        if (FILE* f = std::fopen((std::string(dir) + "/edo_rows.txt").c_str(), "w")) {
            for (const auto& [pts, n] : rowLog) {
                std::fprintf(f, "%d", n);
                for (vec2 q : pts) std::fprintf(f, " %.1f %.1f", q.x, q.y);
                std::fprintf(f, "\n");
            }
            std::fclose(f);
        }
        if (FILE* f = std::fopen((std::string(dir) + "/edo_stats.txt").c_str(), "w")) {
            std::fprintf(f, "colocados %d agua %d pendiente %d bajo %d ocupado %d manzanas %d\n", placedN, failWater, failSlope, failLow, failOcc, blocks);
            std::fclose(f);
        }
        if (FILE* f = std::fopen((std::string(dir) + "/edo_paths.txt").c_str(), "w")) {
            for (const auto& pth : m_paths) std::fprintf(f, "p %.1f %.1f %.1f %.1f %.1f\n", pth.a.x, pth.a.y, pth.b.x, pth.b.y, pth.halfW);
            for (const Canal& c : m_canals)
                for (size_t i = 0; i + 1 < c.pts.size(); ++i)
                    std::fprintf(f, "c %.1f %.1f %.1f %.1f %.1f\n", c.pts[i].x, c.pts[i].y, c.pts[i + 1].x, c.pts[i + 1].y, c.halfTop);
            std::fclose(f);
        }
        if (FILE* f = std::fopen((std::string(dir) + "/edo_items.txt").c_str(), "w")) {
            for (const Item& it : m_items) {
                const MeshRange& rg = e.renderer.meshes().range(it.mesh);
                std::fprintf(f, "%u %.1f %.1f %.3f %.2f %.2f %.2f %.2f %.2f %s %u\n", it.mesh, it.p.x - kOriginX, it.p.y - kOriginZ, it.yaw,
                             rg.boundsMin.x * it.scale, rg.boundsMin.z * it.scale, rg.boundsMax.x * it.scale, rg.boundsMax.z * it.scale,
                             rg.boundsMax.y * it.scale, e.renderer.meshes().name(it.mesh).c_str(), rg.indexCount / 3);
            }
            std::fclose(f);
        }
    }
    HZ_INFO("Edo: colocados %d, fallos agua %d, pendiente %d, bajo %d, ocupado %d", placedN, failWater, failSlope, failLow, failOcc);
    HZ_INFO("Edo: %zu piezas (%d manzanas, %d residencias), %zu colisiones, %zu celdas en %.0f ms", m_items.size(), blocks,
            yashikiCount, m_bodies.size(), m_cells.size(), timer.millis());
    m_items.clear();
    m_items.shrink_to_fit();
    e.renderer.endMeshBatch();
}

void EdoCity::collectOccluders(double minX, double minZ, double maxX, double maxZ, const MeshLibrary& meshes,
                               std::vector<ShadowOccluder>& out) const {
    for (const Cell& c : m_cells) {
        if (c.origin.x + kCell + 60.0 < minX || c.origin.x - 60.0 > maxX || c.origin.z + kCell + 60.0 < minZ || c.origin.z - 60.0 > maxZ)
            continue;
        for (const Cell::Group& g : c.groups) {
            if (!g.shadow || !g.volume) continue;
            const MeshRange& r = meshes.range(g.mesh);
            const vec3 bc = (r.boundsMin + r.boundsMax) * 0.5f, bh = (r.boundsMax - r.boundsMin) * 0.5f;
            for (const InstanceData& d : g.inst) {
                if (bh.y * d.scale < 0.4f) continue;  // suelos, losas y agua: no hacen sombra
                const double wx = c.origin.x + d.offset.x, wz = c.origin.z + d.offset.z;
                if (wx < minX || wx > maxX || wz < minZ || wz > maxZ) continue;
                const float co = std::cos(d.yaw), si = std::sin(d.yaw);
                ShadowOccluder o;
                o.center = dvec2(wx + (co * bc.x + si * bc.z) * d.scale, wz + (-si * bc.x + co * bc.z) * d.scale);
                o.half = vec2(bh.x, bh.z) * d.scale;
                o.cosYaw = co;
                o.sinYaw = si;
                o.base = float(c.origin.y) + d.offset.y + r.boundsMin.y * d.scale;
                o.top = float(c.origin.y) + d.offset.y + r.boundsMax.y * d.scale;
                out.push_back(o);
            }
        }
    }
    for (const ShadowOccluder& o : m_runOccluders) {  // tramos de muro de los lotes, uno a uno
        const double r = double(std::max(o.half.x, o.half.y));
        if (o.center.x + r < minX || o.center.x - r > maxX || o.center.y + r < minZ || o.center.y - r > maxZ) continue;
        out.push_back(o);
    }
}

void EdoCity::submit(Renderer& r, const Camera& cam, float shadowDistance) {
    const mat4 vp = perspectiveReversedInfinite(cam.fovY, r.aspect(), cam.nearPlane) * cam.viewRotation();
    const Frustum fr = Frustum::fromMatrix(vp, true);
    const float maxDist = 2600.0f;
    for (const Cell& c : m_cells) {
        const double dx = std::max({c.origin.x - cam.position.x, 0.0, cam.position.x - (c.origin.x + kCell)});
        const double dz = std::max({c.origin.z - cam.position.z, 0.0, cam.position.z - (c.origin.z + kCell)});
        const float d = float(std::sqrt(dx * dx + dz * dz));
        if (d > maxDist) continue;
        const vec3 rel = vec3(c.origin - cam.position);
        const vec3 mn(rel.x - c.radius, c.minY - float(cam.position.y) - 1.0f, rel.z - c.radius);
        const vec3 mx(rel.x + kCell + c.radius, c.maxY - float(cam.position.y) + 1.0f, rel.z + kCell + c.radius);
        const bool shadow = d < shadowDistance;
        if (!fr.testAABB(mn, mx) && !(shadow && d < shadowDistance * 0.5f)) continue;
        for (const Cell::Group& g : c.groups) {
            if (g.inst.empty()) continue;
            // arboles: menos alcance que los edificios
            if (g.lodDist > 0.0f && g.lodDist < 200.0f && d > 1400.0f) continue;
            if (g.lodDist < 0.0f && d > -g.lodDist) continue;  // mobiliario: alcance corto
            const MeshId m = (g.lodDist > 0.0f && d > g.lodDist) ? g.lod : g.mesh;

            r.drawInstances(m, c.origin, g.inst.data(), u32(g.inst.size()), g.shadow && shadow);
        }
    }
}

void EdoCity::submitLights(Renderer& r, const Camera& cam, MeshId stoneLanternGlow) {
    const float night = r.nightFactor();
    if (night <= 0.01f) return;
    for (const Lamp& l : m_lamps) {
        const double dx = l.flame.x - cam.position.x, dz = l.flame.z - cam.position.z, d2 = dx * dx + dz * dz;
        if (d2 > 420.0 * 420.0) continue;
        const MeshId g = l.kind == 0 ? stoneLanternGlow : l.kind == 1 ? m_m.chochinGlow : m_m.andonGlow;
        const vec3 em = (l.kind == 1 ? vec3(3.4f, 1.1f, 0.45f) : vec3(4.0f, 2.2f, 0.8f)) * night;
        r.drawMesh(g, l.base, glm::angleAxis(l.yaw, vec3(0, 1, 0)), vec3(l.scale), vec4(0.95f, 0.88f, 0.7f, 0.9f), em);
        if (d2 < 170.0 * 170.0)
            r.addLight(l.flame, l.kind == 0 ? 7.0f * l.scale : l.kind == 1 ? 6.5f : 9.0f,
                       l.kind == 1 ? vec3(2.2f, 0.9f, 0.45f) : vec3(2.2f, 1.35f, 0.62f));
    }
}

void EdoCity::shutdown(PhysicsWorld& physics) {
    for (BodyId b : m_bodies) physics.destroyBody(b);
    m_bodies.clear();
    m_cells.clear();
    m_runOccluders.clear();
}
} // namespace game
