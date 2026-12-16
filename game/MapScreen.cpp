#include "MapScreen.h"
#include "core/Log.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace game {

namespace {
u32 packRGB(vec3 c) {
    c = glm::clamp(c, vec3(0.0f), vec3(1.0f)) * 255.0f + 0.5f;
    return u32(c.r) | (u32(c.g) << 8) | (u32(c.b) << 16) | 0xFF000000u;
}
vec3 unpackRGB(u32 c) { return vec3(float(c & 255u), float((c >> 8) & 255u), float((c >> 16) & 255u)) / 255.0f; }

std::string sfmt(const char* f, double a, double b = 0.0) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), f, a, b);
    return buf;
}

const vec4 kPaper(0.96f, 0.93f, 0.85f, 1.0f), kRed(0.80f, 0.12f, 0.08f, 1.0f), kInk(0.04f, 0.03f, 0.03f, 0.92f);
const vec3 kDeepSea(0.10f, 0.21f, 0.34f), kShallowSea(0.36f, 0.58f, 0.66f);
} // namespace

// ---------------------------------------------------------------------------------------
// Imagen del mapa: mitad de resolucion que el mapa horneado (1536 px para 3072 texeles), con
// relieve sombreado desde el noroeste (exagerado x4 para que se lean las cordilleras),
// agua por profundidad y la costa oscurecida. Mips en CPU (caja 2x2).
// ---------------------------------------------------------------------------------------
void MapScreen::build(Engine& e) {
    if (!e.worldMap || !e.worldMap->loaded()) return;
    const WorldMap& wm = *e.worldMap;
    const u32 n = wm.resolution();
    const u32 N = std::max(1u, n / 2);
    m_minX = wm.minX();
    m_minZ = wm.minZ();
    m_size = wm.worldSize();

    const auto& hd = wm.heightData();
    const auto& wd = wm.waterData();
    const auto& cd = wm.colorData();
    const float hmin = wm.heightMin(), hscale = (wm.heightMax() - wm.heightMin()) / 65535.0f;
    std::vector<float> H(size_t(N) * N), W(size_t(N) * N);
    std::vector<vec3> C(size_t(N) * N);
    std::vector<u8> ocean(size_t(N) * N);
    for (u32 j = 0; j < N; ++j)
        for (u32 i = 0; i < N; ++i) {
            float h = 0.0f, w = -1e9f;
            vec3 c(0.0f);
            int oc = 0;
            for (u32 dz = 0; dz < 2; ++dz)
                for (u32 dx = 0; dx < 2; ++dx) {
                    const size_t s = size_t(std::min(j * 2 + dz, n - 1)) * n + std::min(i * 2 + dx, n - 1);
                    h += hmin + float(hd[s]) * hscale;
                    w = std::max(w, hmin + float(wd[s]) * hscale);
                    c += unpackRGB(cd[s]);
                    oc += (cd[s] >> 24) == 0u ? 1 : 0;
                }
            const size_t o = size_t(j) * N + i;
            H[o] = h * 0.25f;
            W[o] = w;
            C[o] = c * 0.25f;
            ocean[o] = oc >= 2;
        }
    auto isWater = [&](size_t o) { return (W[o] > hmin + 0.5f && W[o] > H[o]) || (ocean[o] && H[o] < 0.5f); };

    std::vector<std::vector<u32>> mips(1);
    std::vector<u32>& img = mips[0];
    img.resize(size_t(N) * N);
    const float cell = float(m_size / double(N));
    const vec3 L = glm::normalize(vec3(-1.0f, 1.4f, -1.0f));  // luz del noroeste (norte = -z)
    for (u32 j = 0; j < N; ++j)
        for (u32 i = 0; i < N; ++i) {
            const size_t o = size_t(j) * N + i;
            auto at = [&](int x, int z) {
                x = std::clamp(x, 0, int(N) - 1);
                z = std::clamp(z, 0, int(N) - 1);
                return size_t(z) * N + size_t(x);
            };
            vec3 col;
            if (isWater(o)) {
                const float level = std::max(W[o], 0.0f);
                const float depth = std::max(0.0f, level - H[o]);
                col = glm::mix(kShallowSea, kDeepSea, glm::smoothstep(0.0f, 30.0f, depth));
            } else {
                const float dx = (H[at(int(i) + 1, int(j))] - H[at(int(i) - 1, int(j))]) / (2.0f * cell);
                const float dz = (H[at(int(i), int(j) + 1)] - H[at(int(i), int(j) - 1)]) / (2.0f * cell);
                const vec3 nrm = glm::normalize(vec3(-dx * 4.0f, 1.0f, -dz * 4.0f));
                const float shade = glm::clamp(glm::dot(nrm, L) / L.y, 0.35f, 1.45f);
                col = C[o] * glm::mix(1.0f, shade, 0.85f);
                // costa: borde oscuro como en un mapa dibujado
                const bool coast = isWater(at(int(i) + 1, int(j))) || isWater(at(int(i) - 1, int(j))) ||
                                   isWater(at(int(i), int(j) + 1)) || isWater(at(int(i), int(j) - 1));
                if (coast) col *= 0.55f;
            }
            img[o] = packRGB(col);
        }
    // cadena de mips
    for (u32 w = N; w > 1;) {
        const u32 nw = std::max(1u, w / 2);
        const std::vector<u32>& src = mips.back();
        std::vector<u32> dst(size_t(nw) * nw);
        for (u32 j = 0; j < nw; ++j)
            for (u32 i = 0; i < nw; ++i) {
                vec3 c(0.0f);
                for (u32 d = 0; d < 4; ++d)
                    c += unpackRGB(src[size_t(std::min(j * 2 + d / 2, w - 1)) * w + std::min(i * 2 + d % 2, w - 1)]);
                dst[size_t(j) * nw + i] = packRGB(c * 0.25f);
            }
        mips.push_back(std::move(dst));
        w = nw;
    }
    e.renderer.ui().setImage(N, N, mips);
    m_ready = true;
    HZ_INFO("Mapa (M): imagen de %ux%u, %u mips", N, N, u32(mips.size()));
}

