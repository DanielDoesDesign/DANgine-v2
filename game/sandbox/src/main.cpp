// Sandbox game: an overworld with a crypt that leads down into a dungeon, playable by
// keyboard/mouse or over MCP. Level objects are entities built from components
// (components.h) by prefabs (prefabs.cpp), driven by systems (systems.cpp); levels are data
// files loaded by levels.cpp.
#include "game_context.h"
#include "hud.h"
#include "levels.h"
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
        testPattern_ = cvars().add("sb_test_pattern", "0", "sandbox: show the diagnostic pattern instead of the level");
        mouseSensitivity_ = cvars().add("sb_mouse_sens", "0.0025", "sandbox: radians per mouse pixel");
        showHud_ = cvars().add("sb_hud", "1", "sandbox: draw the HUD and message log");
        ctx_.map = &map_;
        ctx_.collision = &world_;
        ctx_.renderer = &renderer;
        ctx_.hud = &hud_;
        ctx_.player = &player_;
        if (!ctx_.assets.load(renderer)) {
            log::error("sandbox: asset load failed");
            return true; // test pattern makes the problem visible
        }
        levelOk_ = enter("overworld", "start");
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
        watch("sb_outdoors", [this] { return ctx_.terrain ? 1.0 : 0.0; }, "1 in the overworld, 0 underground");
        registerCommands();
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
        portalSystem(ctx_);
        hud_.observe(player_, time_);
        if (ctx_.travel) {
            const Travel travel = *ctx_.travel;
            ctx_.travel.reset();
            if (!travel.message.empty()) hud_.message(travel.message);
            enter(travel.level, travel.spawn);
        }
    }

    void onRender(dangine::FrameContext& frame) override {
        dangine::Renderer& r = frame.renderer;
        if (testPattern_->asBool() || !levelOk_) {
            r.clear({0.0f, 0.0f, 0.0f, 1.0f});
            r.drawTestPattern(static_cast<float>(frame.time));
            return;
        }
        const LevelView& view = ctx_.view;
        r.clear({view.clearColor, 1.0f});
        r.setCamera(player_.camera());
        if (view.sky) {
            dangine::SkySettings sky = *view.sky;
            sky.time = static_cast<float>(time_);
            r.drawSky(sky);
        }
        r.setFog(view.fog);
        r.setLightLevels(8);
        for (const LevelView::Static& s : view.statics) r.drawMesh(s.mesh, s.texture, glm::mat4(1.0f));
        renderSystem(ctx_, r, time_);
        if (showHud_->asBool()) {
            const Health* h = ctx_.registry.get<Health>(ctx_.playerEntity);
            hud_.draw(r, player_, time_, h ? h->hp : 0.0f, h && h->hurtFlash > 0.0f);
        }
    }

private:
    bool enter(const std::string& level, const std::string& spawn) {
        if (!loadLevel(ctx_, level, spawn)) return false;
        hud_.setTitle(ctx_.levelTitle);
        hud_.fadeIn(0.8);
        hud_.message(std::format("{}.", ctx_.levelTitle));
        return true;
    }

    void registerCommands() {
        using namespace dangine;
        Console& c = console();
        c.addCommand("respawn", "restart the current level: player to its start, items and monsters back",
                     [this](const Console::Args&, std::string& out) {
                         ctx_.registry.remove<Health>(ctx_.playerEntity); // a fresh start, not a level change:
                         ctx_.registry.remove<Inventory>(ctx_.playerEntity); // nothing carries over
                         enter(ctx_.level, "start");
                         out += "ok\n";
                     });
        c.addCommand("level", "level [name] [spawn]: show or change the level (overworld, test_room)",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 2) {
                             out += std::format("{} ({})\n", ctx_.level, ctx_.levelTitle);
                             return;
                         }
                         out += enter(a[1], a.size() > 2 ? a[2] : "start") ? "ok\n" : "failed (see log)\n";
                     });
        c.addCommand("spawn", "spawn <prefab> [distance=2]: create a prefab in front of the player",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 2) {
                             out += "usage: spawn <prefab> [distance]\n";
                             return;
                         }
                         const float dist = a.size() > 2 ? std::stof(a[2]) : 2.0f;
                         const glm::vec3 f = player_.camera().forward();
                         glm::vec3 at = player_.body().position + glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * dist;
                         if (ctx_.terrain) at.y = ctx_.terrain->heightAt(at.x, at.z);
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
};

} // namespace

int main(int argc, char** argv) {
    Sandbox app;
    dangine::AppConfig config;
    config.title = "DANgine Sandbox";
    return dangine::run(app, config, argc, argv);
}
