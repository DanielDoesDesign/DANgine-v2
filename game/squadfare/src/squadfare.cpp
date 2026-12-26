#include "squadfare.h"

#include <dangine/area_stream.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/levels.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/sprites8/sprites8.h>

#include <cmath>
#include <format>
#include <string_view>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
// The fixed view until the camera rig (step 7): looking north-west, 30 degrees down.
constexpr float kViewYaw = glm::radians(45.0f);
constexpr float kViewPitch = glm::radians(-30.0f);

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
    pixelCamera_.attach(ctx.renderer);
    Scene& scene = ctx.scene;
    scene.prefabs.names = []() -> const std::vector<std::string_view>& {
        static const std::vector<std::string_view> none;
        return none; // Squadfare's prefabs arrive with its content
    };
    scene.prefabs.spawn = [](std::string_view, const glm::vec3&, float) { return kNoEntity; };
    registerAreaStream([] { return true; }); // small levels: every area at once
    sprites8::registerSprites8(scene);
    combat_.init(scene); // step 14
    levelOk_ = loadLevel(scene, "sf_test");
    return true;
}

void Squadfare::update(float dt) {
    if (!levelOk_) return;
    time_ += dt;
    ctx_->player.update(dt, input()); // the engine's first-person body; the view is the pixel camera's
    playerSyncSystem(ctx_->scene);
    if (const float wheel = input().mouseWheel(); wheel != 0.0f) pixelCamera_.zoomBy(-0.5f * wheel); // away: zoom in
    pixelCamera_.update(dt);
    combat_.update(ctx_->scene, dt); // step 14: projectiles, explosions, loot, particles
    playerSprite(ctx_->scene, dt, ctx_->player.camera().yaw); // step 10; the camera rig's yaw after step 7 (the view is the pixel camera's fixed yaw until then)
}

void Squadfare::render(FrameContext& frame, const Camera& camera, bool editing) {
    Renderer& r = frame.renderer;
    r.clear({ctx_->scene.world.view.clearColor, 1.0f});
    if (!levelOk_) return;
    if (editing) { // the editor's camera, as the engine sizes the frame
        drawLevel(ctx_->scene, r, camera, time_, cull_, editing);
        combat_.draw(r, frame.alpha);
        return;
    }
    const glm::vec3 feet = camera.position - glm::vec3(0.0f, ctx_->player.settings().eyeHeight, 0.0f); // blended between ticks
    const Camera view = pixelCamera_.view(feet, kViewYaw, kViewPitch);
    drawLevel(ctx_->scene, r, view, time_, cull_, false);
    combat_.draw(r, frame.alpha);
    drawHud(r, feet);
}

void Squadfare::drawHud(Renderer& r, const glm::vec3& feet) {
    pixelCamera_.beginScreenUI();
    const glm::vec2 canvas = pixelCamera_.screenCanvas();
    const glm::vec4 white(1.0f), grey(0.75f, 0.75f, 0.8f, 1.0f), marker(1.0f, 0.85f, 0.2f, 1.0f);
    r.drawText(6.0f, 6.0f, "SQUADFARE", white);
    const glm::ivec2 size = pixelCamera_.internalSize();
    r.drawText(6.0f, canvas.y - 14.0f, std::format("zoom {:+.2f}  {}x{}", pixelCamera_.zoom(), size.x, size.y), grey);
    glm::vec2 p; // a world-anchored marker: follows the unsnapped camera, so it glides with the player
    if (pixelCamera_.toScreen(feet + glm::vec3(0.0f, 0.5f, 0.0f), p)) {
        r.drawRect(p.x - 1.0f, p.y - 1.0f, 3.0f, 3.0f, marker);
        r.drawText(p.x - textWidth("you") * 0.5f, p.y - 12.0f, "you", marker);
    }
    combat_.drawNumbers(pixelCamera_, r);
    pixelCamera_.endScreenUI();
}

GameRun gameRun(bool studio) {
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    run.app.imguiLayoutFile = studio ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return run;
}

} // namespace squadfare
