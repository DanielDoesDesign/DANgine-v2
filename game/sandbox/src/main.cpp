// Sandbox game: a player in a grid-map test room, playable by keyboard/mouse or over MCP.
// Level objects are entities built from components (components.h) by prefabs (prefabs.cpp)
// and driven by systems (systems.cpp).
#include "game_context.h"
#include "hud.h"
#include "player.h"
#include "prefabs.h"
#include "sandbox_tools.h"
#include "systems.h"

#include <dangine/dangine.h>

#include <format>

namespace {

class Sandbox final : public dangine::App {
public:
    bool onInit(dangine::Renderer& renderer) override {
        using namespace dangine;
        testPattern_ = cvars().add("sb_test_pattern", "0", "sandbox: show the diagnostic pattern instead of the room");
        mouseSensitivity_ = cvars().add("sb_mouse_sens", "0.0025", "sandbox: radians per mouse pixel");
        showHud_ = cvars().add("sb_hud", "1", "sandbox: draw the HUD and message log");
        ctx_.map = &map_;
        ctx_.collision = &world_;
        ctx_.renderer = &renderer;
        ctx_.hud = &hud_;
        ctx_.player = &player_;
        if (!loadLevel(renderer)) {
            return true; // keep running with the test pattern so the problem is visible
        }
        player_.registerWatches();
        registerSandboxTools(player_, map_, ctx_);
        watch("sb_gems", [this] {
            const Inventory* inv = ctx_.registry.get<Inventory>(ctx_.playerEntity);
            return inv ? static_cast<double>(inv->gems) : 0.0;
        }, "gems picked up");
        watch("sb_hp", [this] {
            const Health* h = ctx_.registry.get<Health>(ctx_.playerEntity);
            return h ? static_cast<double>(h->hp) : 0.0;
        }, "player health");
        watch("sb_enemies", [this] { return static_cast<double>(ctx_.registry.count<Brain>()); }, "monsters alive");
        registerCommands();
        hud_.message(std::format("Welcome to {}.", map_.name));
        return true;
    }

    void onUpdate(float dt) override {
        if (!levelOk_) return;
        dangine::Input& in = dangine::input();
        if (in.pressed(dangine::Key::N)) player_.setNoclip(!player_.noclip());
        player_.update(dt, in, mouseSensitivity_->asFloat());
        if (in.pressed(dangine::Key::F)) playerAttack(ctx_);
        time_ += dt;
        playerSyncSystem(ctx_);
        brainSystem(ctx_, dt);
        bodySystem(ctx_, dt);
        combatSystem(ctx_, dt);
        pickupSystem(ctx_);
        hud_.observe(player_, time_);
    }

    void onRender(dangine::FrameContext& frame) override {
        dangine::Renderer& r = frame.renderer;
        if (testPattern_->asBool() || !levelOk_) {
            r.clear({0.0f, 0.0f, 0.0f, 1.0f});
            r.drawTestPattern(static_cast<float>(frame.time));
            return;
        }
        r.clear({map_.fog.color, 1.0f});
        r.setCamera(player_.camera());
        r.setFog(map_.fog);
        r.setLightLevels(8);
        const glm::mat4 identity(1.0f);
        r.drawMesh(floorMesh_, floorTex_, identity);
        r.drawMesh(ceilingMesh_, ceilingTex_, identity);
        r.drawMesh(wallMesh_, wallTex_, identity);
        renderSystem(ctx_, r, time_);
        if (showHud_->asBool()) {
            const Health* h = ctx_.registry.get<Health>(ctx_.playerEntity);
            hud_.draw(r, player_, time_, h ? h->hp : 0.0f, h && h->hurtFlash > 0.0f);
        }
    }

private:
    bool loadLevel(dangine::Renderer& r) {
        using namespace dangine;
        std::string error;
        if (!loadGridMap("assets/maps/test_room.json", map_, error)) {
            log::error("sandbox: map load failed: {}", error);
            return false;
        }
        if (!ctx_.assets.load(r)) {
            log::error("sandbox: asset load failed");
            return false;
        }
        populate();
        GridMapMeshes meshes = buildGridMapMeshes(map_, ctx_.lighting);
        wallMesh_ = r.createMesh(meshes.walls);
        floorMesh_ = r.createMesh(meshes.floor);
        ceilingMesh_ = r.createMesh(meshes.ceiling);
        wallTex_ = loadTexture(r, map_.wallTexture);
        floorTex_ = loadTexture(r, map_.floorTexture);
        ceilingTex_ = loadTexture(r, map_.ceilingTexture);
        levelOk_ = wallMesh_ && floorMesh_ && ceilingMesh_;
        log::info("sandbox: loaded '{}' ({}x{} tiles, {} entities, {} colliders)", map_.name, map_.width(),
                  map_.height(), ctx_.registry.entities().size(), world_.boxes().size());
        return levelOk_;
    }

