#pragma once
// The loading state (docs/engine/scenes.md; DANgine v1's LoadingState): entered over a new level
// state, it builds the level into that state's scene behind a progress bar, then hands back to it.
// It covers the screen (the half-built level is not drawn) and takes no input. The bar is the level
// load itself (loadLevel on the main thread), reporting its phases through Scene::loadProgress; each
// report redraws the screen (presentNow), so the bar moves while it builds.
#include <dangine/scene_machine.h>

#include <string>
#include <utility>
#include <vector>

namespace squadfare {

// What the level state asks the loading state to build, and how it went (game-wide: Squadfare owns it).
struct LevelLoad {
    std::string level;     // the level to load (assets/maps/<level>.SFlevel)
    bool direct = false;   // the next level state loads it itself, no loading state (Squadfare::prepareLevel); once
    std::vector<std::pair<std::string, std::string>> settings; // cvars set once the level is in, after its own (prepareLevel); once
    bool finished = false; // set when the load ran; the level state takes `ok` and clears it
    bool restart = false;  // the pause menu's LOAD: the level state, resumed, starts a new one (sf_start_level)
    bool ok = false;
    // For the watches (sf_load_*):
    bool running = false; // the loading state is up
    float real = 0.0f;    // the load's progress, 0..1
    int presents = 0;     // frames drawn during the last real load
    double realMs = 0.0;  // how long it took
};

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
    dangine::SceneMachine& machine_;
    LevelLoad& load_;
    std::string phase_ = "waiting"; // what the bar's label says
    bool built_ = false;
};

} // namespace squadfare
