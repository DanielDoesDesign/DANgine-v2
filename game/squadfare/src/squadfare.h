#pragma once
// Squadfare's game layer (docs/design/SQUADFARE.md): everything the final game plays, and nothing of
// the editor (src/editor/ adds that in debug builds; the build checks that no file here includes it).
// Today it boots the test room sf_test with Squadfare's movement on the player (movement.h); the
// pixel camera, tiles, sprites, flow fields and the match loop arrive in later steps.
#include "movement.h"

#include <dangine/area_cull.h>
#include <dangine/game.h>

namespace squadfare {

class Squadfare final : public dangine::Game {
public:
    bool init(dangine::GameContext& ctx) override;
    void update(float dt) override;
    void render(dangine::FrameContext& frame, const dangine::Camera& camera, bool editing) override;
    std::string helpHeader() const override { return "# Squadfare\n"; }

private:
    dangine::Camera playCamera() const; // the view in play (a stand-in until the camera rig)

    dangine::GameContext* ctx_ = nullptr;
    MoveRules playerRules_; // assets/data/movement.csv, row "player"
    dangine::AreaCull cull_;
    double time_ = 0.0;
    bool levelOk_ = false;
};

// The window and ImGui layout settings, for the game (studio false) or the studio.
dangine::GameRun gameRun(bool studio);

} // namespace squadfare
