#pragma once
// The loading state (docs/engine/scenes.md; DANgine v1's LoadingState): entered over a new level
// state, it builds the level into that state's scene behind a progress bar, then hands back to it.
// It covers the screen (the half-built level is not drawn) and takes no input.
//
// Two kinds of progress, picked with `sf_loading` (to try each):
// - fake: the SFML book's ParallelTask, a thread that only stalls for sf_loading_fake_s seconds,
//   its completion read under a mutex;
// - real: the level load itself (loadLevel on the main thread), reporting its phases through
//   Scene::loadProgress; each report redraws the screen (presentNow), so the bar moves while it builds.
// "both" fills the first half of the bar with the fake, the second with the real load.
#include <dangine/parallel_task.h>
#include <dangine/scene_machine.h>

#include <string>

namespace squadfare {

// What the level state asks the loading state to build, and how it went (game-wide: Squadfare owns it).
struct LevelLoad {
    std::string level;     // the level to load (assets/maps/<level>.SFlevel)
    bool finished = false; // set when the load ran; the level state takes `ok` and clears it
    bool restart = false;  // the pause menu's LOAD: the level state, resumed, starts a new one (sf_start_level)
    bool ok = false;
    // For the watches (sf_load_*):
    bool running = false; // the loading state is up
    float fake = 0.0f;    // the fake task's completion, 0..1
    float real = 0.0f;    // the real load's, 0..1
    int presents = 0;     // frames drawn during the last real load
    double realMs = 0.0;  // how long it took
};

// sf_loading's choice for this run: what the loading screen shows.
struct LoadingMode {
    bool fake = true, real = true;
};
LoadingMode loadingMode();
// "off": no loading state at all, the level state loads at once.
bool loadingScreenWanted();

class LoadingState final : public dangine::SceneState {
public:
    LoadingState(dangine::SceneMachine& machine, LevelLoad& load) : machine_(machine), load_(load) {}
    void enter(dangine::Scene& scene) override;
    void exit(dangine::Scene& scene) override;
    void update(dangine::Scene& scene, float dt) override;
    void render(dangine::Scene& scene, dangine::SceneFrame& f) override;
    bool onEscape(dangine::Scene&) override { return true; } // no way out of a load
    bool drawsBelow() const override { return false; }       // covers the half-built level
    bool editable() const override { return false; }         // not while it builds

private:
    float bar() const; // the whole bar, 0..1

    dangine::SceneMachine& machine_;
    LevelLoad& load_;
    LoadingMode mode_;
    dangine::ParallelTask fake_;
    std::string phase_ = "waiting"; // what the bar's label says
    bool built_ = false;
};

} // namespace squadfare
