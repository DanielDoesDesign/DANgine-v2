#include "squadfare.h"
#include "mobs.h"

#include <dangine/area_stream.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/levels.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/sleep.h>

#include <chrono>
#include <string_view>
#include <vector>

namespace squadfare {

using namespace dangine;

bool Squadfare::init(GameContext& ctx) {
    ctx_ = &ctx;
    Scene& scene = ctx.scene;
    scene.prefabs.names = []() -> const std::vector<std::string_view>& {
        static const std::vector<std::string_view> none;
        return none; // Squadfare's prefabs arrive with its content
    };
    scene.prefabs.spawn = [](std::string_view, const glm::vec3&, float) { return kNoEntity; };
    registerAreaStream([] { return true; }); // small levels: every area at once
    registerOccupancy(scene, occ_); // before the first load: it resets the grid on every load
    registerMobs(scene, occ_);
    wakeRadius_ = cvars().add("sf_wake_radius", "60", "metres from the player beyond which mobs sleep (sleep.h)");
    watch("sf_tick_ms", [this] { return tickMs_; }, "Squadfare's update time last tick (ms)");
    levelOk_ = loadLevel(scene, "sf_test");
    return true;
}

void Squadfare::update(float dt) {
    if (!levelOk_) return;
    const auto t0 = std::chrono::steady_clock::now();
    time_ += dt;
    ctx_->player.update(dt, input()); // the engine's first-person controller until the pixel camera
    playerSyncSystem(ctx_->scene);
    sleepSystem(ctx_->scene, wakeRadius_->asFloat());
    wanderSystem(ctx_->scene, dt);
    probedBodySystem(ctx_->scene, occ_, dt);
    tickMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void Squadfare::render(FrameContext& frame, const Camera& camera, bool editing) {
    Renderer& r = frame.renderer;
    r.clear({ctx_->scene.world.view.clearColor, 1.0f});
    if (!levelOk_) return;
    drawLevel(ctx_->scene, r, camera, time_, cull_, editing);
    drawOccupancy(occ_); // occ_draw 1
}

GameRun gameRun(bool studio) {
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    run.app.imguiLayoutFile = studio ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return run;
}

} // namespace squadfare
