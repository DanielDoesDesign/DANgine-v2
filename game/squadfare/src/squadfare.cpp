#include "squadfare.h"

#include <dangine/area_stream.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/levels.h>
#include <dangine/player.h>
#include <dangine/scene.h>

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

    // The view (ThirdPersonCamera.gd): an ortho rig over the player, 30 degrees down, facing north-west.
    rig_.orthoHeight = 10.129f; // the source camera's size; the pixel camera's zoom takes over (step 6)
    rig_.followRate = 2.0f;     // follow_speed
    rig_.setDirection(7, true);
    rig_.registerWatches();
    scene.cameraRig = &rig_;
    watch("cur_on", [this] { return cursorPoint_ ? 1.0 : 0.0; }, "1 when the free cursor points at the world");
    watch("cur_x", [this] { return cursorPoint_ ? cursorPoint_->x : 0.0f; }, "the world point under the free cursor, x");
    watch("cur_y", [this] { return cursorPoint_ ? cursorPoint_->y : 0.0f; }, "the world point under the free cursor, y");
    watch("cur_z", [this] { return cursorPoint_ ? cursorPoint_->z : 0.0f; }, "the world point under the free cursor, z");

    levelOk_ = loadLevel(scene, "sf_test");
    rig_.setTarget(ctx.player.body().position, true);
    return true;
}

void Squadfare::updateView(float dt) {
    Input& in = input();
    if (in.pressed(Key::Q)) rig_.turn(-1); // counter-clockwise
    if (in.pressed(Key::E)) rig_.turn(+1); // clockwise
    constexpr float kPitchSpeed = 1.0f;    // rad/s (keyboard_rotation_speed at the camera's zoom)
    if (in.down(Key::Up)) rig_.addPitch(-kPitchSpeed * dt);  // steeper
    if (in.down(Key::Down)) rig_.addPitch(kPitchSpeed * dt); // flatter
    // WASD walks relative to the way the camera faces (the direction it turns to: steady mid-turn).
    ctx_->player.updateBody(dt, in, yawOfDirection(rig_.heading()));
    rig_.setTarget(ctx_->player.body().position);
    rig_.update(dt);
    cursorPoint_.reset();
    if (const auto ray = cursorRay(rig_.camera(), ctx_->renderer)) {
        cursorPoint_ = groundPoint(*ray, ctx_->player.body().position.y); // the floor the player stands on
    }
}

void Squadfare::update(float dt) {
    if (!levelOk_) return;
    time_ += dt;
    updateView(dt);
    playerSyncSystem(ctx_->scene);
}

void Squadfare::render(FrameContext& frame, const Camera& camera, bool editing) {
    Renderer& r = frame.renderer;
    r.clear({ctx_->scene.world.view.clearColor, 1.0f});
    if (!levelOk_) return;
    drawLevel(ctx_->scene, r, camera, time_, cull_, editing);
}

GameRun gameRun(bool studio) {
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    run.app.imguiLayoutFile = studio ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return run;
}

} // namespace squadfare
