#include "squadfare.h"

#include <dangine/area_stream.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/levels.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/sprites8/sprites8.h>

#include <cmath>
#include <string_view>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
// --- Step 10: the player's sprite (dangine_sprites8) and blob shadow. ---------------------------------
// The Male adventurer when the dev-only sheets are packed (tools/sprites/pack_sprites.py), else the
// committed placeholder. Facing follows movement (as the source's SpriteManager); the camera yaw comes
// in as a parameter (the camera rig's direction later: sprites8::cameraYawFromDir).
void playerSprite(Scene& scene, float dt, float cameraYaw) {
    Registry& reg = scene.registry;
    const Entity e = scene.playerEntity;
    if (!reg.has<Transform>(e) || !scene.renderer) return;
    if (!reg.has<sprites8::Sprite8>(e)) {
        const sprites8::Sheet* sheet = sprites8::loadFirstSheet(
            *scene.renderer, {"assets_dev/sprites/male_adventurer.json", "assets/sprites/test/placeholder.json"});
        if (!sheet) return;
        reg.add<sprites8::Sprite8>(e, {.sheet = sheet, .facingYaw = 3.14159265f}); // facing south, at the camera
        reg.add<SpriteVisual>(e, {.facing = SpriteFacing::Camera, .depthOffset = 0.3f});
        reg.add<BlobShadow>(e, {.radius = 0.12f});
    }
    sprites8::Sprite8& s = *reg.get<sprites8::Sprite8>(e);
    if (scene.player) {
        const glm::vec3 v = scene.player->body().velocity;
        const float speed = std::sqrt(v.x * v.x + v.z * v.z);
        if (speed > 0.2f) s.facingYaw = std::atan2(-v.x, -v.z);
        if (s.action == "idle" || s.action == "walk") s.action = speed > 0.2f ? "walk" : "idle";
    }
    flashSystem(scene, dt);
    sprites8::sprites8System(scene, dt, cameraYaw);
}
} // namespace

bool Squadfare::init(GameContext& ctx) {
    ctx_ = &ctx;
    Scene& scene = ctx.scene;
    scene.prefabs.names = []() -> const std::vector<std::string_view>& {
        static const std::vector<std::string_view> none;
        return none; // Squadfare's prefabs arrive with its content
    };
    scene.prefabs.spawn = [](std::string_view, const glm::vec3&, float) { return kNoEntity; };
    registerAreaStream([] { return true; }); // small levels: every area at once
    sprites8::registerSprites8(scene);
    levelOk_ = loadLevel(scene, "sf_test");
    return true;
}

void Squadfare::update(float dt) {
    if (!levelOk_) return;
    time_ += dt;
    ctx_->player.update(dt, input()); // the engine's first-person controller until the pixel camera
    playerSyncSystem(ctx_->scene);
    playerSprite(ctx_->scene, dt, ctx_->player.camera().yaw); // step 10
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