// ---------------------------------------------------------------------------------------
MapScreen::View MapScreen::view(Engine& e) const {
    const vec2 S = e.renderer.ui().screen();
    const float u = std::max(1.0f, S.y / 540.0f);
    View v;
    v.pos = vec2(16.0f * u, 46.0f * u);
    v.size = vec2(S.x - 32.0f * u, S.y - 46.0f * u - 40.0f * u);
    v.ppu = v.size.y * m_zoom;
    return v;
}

vec2 MapScreen::toScreen(const View& v, double x, double z) const {
    const vec2 uv(float((x - m_minX) / m_size), float((z - m_minZ) / m_size));
    return v.pos + v.size * 0.5f + (uv - m_center) * v.ppu;
}

vec2 MapScreen::toUv(const View& v, const vec2& s) const { return m_center + (s - (v.pos + v.size * 0.5f)) / v.ppu; }

void MapScreen::clampCenter() { m_center = glm::clamp(m_center, vec2(0.0f), vec2(1.0f)); }

void MapScreen::open(Engine& e, const dvec3& focus) {
    m_open = true;
    m_wasCaptured = e.window.cursorCaptured();
    e.window.setCursorCaptured(false);
    if (m_zoom > 1.01f) {
        m_center = vec2(float((focus.x - m_minX) / m_size), float((focus.z - m_minZ) / m_size));
        clampCenter();
    } else {
        m_center = vec2(0.5f);
    }
}

void MapScreen::close(Engine& e) {
    m_open = false;
    if (m_wasCaptured) e.window.setCursorCaptured(true);
}

