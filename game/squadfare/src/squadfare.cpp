#include "squadfare.h"

#include <dangine/area_stream.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/levels.h>
#include <dangine/log.h>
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
    // Movement (docs/squadfare/movement.md): the player is a Body under Squadfare's rules, not the
    // engine Player's first-person walk. The engine Player stays put; the lead joins this to the
    // Player body of step 7.
    std::string error;
    if (!loadMoveRules("player", playerRules_, error)) log::warn("{}", error);
    registerMovement(scene);
    scene.levelHooks.playerArrived = [this](Scene& s) {
        addMover(s, s.playerEntity, playerRules_);
        if (s.renderer) { // a stand-in figure the size of the capsule, until the sprites (step 10)
            SpriteVisual v;
            v.texture = s.assets.texture(*s.renderer, "assets/textures/blockout.png");
            v.size = {playerRules_.radius * 2.0f, playerRules_.height};
            s.registry.add<SpriteVisual>(s.playerEntity, v);
        }
    };
    levelOk_ = loadLevel(scene, "sf_test");
    return true;
}

void Squadfare::update(float dt) {
    if (!levelOk_) return;
    time_ += dt;
    Scene& scene = ctx_->scene;
    playerIntentSystem(scene, input(), playCamera().yaw);
    movementSystem(scene, dt);
    staminaSystem(scene, dt);
    bodySystem(scene, dt);
}

void Squadfare::render(FrameContext& frame, const Camera& camera, bool editing) {
    Renderer& r = frame.renderer;
    r.clear({ctx_->scene.world.view.clearColor, 1.0f});
    if (!levelOk_) return;
    drawLevel(ctx_->scene, r, editing ? camera : playCamera(), time_, cull_, editing);
}

Camera Squadfare::playCamera() const {
    // A stand-in until the pixel camera and the camera rig (steps 6, 7): a high orthographic view
    // from the south following the player, blended between ticks like the body is drawn.
    Camera c;
    c.ortho = true;
    c.orthoHeight = 6.0f;
    c.yaw = 0.0f; // looking north (-z): W walks up the screen
    c.pitch = glm::radians(-60.0f);
    c.nearPlane = 0.1f;
    c.farPlane = 100.0f;
    const Registry& reg = ctx_->scene.registry;
    const Entity e = ctx_->scene.playerEntity;
    const Transform* t = reg.get<Transform>(e);
    const glm::vec3 at = t ? shownTransform(reg, e, *t).position : glm::vec3(0.0f);
    c.position = at + glm::vec3(0.0f, 0.2f, 0.0f) - c.forward() * 30.0f;
    return c;
}

GameRun gameRun(bool studio) {
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    run.app.imguiLayoutFile = studio ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return run;
}

} // namespace squadfare
