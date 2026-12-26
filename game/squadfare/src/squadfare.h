#pragma once
// Squadfare's game layer (docs/design/SQUADFARE.md): everything the final game plays, and nothing of
// the editor (src/editor/ adds that in debug builds; the build checks that no file here includes it).
// Today it boots the test room sf_test with the engine's player; the pixel camera, tiles, sprites,
// flow fields and the match loop arrive in later steps.
#include <dangine/area_cull.h>
#include <dangine/cvar.h>
#include <dangine/game.h>
#include <dangine/occupancy/occupancy.h>

namespace squadfare {

class Squadfare final : public dangine::Game {
public:
    bool init(dangine::GameContext& ctx) override;
    void update(float dt) override;
    void render(dangine::FrameContext& frame, const dangine::Camera& camera, bool editing) override;
    std::string helpHeader() const override { return "# Squadfare\n"; }

private:
    dangine::GameContext* ctx_ = nullptr;
    dangine::AreaCull cull_;
    double time_ = 0.0;
    bool levelOk_ = false;
    dangine::Occupancy occ_; // many movers (dangine_occupancy): the grid and the probed bodies' ground
    double tickMs_ = 0.0;    // update's time last tick (watch sf_tick_ms)
    dangine::CVar* wakeRadius_ = nullptr; // sf_wake_radius
};

// The window and ImGui layout settings, for the game (studio false) or the studio.
dangine::GameRun gameRun(bool studio);

} // namespace squadfare
