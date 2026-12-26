#pragma once
// Squadfare's game layer (docs/design/SQUADFARE.md): everything the final game plays, and nothing of
// the editor (src/editor/ adds that in debug builds; the build checks that no file here includes it).
// Today it boots the test room sf_test with the engine's player, seen through the pixel camera
// (dangine_pixelcam) from a fixed angle; the camera rig, tiles, sprites, flow fields and the match
// loop arrive in later steps.
#include "combat.h"

#include <dangine/area_cull.h>
#include <dangine/game.h>
#include <dangine/pixelcam/pixel_camera.h>

namespace squadfare {

class Squadfare final : public dangine::Game {
public:
    bool init(dangine::GameContext& ctx) override;
    void update(float dt) override;
    void render(dangine::FrameContext& frame, const dangine::Camera& camera, bool editing) override;
    std::string helpHeader() const override { return "# Squadfare\n"; }

private:
    void drawHud(dangine::Renderer& r, const glm::vec3& feet); // the screen layer: title, zoom, a marker over the player

    dangine::GameContext* ctx_ = nullptr;
    dangine::pixelcam::PixelCamera pixelCamera_;
    dangine::AreaCull cull_;
    Combat combat_; // step 14: weapons, loot, particles
    double time_ = 0.0;
    bool levelOk_ = false;
};

// The window and ImGui layout settings, for the game (studio false) or the studio.
dangine::GameRun gameRun(bool studio);

} // namespace squadfare
