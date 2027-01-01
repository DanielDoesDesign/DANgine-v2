// The engine's host for a game (game.h): owns the player and the scene state machine (the engine's
// intro, then the game's states, each on its own scene), and switches to the tool (the editor) on the
// edit key. The tool follows the current state's scene.
#include "render/pipeline_guards.h"

#include <dangine/scene_helpers.h>
#include <dangine/profiler.h>
#include <dangine/bindings.h>
#include <dangine/engine_menu.h>
#include <dangine/camera/active_camera.h>
#include <dangine/camera/view_ray.h>
#include <dangine/core_systems.h>
#include <dangine/debug_draw.h>
#include <dangine/sound.h>
#include <dangine/dangine.h>
#include <dangine/game.h>
#include <dangine/intro.h>
#include <dangine/levels.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/log.h>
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
        ctx_ = std::make_unique<GameContext>(GameContext{scenes_, player_, renderer});
        // Every scene a state makes (docs/engine/scenes.md): the renderer, the player, and `level`
        // and the like taking control back from a tool.
        scenes_.prepare = [this, &renderer](Scene& s) {
            s.renderer = &renderer;
            s.player = &player_;
            if (!startJson_.empty()) s.levelOverride = std::exchange(startJson_, std::string()); // a tool's start: its edits, not the file
            s.takeControl = [this] {
                if (tool_ && tool_->active()) tool_->toggle();
            };
        };
        setActiveSceneSource([this] { return scenes_.currentScene(); });
        const SceneSource current = [] { return activeScene(); };
        registerBindings();
        registerSceneWatches(current);
        player_.registerWatches();
        registerSceneTools(player_, current); // player_look, player_teleport, player_goto...
        registerSceneCommands(current, game_.helpHeader());
        registerSceneHelpers(); // dbg_parents, dbg_origins, ... (the engine menu's Helpers)
        registerSceneMachineCommands(scenes_);
        if (tool_) tool_->attach(*ctx_);
        if (!game_.init(*ctx_)) return false;
        addEngineIntro(scenes_, game_.firstState());
        return true;
    }

    void onShutdown() override {
        // The states leave now, before the renderer shuts down: their levels free meshes through it
        // (left to the destructor, the tile level's freed them through a dead renderer: a crash on close).
        scenes_.leaveAll();
        setActiveSceneSource({});
    }

    void onUpdate(float dt) override {
        Input& in = input();
        if (!started_) { // the first update: the intro, or the game's first state (the studio starts straight in, or waits in its shell)
            started_ = true;
            if (!(tool_ && tool_->waitsForLevel())) scenes_.go(introWanted() && !(tool_ && tool_->startsActive()) ? "intro" : game_.firstState());
        }
        if (tool_ && tool_->takeStop()) stopGame();
        if (const std::optional<GameStart> start = tool_ ? tool_->takeStart() : std::nullopt) startGame(*start);
        if (tool_ && !toolStarted_ && tool_->startsActive()) tool_->updateShell(); // before the load below draws its frames
        scenes_.apply();
        Scene* scene = scenes_.currentScene();
        // The editor works on a level only: not on a menu's scene, nor a level still being built.
        const SceneState* state = scenes_.currentState();
        Scene* editable = state && state->editable() ? scene : nullptr;
        syncTool(editable);
        if (tool_ && !toolStarted_ && editable) { // a tool starts on the first level
            toolStarted_ = true;
            tool_->start();
            if (!editing_()) in.setMouseCaptured(stateWantsMouse());
        }
        if (tool_ && toolStarted_ && editable && !engineBindingCapture()) { // not while F2 > Settings > Bindings takes a key
            if (hit(in, Act::Studio)) tool_->openStudio();
            if (hit(in, Act::Edit)) tool_->toggle();
        }
        if (tool_ && tool_->active()) {
            DANGINE_ZONE("editor update");
            tool_->update(in, dt);
        }
        const bool editing = editing_() && !tool_->playsInView(); // playing in the tool's panel: as in play
        const SceneState* top = scenes_.currentState();
        in.setFreeCursor(!editing && top && top->freeCursor()); // the tool has the plain cursor
        if (wasEditing_ != editing || lastState_ != scenes_.current()) in.setMouseCaptured(editing ? tool_->wantsMouseCapture() : stateWantsMouse());
        wasEditing_ = editing;
        lastState_ = scenes_.current();
        if (!editing || tool_->simulates()) { // the tool may let the game run under it (the Brain tab's Run, a panel's Play)
            if (scene) poseSnapshotSystem(*scene); // where movers stood, for drawing between ticks
            DANGINE_ZONE("game update");
            scenes_.update(dt);
        } else if (scene && !tool_->viewCamera()) {
            poseSnapshotSystem(*scene); // the state's camera may move (the editor pans it): drawn blended as in play
        }
    }

    void onRender(FrameContext& frame) override {
        // A loading screen covering the level it builds: no helpers nor editor marks on a half-built scene.
        Scene* scene = scenes_.drawsScene() ? scenes_.currentScene() : nullptr;
        // No world this frame (a loading screen over the level, a tab without the game's view): the pixel
        // camera keeps its size for the next frame that draws one (no one-frame jump).
        if (!scene || !viewportShown()) pixelcam::PixelCamera::skipFrame();
        if (tool_ && !toolStarted_ && tool_->startsActive()) { // the studio's shell: its tabs' own views work with no level
            DANGINE_ZONE("editor render");
            tool_->renderShell(frame.renderer);
        }
        if (scene && !viewportShown()) { // the studio on a tab with no 3D view: the world is not rendered at all
            debug::clear(); // whatever the update queued for the debug layer: no viewport to draw it in
            if (toolStarted_ && ctx_->scene()) {
                DANGINE_ZONE("editor render");
                tool_->render(frame.renderer); // its own previews
            }
            return;
        }
        const bool editing = editing_() && scene && !tool_->playsInView(); // playing in the tool's panel: the game's own view
        const std::optional<Camera> tool = editing ? tool_->viewCamera() : std::nullopt;
        SceneFrame f{frame, Camera{}, !editing ? GameView::Play : !tool ? GameView::Edit : tool_->pixelView() ? GameView::PixelTool : GameView::Tool};
        f.hud = !tool_ || !toolStarted_ || tool_->hudShown();
        if (scene) {
            f.camera = tool ? *tool : activeViewCamera(*scene);
            DANGINE_ZONE("helpers");
            drawSceneHelpers(*scene); // queued on the debug layer, drawn after the frame
            scene->drawnCamera = f.camera; // a state drawing through its own camera replaces it
        }
        {
            DANGINE_ZONE("game render");
            scenes_.render(f);
        }
        if (scene) {
            audioListenerSystem(*scene); // after the state set this frame's drawn camera
            soundEmitterSystem(*scene);
            musicPlayerSystem(*scene);
        }
        if (!scene || !ctx_->scene() || !tool_ || !toolStarted_) return; // the editor draws on levels only
        DANGINE_ZONE("editor render");
        if (editing) tool_->render(frame.renderer);
        else tool_->renderInPlay(frame.renderer);
    }

    void onImGui() override {
        if (tool_ && toolStarted_) {
            render::ImGuiListsAllowed editorUi; // the editor's ImGui (D2, and the Profiler, C3): guard 4 allows it
            tool_->imgui();
        } else if (tool_ && tool_->startsActive()) { // the studio's shell while the first level loads
            render::ImGuiListsAllowed editorUi;
            tool_->imguiShell();
        }
        if (!editing_()) {
            game_.imgui();
            scenes_.imgui();
        }
    }

    bool onEscape() override {
        if (tool_ && toolStarted_ && tool_->onEscape()) return true;
        return !editing_() && scenes_.onEscape();
    }
    bool wantsMouseCapture() const override { return editing_() ? tool_->wantsMouseCapture() : stateWantsMouse(); }
    ScreenRect sceneArea() const override { return shellOrStarted() ? tool_->sceneArea() : ScreenRect{}; }
    bool showsFrame() const override { return shellOrStarted() && tool_->showsFrame(); }
    bool viewportShown() const override { return !tool_ || !toolStarted_ || tool_->viewportShown(); }
    float idleWaitSeconds() const override { return tool_ && toolStarted_ ? tool_->idleWaitSeconds() : 0.0f; }
    bool devOverlayKey() const override { return !tool_ || tool_->devOverlayKey(); }
    std::string perfContext() const override { return game_.perfContext(); }
    bool perfCounts() const override { return !editing_(); }

