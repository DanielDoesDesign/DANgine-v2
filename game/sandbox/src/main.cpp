// Sandbox game: a player in a grid-map test room, playable by keyboard/mouse or over MCP.
#include "entities.h"
#include "hud.h"
#include "player.h"
#include "sandbox_tools.h"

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
        if (!loadLevel(renderer)) {
            return true; // keep running with the test pattern so the problem is visible
        }
        player_.registerWatches();
        registerSandboxTools(player_, map_, entities_);
        dangine::watch("sb_gems", [this] { return static_cast<double>(entities_.gemsTaken()); }, "gems picked up");
        registerCommands();
        hud_.message(std::format("Welcome to {}.", map_.name));
        return true;
    }

    void onUpdate(float dt) override {
        if (!levelOk_) return;
        dangine::Input& in = dangine::input();
        if (in.pressed(dangine::Key::N)) {
            player_.setNoclip(!player_.noclip());
        }
        player_.update(dt, in, mouseSensitivity_->asFloat());
        time_ += dt;
        hud_.observe(player_, time_);
        entities_.update(player_, hud_);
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
        entities_.draw(r, time_);
        if (showHud_->asBool()) hud_.draw(r, player_, time_);
    }

private:
    bool loadLevel(dangine::Renderer& r) {
        using namespace dangine;
        std::string error;
        if (!loadGridMap("assets/maps/test_room.json", map_, error)) {
            log::error("sandbox: map load failed: {}", error);
            return false;
        }
        world_.clear();
        addGridMapColliders(world_, map_);
        entities_.load(map_, r, world_);
        const GridLighting lighting = entities_.lighting(map_);
        entities_.setLighting(map_, lighting, r);
        GridMapMeshes meshes = buildGridMapMeshes(map_, lighting);
        wallMesh_ = r.createMesh(meshes.walls);
        floorMesh_ = r.createMesh(meshes.floor);
        ceilingMesh_ = r.createMesh(meshes.ceiling);
        wallTex_ = loadTexture(r, map_.wallTexture);
        floorTex_ = loadTexture(r, map_.floorTexture);
        ceilingTex_ = loadTexture(r, map_.ceilingTexture);
        player_.spawn(map_, world_);
        levelOk_ = wallMesh_ && floorMesh_ && ceilingMesh_;
        log::info("sandbox: loaded '{}' ({}x{} tiles, {} colliders)", map_.name, map_.width(), map_.height(),
                  world_.boxes().size());
        return levelOk_;
    }

    void registerCommands() {
        using namespace dangine;
        Console& c = console();
        c.addCommand("respawn", "return the player to the map spawn", [this](const Console::Args&, std::string& out) {
            player_.spawn(map_, world_);
            entities_.reset();
            hud_.message("You are back at the entrance.");
            out += "ok\n";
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
    Entities entities_;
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
