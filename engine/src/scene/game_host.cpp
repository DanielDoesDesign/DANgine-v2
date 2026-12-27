// The engine's host for a game (game.h): owns the scene and the player, runs the game layer, and
// switches to the tool (the editor) on the edit key.
#include <dangine/scene_helpers.h>
#include <dangine/profiler.h>
#include <dangine/bindings.h>
#include <dangine/camera/active_camera.h>
#include <dangine/camera/view_ray.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/game.h>
#include <dangine/intro.h>
#include <dangine/levels.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/scene_commands.h>
#include <dangine/scene_machine.h>
#include <dangine/scene_tools.h>

#include <memory>

namespace dangine {
namespace {

class GameHost final : public App {
public:
    GameHost(Game& game, GameTool* tool) : game_(game), tool_(tool) {}

    bool onInit(Renderer& renderer) override {
        scene_.renderer = &renderer;
        scene_.player = &player_;
        ctx_ = std::make_unique<GameContext>(GameContext{scene_, player_, renderer});
        registerBindings();
        registerSceneWatches(scene_);
        player_.registerWatches();
        registerSceneTools(player_, scene_); // player_look, player_teleport, player_goto...
        registerSceneCommands(scene_, game_.helpHeader());
        registerSceneHelpers(); // dbg_parents, dbg_origins, ... (the engine menu's Helpers)
        scene_.takeControl = [this] { // `level` and the like while a tool is active: back to the game
            if (tool_ && tool_->active()) tool_->toggle();
        };
        if (tool_) tool_->attach(*ctx_);
        // The scene state machine (SCENE_STACK.md step 2): the engine's intro, then "game", which for
        // now is the game as it ran before, on the host's scene (the states move to the game in step 4).
        scenes_.prepare = [&renderer](Scene& s) { s.renderer = &renderer; };
        addEngineIntro(scenes_, "game");
        scenes_.add({.name = "game", .ownsScene = false, .make = [] { return std::make_unique<SceneState>(); }});
        registerSceneMachineCommands(scenes_);
        return game_.init(*ctx_);
    }

    void onUpdate(float dt) override {
        Input& in = input();
        if (!started_) { // the first update: a tool that starts in charge (the studio) takes over; else the game has the mouse
            started_ = true;
            if (tool_) tool_->start();
            scenes_.go(introWanted() && !editing_() ? "intro" : "game"); // the studio starts straight in
            if (!editing_()) in.setMouseCaptured(game_.wantsMouseCapture());
        }
        scenes_.apply();
        if (scenes_.current() == "intro") { // the game waits behind it
            scenes_.update(dt);
            return;
        }
        if (tool_ && hit(in, Act::Studio)) tool_->openStudio();
        if (tool_ && hit(in, Act::Edit)) tool_->toggle();
        if (tool_ && tool_->active()) {
            DANGINE_ZONE("editor update");
            tool_->update(in, dt);
        }
        const bool editing = editing_();
        in.setFreeCursor(!editing && game_.freeCursor()); // the tool has the plain cursor
        if (wasEditing_ && !editing) in.setMouseCaptured(game_.wantsMouseCapture()); // the game has the mouse again
        wasEditing_ = editing;
        if (!editing) {
            poseSnapshotSystem(scene_); // where movers stood, for drawing between ticks
            DANGINE_ZONE("game update");
            game_.update(dt);
        } else if (!tool_->viewCamera()) {
            poseSnapshotSystem(scene_); // the game's camera may move (the editor pans it): drawn blended as in play
        }
    }

    void onRender(FrameContext& frame) override {
        if (scenes_.current() == "intro") return scenes_.render(frame);
        const bool editing = editing_();
        const std::optional<Camera> tool = editing ? tool_->viewCamera() : std::nullopt;
        const Camera camera = tool ? *tool : activeViewCamera(scene_);
        {
            DANGINE_ZONE("helpers");
            drawSceneHelpers(scene_); // queued on the debug layer, drawn after the game's frame
        }
        scene_.drawnCamera = camera; // a game drawing through its own camera replaces it
        {
            DANGINE_ZONE("game render");
            game_.render(frame, camera, !editing ? GameView::Play : !tool ? GameView::Edit : tool_->pixelView() ? GameView::PixelTool : GameView::Tool);
        }
        DANGINE_ZONE("editor render");
        if (editing) tool_->render(frame.renderer);
        else if (tool_) tool_->renderInPlay(frame.renderer);
    }

    void onImGui() override {
        if (tool_) tool_->imgui();
        if (!editing_()) game_.imgui();
    }

    bool onEscape() override {
        if (tool_ && tool_->onEscape()) return true;
        return !editing_() && game_.onEscape();
    }
    bool wantsMouseCapture() const override { return editing_() ? tool_->wantsMouseCapture() : game_.wantsMouseCapture(); }
    ScreenRect sceneArea() const override { return tool_ ? tool_->sceneArea() : ScreenRect{}; }
    bool showsFrame() const override { return tool_ && tool_->showsFrame(); }
    float idleWaitSeconds() const override { return tool_ ? tool_->idleWaitSeconds() : 0.0f; }
    bool devOverlayKey() const override { return !tool_ || tool_->devOverlayKey(); }
    std::string perfContext() const override { return game_.perfContext(); }
    bool perfCounts() const override { return !editing_(); }

private:
    bool editing_() const { return tool_ && tool_->active(); }

    Game& game_;
    GameTool* tool_;
    Player player_; // before the scene, as every host: the scene goes first
    Scene scene_;
    std::unique_ptr<GameContext> ctx_;
    SceneMachine scenes_; // after the scene: its states go first
    bool started_ = false;
    bool wasEditing_ = false;
};

} // namespace

int runGame(Game& game, const GameRun& run, int argc, char** argv) {
    GameHost host(game, run.tool);
    return dangine::run(host, run.app, argc, argv);
}

} // namespace dangine
