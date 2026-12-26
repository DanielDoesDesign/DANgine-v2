#pragma once
// Squadfare's game layer (docs/design/SQUADFARE.md): everything the final game plays, and nothing of
// the editor (src/editor/ adds that in debug builds; the build checks that no file here includes it).
// Today it boots the test room sf_test with the engine's player under the camera rig (Q/E turn,
// Up/Down pitch, the mouse a free cursor); the pixel camera, tiles, sprites, flow fields and the
// match loop arrive in later steps.
#include <dangine/area_cull.h>
#include <dangine/camera_rig.h>
#include <dangine/game.h>

#include <glm/vec3.hpp>
#include <optional>

namespace squadfare {

class Squadfare final : public dangine::Game {
public:
    bool init(dangine::GameContext& ctx) override;
    void update(float dt) override;
    void render(dangine::FrameContext& frame, const dangine::Camera& camera, bool editing) override;
    std::string helpHeader() const override { return "# Squadfare\n"; }
    bool wantsMouseCapture() const override { return false; } // aimed with the free cursor
    bool freeCursor() const override { return true; }

private:
    void updateView(float dt); // the camera rig and the player's body under it

    dangine::GameContext* ctx_ = nullptr;
    dangine::AreaCull cull_;
    dangine::CameraRig rig_;                // the view: follows the player, 8 directions
    std::optional<glm::vec3> cursorPoint_;  // where the free cursor points in the world (this tick)
    double time_ = 0.0;
    bool levelOk_ = false;
};

// The window and ImGui layout settings, for the game (studio false) or the studio.
dangine::GameRun gameRun(bool studio);

} // namespace squadfare
