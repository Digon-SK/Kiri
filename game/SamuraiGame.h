#pragma once
#include "JapanAssets.h"
#include "JapanFlora.h"
#include "EdoCity.h"
#include "JapanLandmarks.h"
#include "MapScreen.h"
#include "RoninAI.h"
#include "Samurai.h"
#include "ThirdPersonCamera.h"
#include <memory>
#include <string>
#include <vector>

namespace game {

// Juego de samuráis en mundo abierto (primer hito): el santuario como punto de partida,
// campamentos de ronin repartidos por el bosque, combate fisico con katana y sandbox.
class SamuraiGame : public Application {
public:
    std::string title() const override { return "Kiri"; }
    void onInit(Engine& e) override;
    void onUpdate(Engine& e, float dt) override;
    void onFixedUpdate(Engine& e, float dt) override;
    void onRender(Engine& e) override;
    void onShutdown(Engine& e) override;

private:
    struct Enemy {
        std::unique_ptr<Samurai> body;
        float splashT = 0.0f;
        RoninAI ai;
        int camp = -1;
    };
    struct Prop {  // malla estatica del mundo (santuario, torii, faroles, tiendas, hogueras)
        MeshId mesh;
        dvec3 position;
        quat rotation;
        vec3 scale;
        vec4 color;
    };
    struct Camp {
        dvec3 center;
        std::string name;
    };
    struct Crate {
        BodyId body;
    };
    struct Particle {
        dvec3 position;
        vec3 velocity;
        float life, maxLife, size;
        vec3 color;
        bool emissive;
        float gravity;
    };
    struct Message {
        std::string text;
        vec4 color;
        float time, duration;
    };

    // Mundo
    dvec3 findFlatSpot(Engine& e, const dvec3& around, float minRadius, float maxRadius, u32 seed) const;
    void buildShrine(Engine& e, const dvec3& spawn);
    void placeLandmarkProps(Engine& e);
    void drawWaterfalls(Engine& e);
    void buildCamp(Engine& e, const dvec3& center, int ronins, u32 seed, const std::string& name);
    float groundMin(Engine& e, const dvec3& c, float radius) const;
    void spawnRonin(Engine& e, const dvec3& pos, int camp, u32 seed, bool alerted);
    void spawnCrate(Engine& e, const dvec3& pos, const vec3& velocity = vec3(0.0f));

    // Juego
    void updatePlayer(Engine& e, float dt);
    void updateFreeCamera(Engine& e, float dt);
    // Recorrido por los biomas del mapa (F10 o HZ_TOUR=1) y aviso del bioma actual
    void updateTour(Engine& e, float dt);
    void gotoTourStop(Engine& e, int index);
    // Mapa (M) y viajes: en vuelo se mueve la camara; a pie se espera a que exista la colision
    // del terreno en el destino antes de colocar al samurai
    void openMap(Engine& e);
    void travel(Engine& e, const dvec3& dest);
    void updateTravel(Engine& e);
    void drawExploreHud(Engine& e);
    void devKeys(Engine& e);
    void resolveCombat(Engine& e);
    void onHit(Engine& e, Samurai& attacker, Samurai& victim, const HitResult& r, const dvec3& point, const vec3& dir);
    Samurai* pickLockTarget(Engine& e);
    void burst(const dvec3& p, const vec3& dir, int count, const vec3& color, bool emissive, float speed, float size);
    void waterEffects(Engine& e, Samurai& s, float dt);  // salpicaduras al caer al agua y al correr por ella
    void message(const std::string& text, const vec4& color = vec4(1.0f), float duration = 2.0f);
    void cycleColorPreset(PostSettings& p);

    // Render
    void drawWorld(Engine& e);
    void drawHud(Engine& e);
    bool project(Engine& e, const dvec3& world, vec2& screen) const;

    JapanMeshes m_meshes{};
    MapScreen m_map;
    std::vector<MapScreen::Marker> m_mapMarkers;
    bool m_explore = false;        // --explorar / HZ_EXPLORE: sin ronin, vuelo libre por el mapa
    bool m_travelPending = false;
    dvec3 m_travelDest{0.0};
    float m_travelWait = 0.0f;
    FloraMeshes m_flora{};
    JapanLandmarks m_landmarks;
    LandmarkMeshes m_lm{};
    EdoCity m_edo;  // Edo en 1868
    int m_tourIndex = -1;
    float m_tourTimer = 0.0f;
    bool m_tourAuto = false;
    Biome m_lastBiome = Biome::Count;
    float m_biomeTimer = 0.0f;
    std::vector<ClearZone> m_clearZones;
    std::vector<Prop> m_props;
    std::vector<dvec3> m_lanternLights;
    std::vector<dvec3> m_fires;
    std::vector<Camp> m_camps;
    std::vector<Crate> m_crates;
    std::vector<BodyId> m_staticBodies;

    Samurai m_player;
    float m_playerSplashT = 0.0f;
    std::vector<Enemy> m_enemies;
    ThirdPersonCamera m_cam;
    Samurai* m_lock = nullptr;
    bool m_lockRetarget = false;
    dvec3 m_respawnPoint{0.0};
    float m_respawnHeading = 0.0f;
    float m_deadTimer = 0.0f;

    std::vector<Particle> m_particles;
    std::vector<Message> m_messages;
    float m_moveRatio = 0.0f;     // 0 quieto, 1 andar, 2 trotar, 3 esprintar (como el blend ratio de SA)
    vec2 m_lastMoveDir{0.0f, -1.0f};
    bool m_sprinting = false;
    float m_pendingAttack = 0.0f;
    AttackKind m_pendingKind = AttackKind::Light;
    float m_hitStop = 0.0f;
    bool m_userPause = false;
    bool m_freeCam = false;
    bool m_showHelp = true;
    float m_helpTimer = 14.0f;
    float m_time = 0.0f;
    int m_defeated = 0;
    bool m_areaCleared = false;
    u32 m_seed = 1;

    // Ajustes de desarrollo
    int m_colorPreset = 0;
    int m_timeScaleIndex = 1;
    int m_fpsCapIndex = 0;
    bool m_limp = false;
    float m_freeSpeed = 0.0f;
    void perfBisect(Engine& e, float dt);
    void inputScript(Engine& e, float dt);  // HZ_INPUT_SCRIPT: recorrido de prueba de controles
    bool m_inputScript = false;
    bool m_mapDemo = false;     // HZ_MAP_DEMO: abre el mapa, hace zoom y viaja (prueba del mapa)
    void mapDemo(Engine& e, float dt);
    bool m_bisect = false;      // HZ_PERF_BISECT: apaga subsistemas por turnos y mide
    int m_bisectStep = -1;
    double m_bisectMs = 0.0;
    int m_bisectFrames = 0;
    bool m_hideHud = false, m_hideChars = false, m_hideProps = false;
    bool m_uiHidden = false;    // F1: sin interfaz (para mirar o capturar el juego)
    int m_demo = 0;          // HZ_SAMURAI_DEMO: duelo automatico para pruebas
    float m_demoTimer = 0.0f;
};
} // namespace game