    // (Re)builds the level's entities from the map: player entity, props, monsters, lighting.
    void populate() {
        using namespace dangine;
        ctx_.registry.each<ModelVisual>([&](Entity, ModelVisual& m) {
            for (MeshHandle h : m.baked) ctx_.renderer->destroyMesh(h);
        });
        ctx_.registry.clear();
        world_.clear();
        addGridMapColliders(world_, map_);
        player_.spawn(map_, world_);
        ctx_.playerEntity = ctx_.registry.create();
        ctx_.registry.add<Name>(ctx_.playerEntity, {"player"});
        ctx_.registry.add<Transform>(ctx_.playerEntity, {player_.body().position});
        ctx_.registry.add<Health>(ctx_.playerEntity);
        ctx_.registry.add<Inventory>(ctx_.playerEntity);
        ctx_.registry.add<PlayerTag>(ctx_.playerEntity);
        for (const MapEntity& me : map_.entities) {
            if (spawnPrefab(ctx_, me.type, me.position, me.yawDeg) == kNoEntity) {
                log::warn("sandbox: unknown entity type '{}' ignored", me.type);
            }
        }
        lightingSystem(ctx_);
    }

    void registerCommands() {
        using namespace dangine;
        Console& c = console();
        c.addCommand("respawn", "restart the level: player to the spawn, items and monsters back",
                     [this](const Console::Args&, std::string& out) {
                         populate();
                         hud_.message("You are back at the entrance.");
                         out += "ok\n";
                     });
        c.addCommand("spawn", "spawn <prefab> [distance=2]: create a prefab in front of the player",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 2) {
                             out += "usage: spawn <prefab> [distance]\n";
                             return;
                         }
                         const float dist = a.size() > 2 ? std::stof(a[2]) : 2.0f;
                         const glm::vec3 f = player_.camera().forward();
                         const glm::vec3 at = player_.body().position +
                                              glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * dist;
                         const Entity e = spawnPrefab(ctx_, a[1], at);
                         if (e == kNoEntity) {
                             out += "unknown prefab; try:";
                             for (auto n : prefabNames()) out += std::format(" {}", n);
                             out += "\n";
                             return;
                         }
                         if (ctx_.registry.has<SpriteVisual>(e)) {
                             ctx_.registry.add<LitTint>(e, {sampleGridLight(map_, ctx_.lighting, at + glm::vec3(0, 0.5f, 0))});
                         }
                         out += std::format("spawned {} #{} at ({:.1f}, {:.1f})\n", a[1], e, at.x, at.z);
                     });
        c.addCommand("say", "say <text>: print a line in the HUD message log",
                     [this](const Console::Args& a, std::string& out) {
                         std::string text;
                         for (std::size_t i = 1; i < a.size(); ++i) text += (i > 1 ? " " : "") + a[i];
                         hud_.message(text);
                         out += "ok\n";
                     });
        c.addCommand("noclip", "toggle flying through walls (N)", [this](const Console::Args&, std::string& out) {
            player_.setNoclip(!player_.noclip());
            out += player_.noclip() ? "noclip on\n" : "noclip off\n";
        });
        c.addCommand("cam_look", "cam_look yaw pitch (degrees; yaw 0 = north/-Z, 90 = west/-X)",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 3) {
                             out += "usage: cam_look yaw pitch\n";
                             return;
                         }
                         player_.lookAngles(std::stof(a[1]), std::stof(a[2]));
                         out += "ok\n";
                     });
    }

    dangine::GridMap map_;
    dangine::CollisionWorld world_;
    Player player_;
    Hud hud_;
    GameContext ctx_;
    double time_ = 0.0;
    dangine::CVar* showHud_ = nullptr;
    dangine::CVar* testPattern_ = nullptr;
    dangine::CVar* mouseSensitivity_ = nullptr;
    bool levelOk_ = false;
    dangine::MeshHandle wallMesh_ = 0, floorMesh_ = 0, ceilingMesh_ = 0;
    dangine::TextureHandle wallTex_ = 0, floorTex_ = 0, ceilingTex_ = 0;
};

} // namespace

int main(int argc, char** argv) {
    Sandbox app;
    dangine::AppConfig config;
    config.title = "DANgine Sandbox";
    return dangine::run(app, config, argc, argv);
}