private:
    bool editing_() const { return tool_ && toolStarted_ && tool_->active(); }
    // The tool's frame counts: started, or its shell up before the first level (startsActive).
    bool shellOrStarted() const { return tool_ && (toolStarted_ || tool_->startsActive()); }
    bool stateWantsMouse() const {
        const SceneState* top = scenes_.currentState();
        return top && top->wantsMouseCapture();
    }
    // The tool's level start: a running game stops first, then the game's state for the level.
    void startGame(const GameStart& start) {
        if (!scenes_.current().empty()) stopGame();
        startJson_ = start.json;
        const std::string state = game_.prepareLevel(start);
        if (state.empty() || !scenes_.go(state)) {
            startJson_.clear();
            log::warn("host: the game cannot start level '{}'", start.level);
        }
    }
    // The game goes entirely (every state leaves, its scene freed); the tool is back to its shell.
    void stopGame() {
        syncTool(nullptr);
        scenes_.leaveAll();
        toolStarted_ = false;
        lastState_.clear();
        input().setMouseCaptured(false);
        if (tool_) tool_->stopped();
    }
    // The tool follows the current state's scene.
    void syncTool(Scene* scene) {
        if (!tool_ || scene == toolScene_) return;
        toolScene_ = scene;
        tool_->setScene(scene);
    }

    Game& game_;
    GameTool* tool_;
    Player player_; // before the machine: the states' scenes point at it
    std::unique_ptr<GameContext> ctx_;
    SceneMachine scenes_;
    Scene* toolScene_ = nullptr;
    std::string lastState_;
    bool started_ = false;
    bool toolStarted_ = false;
    std::string startJson_; // GameStart::json, for the next scene a state makes
    bool wasEditing_ = false;
};

} // namespace

int runGame(Game& game, const GameRun& run, int argc, char** argv) {
    GameHost host(game, run.tool);
    return dangine::run(host, run.app, argc, argv);
}

} // namespace dangine