bool MapScreen::update(Engine& e, dvec3& travelTo) {
    const Input& in = e.input;
    if (in.pressed(GLFW_KEY_M) || in.pressed(GLFW_KEY_ESCAPE)) {
        close(e);
        return false;
    }
    View v = view(e);
    const vec2 mouse = in.mousePos();
    const bool inside = mouse.x >= v.pos.x && mouse.y >= v.pos.y && mouse.x <= v.pos.x + v.size.x && mouse.y <= v.pos.y + v.size.y;

    // zoom hacia el cursor (rueda) o hacia el centro (+/- y RePag/AvPag)
    float steps = in.scrollDelta();
    if (in.pressed(GLFW_KEY_EQUAL) || in.pressed(GLFW_KEY_KP_ADD) || in.pressed(GLFW_KEY_PAGE_UP)) steps += 1.0f;
    if (in.pressed(GLFW_KEY_MINUS) || in.pressed(GLFW_KEY_KP_SUBTRACT) || in.pressed(GLFW_KEY_PAGE_DOWN)) steps -= 1.0f;
    if (steps != 0.0f) {
        const vec2 anchor = (inside && in.scrollDelta() != 0.0f) ? mouse : v.pos + v.size * 0.5f;
        const vec2 uvBefore = toUv(v, anchor);
        m_zoom = glm::clamp(m_zoom * std::pow(1.3f, steps), 1.0f, 48.0f);
        v.ppu = v.size.y * m_zoom;
        m_center = uvBefore - (anchor - (v.pos + v.size * 0.5f)) / v.ppu;
        clampCenter();
    }
    // desplazar: arrastrar con clic izquierdo o WASD / flechas
    if (in.mousePressed(GLFW_MOUSE_BUTTON_LEFT)) m_dragPixels = 0.0f;
    if (in.mouseDown(GLFW_MOUSE_BUTTON_LEFT)) {
        m_center -= in.mouseDelta() / v.ppu;
        m_dragPixels += glm::length(in.mouseDelta());
    }
    vec2 pan(0.0f);
    if (in.down(GLFW_KEY_W) || in.down(GLFW_KEY_UP)) pan.y -= 1.0f;
    if (in.down(GLFW_KEY_S) || in.down(GLFW_KEY_DOWN)) pan.y += 1.0f;
    if (in.down(GLFW_KEY_A) || in.down(GLFW_KEY_LEFT)) pan.x -= 1.0f;
    if (in.down(GLFW_KEY_D) || in.down(GLFW_KEY_RIGHT)) pan.x += 1.0f;
    m_center += pan * (0.6f / 60.0f) / m_zoom;
    clampCenter();

    // viajar: clic derecho sobre el mapa
    if (inside && in.mousePressed(GLFW_MOUSE_BUTTON_RIGHT)) {
        const vec2 uv = toUv(v, mouse);
        if (uv.x >= 0.0f && uv.y >= 0.0f && uv.x <= 1.0f && uv.y <= 1.0f) {
            travelTo = dvec3(m_minX + double(uv.x) * m_size, 0.0, m_minZ + double(uv.y) * m_size);
            close(e);
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------------------
void MapScreen::draw(Engine& e, const dvec3& player, const vec3& facing, bool flying, const std::vector<Marker>& markers) {
    UiRenderer& ui = e.renderer.ui();
    const WorldMap& wm = *e.worldMap;
    const vec2 S = ui.screen();
    const float u = std::max(1.0f, S.y / 540.0f);
    const View v = view(e);
    const vec2 v1 = v.pos + v.size;
    auto insideView = [&](const vec2& p, float pad = 0.0f) {
        return p.x >= v.pos.x - pad && p.y >= v.pos.y - pad && p.x <= v1.x + pad && p.y <= v1.y + pad;
    };

    // fondo y mar abierto (fuera de la imagen)
    ui.rect(vec2(0.0f), S, vec4(0.03f, 0.035f, 0.05f, 0.94f));
    ui.rect(v.pos, v.size, vec4(kDeepSea, 1.0f));

    // imagen recortada a la vista
    {
        const vec2 a = glm::clamp(toUv(v, v.pos), vec2(0.0f), vec2(1.0f));
        const vec2 b = glm::clamp(toUv(v, v1), vec2(0.0f), vec2(1.0f));
        if (b.x > a.x && b.y > a.y) {
            const vec2 p0 = v.pos + v.size * 0.5f + (a - m_center) * v.ppu;
            ui.image(p0, (b - a) * v.ppu, a, b);
        }
    }

    // cuadricula de longitud / latitud (cada grado; cada medio grado con mucho zoom)
    {
        double lonA, latA, lonB, latB;
        wm.toLonLat(m_minX + double(toUv(v, v.pos).x) * m_size, m_minZ + double(toUv(v, v.pos).y) * m_size, lonA, latA);
        wm.toLonLat(m_minX + double(toUv(v, v1).x) * m_size, m_minZ + double(toUv(v, v1).y) * m_size, lonB, latB);
        // paso de la cuadricula: el menor que deje al menos ~48 px entre lineas (las etiquetas no se pisan)
        const float pxPerDeg = std::abs(toScreen(v, wm.fromLonLat(lonA + 1.0, latA).x, 0.0).x - toScreen(v, wm.fromLonLat(lonA, latA).x, 0.0).x);
        static const double steps[] = {0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0};
        double step = 10.0;
        for (double c : steps)
            if (float(c) * pxPerDeg >= 48.0f * u) {
                step = c;
                break;
            }
        const char* fmtLon = step < 0.25 ? "%.1fE" : step < 1.0 ? "%.2fE" : "%.0fE";
        const char* fmtLat = step < 0.25 ? "%.1fN" : step < 1.0 ? "%.2fN" : "%.0fN";
        const vec4 line(0.95f, 0.92f, 0.82f, 0.16f), label(0.95f, 0.92f, 0.82f, 0.75f);
        for (double lon = std::ceil(lonA / step) * step; lon <= lonB; lon += step) {
            const float x = toScreen(v, wm.fromLonLat(lon, latA).x, 0.0).x;
            ui.rect(vec2(x, v.pos.y), vec2(1.0f, v.size.y), line);
            ui.text(vec2(x + 3.0f * u, v.pos.y + 4.0f * u), 1.0f * u, label, sfmt(fmtLon, lon), false);
        }
        for (double lat = std::ceil(latB / step) * step; lat <= latA; lat += step) {
            const float y = toScreen(v, 0.0, wm.fromLonLat(lonA, lat).z).y;
            ui.rect(vec2(v.pos.x, y), vec2(v.size.x, 1.0f), line);
            if (y > v.pos.y + 16.0f * u) ui.text(vec2(v.pos.x + 4.0f * u, y + 3.0f * u), 1.0f * u, label, sfmt(fmtLat, lat), false);
        }
    }

    // lugares, santuario y campamentos
    const vec2 mouse = e.input.mousePos();
    for (const Marker& m : markers) {
        const vec2 p = toScreen(v, m.position.x, m.position.z);
        if (!insideView(p)) continue;
        const bool hover = glm::length(p - mouse) < 9.0f * u;
        vec4 col = kPaper;
        float r = 3.0f * u;
        if (m.kind == MarkerKind::Shrine) col = kRed, r = 4.0f * u;
        if (m.kind == MarkerKind::Camp) col = vec4(0.25f, 0.05f, 0.04f, 1.0f), r = 3.0f * u;
        // rombo con contorno
        const float o = r + 1.5f * u;
        ui.triangle(p + vec2(0, -o), p + vec2(o, 0), p + vec2(0, o), vec4(0, 0, 0, 0.8f));
        ui.triangle(p + vec2(0, -o), p + vec2(0, o), p + vec2(-o, 0), vec4(0, 0, 0, 0.8f));
        ui.triangle(p + vec2(0, -r), p + vec2(r, 0), p + vec2(0, r), col);
        ui.triangle(p + vec2(0, -r), p + vec2(0, r), p + vec2(-r, 0), col);
        const bool showName = hover || m.kind == MarkerKind::Shrine || m_zoom >= 2.4f;
        if (showName && !m.name.empty())
            ui.text(p + vec2(o + 3.0f * u, -3.5f * u), (hover ? 1.3f : 1.05f) * u, hover ? vec4(1.0f, 0.9f, 0.5f, 1.0f) : kPaper, m.name);
    }

    // jugador: flecha en la direccion de la camara / del personaje (parpadea suave)
    {
        const vec2 p = toScreen(v, player.x, player.z);
        vec2 f(facing.x, facing.z);
        f = glm::length(f) > 1e-4f ? glm::normalize(f) : vec2(0.0f, -1.0f);
        const vec2 r(-f.y, f.x);
        const float s = 8.0f * u * (1.0f + 0.08f * std::sin(e.time() * 6.0f));
        const vec2 tip = p + f * s * 1.3f, l = p - f * s * 0.8f + r * s * 0.8f, rr = p - f * s * 0.8f - r * s * 0.8f, back = p - f * s * 0.35f;
        const float k = 1.0f + 2.2f * u / s;
        auto grow = [&](const vec2& q) { return p + (q - p) * k; };
        ui.triangle(grow(tip), grow(l), grow(back), vec4(0, 0, 0, 0.9f));
        ui.triangle(grow(tip), grow(back), grow(rr), vec4(0, 0, 0, 0.9f));
        const vec4 col = flying ? vec4(0.55f, 0.85f, 1.0f, 1.0f) : vec4(1.0f, 0.22f, 0.12f, 1.0f);
        ui.triangle(tip, l, back, col);
        ui.triangle(tip, back, rr, col * vec4(0.8f, 0.8f, 0.8f, 1.0f));
    }

    // marco de la vista
    ui.frame(v.pos - vec2(2.0f * u), v.size + vec2(4.0f * u), 2.0f * u, vec4(0.0f, 0.0f, 0.0f, 0.9f));

    // titulo y escala
    ui.text(vec2(v.pos.x, 14.0f * u), 2.6f * u, kPaper, "MAPA DE JAPÓN");
    ui.rect(vec2(v.pos.x, 36.0f * u), vec2(140.0f * u, 2.0f * u), kRed);
    {
        const double metersPerPixel = m_size / double(v.ppu);
        static const double nice[] = {0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 50};
        double km = nice[0];
        for (double c : nice)
            if (c * 1000.0 / metersPerPixel <= 150.0 * u) km = c;
        const float w = float(km * 1000.0 / metersPerPixel);
        const vec2 p(v1.x - w - 14.0f * u, 26.0f * u);
        ui.rect(p, vec2(w, 4.0f * u), kPaper);
        ui.rect(p, vec2(w * 0.5f, 4.0f * u), vec4(0.2f, 0.2f, 0.2f, 1.0f));
        ui.frame(p, vec2(w, 4.0f * u), 1.0f, vec4(0, 0, 0, 1));
        ui.text(p + vec2(0.0f, -11.0f * u), 1.1f * u, kPaper, km < 1.0 ? sfmt("%.0f m", km * 1000.0) : sfmt("%.0f km", km));
        ui.text(vec2(p.x - ui.textWidth(sfmt("x%.1f", m_zoom), 1.1f * u) - 14.0f * u, 22.0f * u), 1.1f * u,
                vec4(kPaper.r, kPaper.g, kPaper.b, 0.7f), sfmt("x%.1f", m_zoom));
    }

    // informacion bajo el cursor
    if (insideView(mouse)) {
        const vec2 uv = toUv(v, mouse);
        if (uv.x >= 0.0f && uv.y >= 0.0f && uv.x <= 1.0f && uv.y <= 1.0f) {
            const double x = m_minX + double(uv.x) * m_size, z = m_minZ + double(uv.y) * m_size;
            double lon, lat;
            wm.toLonLat(x, z, lon, lat);
            const float h = wm.height(x, z), w = wm.waterLevel(x, z);
            bool water = w > -100.0f && w > h;
            std::string where = water ? (w > 0.5f ? "Lago" : "Mar") : biomeName(wm.biome(x, z));
            // rios: el nombre del mas cercano (la franja del cauce es mas ancha que el agua)
            if (const RiverNet* rn = e.terrain ? e.terrain->rivers() : nullptr) {
                float rd = 0.0f;
                const int ri = rn->nearest(x, z, 40.0f, &rd);
                if (ri >= 0 && rd < 12.0f) where = "Rio " + wm.rivers()[size_t(ri)].name, water = true;
            }
            std::string alt = water ? sfmt("Profundidad %.0f m", double(std::max(w, 0.0f) - h)) : sfmt("Altitud %.0f m", double(h));
            const vec2 p(v.pos.x + 10.0f * u, v1.y - 46.0f * u);
            ui.rect(p - vec2(6.0f * u), vec2(250.0f * u, 42.0f * u), kInk);
            ui.text(p, 1.5f * u, vec4(1.0f, 0.9f, 0.5f, 1.0f), where);
            ui.text(p + vec2(0.0f, 14.0f * u), 1.1f * u, kPaper, sfmt("%.3fN  %.3fE", lat, lon) + "   " + alt);
            ui.text(p + vec2(0.0f, 24.0f * u), 1.0f * u, vec4(kPaper.r, kPaper.g, kPaper.b, 0.6f), "Clic derecho: viajar aquí");
        }
    }

    // controles
    ui.textCentered(vec2(S.x * 0.5f, S.y - 20.0f * u), 1.2f * u, vec4(kPaper.r, kPaper.g, kPaper.b, 0.85f),
                    "RUEDA ZOOM - ARRASTRAR / WASD MOVER - CLIC DER. VIAJAR - M / ESC CERRAR");
}
} // namespace game
