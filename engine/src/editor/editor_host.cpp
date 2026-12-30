// The level editor as the engine's tool over a running game (editor_host.h).
#include <dangine/editor/editor_host.h>
#include <dangine/editor/frames.h>
#include <dangine/editor/audio_player.h>
#include <dangine/editor/brain_view.h>
#include <dangine/ai/brain_trace.h>

#include <dangine/bindings.h>
#include <dangine/camera/active_camera.h>
#include <dangine/camera/camera_lens.h>
#include <dangine/scene_node.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/engine_menu.h>
#include <dangine/editor/data_tables_window.h>
#include <dangine/editor/editor_commands.h>
#include <dangine/editor/editor_tools.h>
#include <dangine/editor/thumbnails.h>
#include <dangine/levels.h>
#include <dangine/log.h>
#include <dangine/player.h>
#include <dangine/profiler.h>
#include <dangine/render/dev_stages.h>

#include <dangine/editor/editor_look.h>
#include <dangine/editor/profiler_window.h>

#include <imgui.h>

#include <cmath>
#include <memory>
#include <optional>
#include <utility>

namespace dangine {
namespace {

class EditorAttachment final : public GameTool {
public:
    EditorAttachment(EditorLayer layer, EditorStart start) : layer_(std::move(layer)), studio_(start == EditorStart::Studio) {}

    void attach(GameContext& ctx) override {
        ctx_ = &ctx;
        editor_ = std::make_unique<Editor>(ctx.scene(), layer_.hooks); // rebound by setScene
        editor_->setModules(layer_.modules);
        editor_->setQuickEdit(layer_.quickEdit);
        editor_->setStudioPanels(layer_.studioPanels);
        editor_->setViewHomes(EditorViewMode::Game, layer_.studioView);
        if (layer_.modules & edmod::Thumbnails) { // the Place palette's pictures
            thumbs_ = std::make_unique<Thumbnails>();
            editor_->setThumbnails(thumbs_.get());
        }
        registerEditorSettings(); // the ed_* cvars
        registerProfilerWindow(); // prof_window (before the command line's game cvars: +prof_window 1)
        cvars().set("ed_pixel_view", layer_.pixelView ? "1" : "0"); // the game's default (the saved settings may change it)
        if (layer_.addSettings) layer_.addSettings();
        registerEditorCommands(*editor_);
        registerEditorTools(*editor_); // ed_tools, ed_tool_<id>, ed_action_<id>
        watch("ed_shell_frames", [this] { return static_cast<double>(shellFrames_); }, "editor: frames the studio's shell drew while its first level loaded");
        scripted_ = cvars().find("script_active") && cvars().find("script_active")->asBool();
        if (studio_) cvars().set("dev_overlay", "0"); // off at start (the studio's saved settings may turn it on)
        if (!scripted_) loadEditorSettings(!studio_); // the studio: all its settings; in game: the ed_* keys
        if (studio_) {
            cvars().set("r_fullscreen", "0"); // a maximized window, not the game's fullscreen
            holdEngineSetting("r_fullscreen"); // and the game's saved fullscreen stays as it was
        }
        loadEditorLook(); // the UI text profile (Settings > Look), the studio and Quick Edit alike
    }

    // The studio executable is the game flagged to start in the studio; from there both run alike.
    void start() override {
        editor_->setShell(false); // the level is here: the studio proper
        if (!scripted_ && !quickLoaded_) editor_->loadQuickEdit(); // the game's view controls exist now (Game::init)
        if (!dataTablesRegistered()) registerDataTablesCommands(); // the engine's table store: every assets/data/*.csv (the standard)
        if (studio_) enterStudio();
        showSim();
    }

    // The studio executable before its level: the shell (its bars and panels), the loading screen in the 3D view.
    void updateShell() override { applyPendingEditorLook(); }
    void imguiShell() override {
        if (!editor_->shell()) {
            if (!scripted_) editor_->loadQuickEdit(), quickLoaded_ = true; // the last tab and the panels shown
            editor_->setShell(true, &ctx_->renderer);
        }
        ++shellFrames_;
        const LookScope look(editorLook());
        DANGINE_ZONE(render::stage::kEditorUi); // D2
        editor_->imgui();
    }

    bool active() const override { return editor_ && editor_->active(); }
    bool simulates() override { return editor_ && editor_->active() && editor_->brainSimulates(); }
    bool startsActive() const override { return studio_; }

    // The current state's scene changed: the editor follows it (editing ends when it goes away).
    void setScene(Scene* scene) override {
        if (!scene && editor_->active()) editor_->end();
        editor_->setScene(scene);
    }

    // F4: in the studio, resume the paused game or launch the level; in the game, the quick edit mode
    // (the game paused) in and out.
    void toggle() override {
        if (studio_) {
            if (paused_) resumeGame();
            else play();
        } else if (editor_->active()) {
            endQuickEdit();
        } else {
            resume_ = here();
            editor_->setStudio(false);
            begin();
            input().setMouseCaptured(false); // the cursor, for Quick Edit's bar and the game's windows
        }
        showSim();
    }

    // F10: the studio opens over the game, paused (ed_studio_return 0: F4 resumes it), or stopped:
    // back to the studio it came from (its document and camera), or the first time as if launched
    // (the level from its file).
    void openStudio() override {
        if (studio_) return;
        if (editor_->active()) endQuickEdit();
        const CVar* ret = cvars().find("ed_studio_return");
        if (!ret || ret->asInt() == 0) {
            paused_ = true;
            gameSpot_ = here();
            if (studioLevel_.empty()) studioLevel_ = ctx_->scene()->world.name;
            enterStudio();
            if (studioCamera_) editor_->restore();
            return showSim();
        }
        paused_ = false;
        if (studioLevel_.empty()) {
            Scene& scene = *ctx_->scene();
            scene.levelOverride.clear(); // the file, not the live edits
            if (!enterLevel(scene, scene.world.name, "start")) log::warn("studio: level {} did not load from its file", scene.world.name);
            cvars().set("r_fullscreen", "0");
            if (!scripted_) loadEditorSettings(false); // all the studio's settings
            enterStudio();
            return showSim();
        }
        backToStudio();
        showSim();
    }

    void update(Input& in, float dt) override {
        applyPendingEditorLook(); // before this frame's ImGui
        if (editor_->studio()) editor_->applyPendingWorkspace(); // a workspace switch, between frames
        const bool keys = editor_->cameraKeys() && !held(in, Act::Nudge); // nudging moves the selection, not the camera
        if (!editor_->ownsCamera()) {
            // Quick Edit without the editor's camera: the view is the game's, nothing moves it here
        } else if (!walking()) {
            editor_->updateView(in, dt, keys); // the viewport's own camera (editor_view.h)
        } else { // on foot: the player's own view
            Player& player = ctx_->player;
            player.setMoveKeys(keys);
            // A gizmo handle held at the crosshair (or grabbed this frame): the mouse drags it instead.
            player.setMouseLook(!editor_->holdsCamera() && !(editor_->aimsAtHandle() && in.pressed(Key::MouseLeft)));
            player.update(dt, in);
            player.setMoveKeys(true);
            player.setMouseLook(true);
        }
        editor_->update(in, dt);
        if (editor_->takePlay()) toggle(); // Play from the menu: as F4 (also sets the sim state)
        if (const std::string level = editor_->takeOpenLevel(); !level.empty() && enterLevel(*ctx_->scene(), level, "start")) {
            editor_->end();
            begin();
        }
        editor_->takeFullWindow(); // the sandbox's full-window edit mode: not offered here yet
    }

    void render(Renderer& r) override {
        if (thumbs_) thumbs_->update(*ctx_->scene(), r); // the Place palette (a few per frame, then nothing)
        editor_->draw(r);                // after the thumbnails: it sets the frame's camera back
    }

    void renderInPlay(Renderer& r) override { // the views Quick Edit left on
        if (layer_.hooks.overlay) layer_.hooks.overlay(*ctx_->scene(), r);
    }

    void imgui() override {
        editor_->applyPendingViewValues(); // saved view controls whose cvar came with the level
        std::optional<LookScope> look;
        {
            DANGINE_ZONE("editor look");
            look.emplace(editorLook()); // the editor's own look (editor_look.h), not the engine's
        }
        if (!(editor_->active() && editor_->studio())) { // Quick Edit and play: panels dock to the window's edges too
            // Its own id (not the studio's dockspace); the middle stays the scene: clicks pass, nothing docks over it.
            ImGui::DockSpaceOverViewport(ImGui::GetID("quick_dock"), ImGui::GetMainViewport(),
                                         ImGuiDockNodeFlags_PassthruCentralNode | ImGuiDockNodeFlags_NoDockingOverCentralNode);
        }
        {
            DANGINE_ZONE(render::stage::kDevToolsUi); // C3
            DANGINE_ZONE("profiler window");
            profilerWindow(); // the Profiler, in play too
        }
        {
            DANGINE_ZONE("audio player");
            useEditorMix(editor_->active(), editor_->studio()); // the face showing has its own mix; in play the game's
            audioPlayerUpdate(); // the editor's audio player: its playlist goes on, in play too
        }
        DANGINE_ZONE(render::stage::kEditorUi); // D2
        editor_->imgui();
        if (!editor_->active() && quickTablesInPlay() && editor_->quickShown("quick_tables")) { // Quick tables ticked "Show in play"
            bool open = true;
            if (ImGui::Begin("Quick tables###quick_quick_tables", &open)) dataTablesQuickPanel(); // Quick Edit's window: same place
            ImGui::End();
            if (!open) setQuickTablesInPlay(false);
        }
        if (!editor_->active() && brainPanelInPlay() && editor_->quickShown("brain") && trackedBrain() != kNoEntity) { // a tracked agent, live
            bool open = true;
            if (ImGui::Begin("Brain###quick_brain", &open)) brainQuickPanel(ctx_->scene(), kNoEntity); // Quick Edit's window: same place
            ImGui::End();
            if (!open) setBrainPanelInPlay(false);
        }
    }
    std::optional<Camera> viewCamera() const override {
        if (!editor_->ownsCamera()) return std::nullopt;                // Quick Edit on the game's camera
        if (editor_->view().gameView(*ctx_->scene())) return std::nullopt; // the game draws its own view
        if (walking()) return ctx_->player.viewCamera();                // the sandbox: the player's eyes, blended
        return editor_->viewCamera();
    }
    ScreenRect sceneArea() const override { return editor_->sceneArea(); }
    bool viewportShown() const override { // the studio on another tab (Assets, Tables, UI...): no 3D view
        return !(editor_->active() && editor_->studio() && editor_->studioTab() != Editor::StudioTab::Level);
    }
    bool showsFrame() const override { return editor_->showsFrame(); }
    bool wantsMouseCapture() const override { return false; } // the editor captures the mouse itself
    bool pixelView() const override {
        const CVar* v = cvars().find("ed_pixel_view");
        return v && v->asBool() && editor_->view().mode() == EditorViewMode::Iso && editor_->viewCamera().ortho;
    }

    bool onEscape() override {
        if (editor_->capturingKey()) { // Settings > controls: Esc cancels binding a key
            editor_->cancelKeyCapture();
            return true;
        }
        if (editor_->active() && editor_->cancelState()) return true; // placing or a mode: back to Select
        if (editor_->active() && input().mouseCaptured()) {
            input().setMouseCaptured(false); // the cursor, for the editor's window
            return true;
        }
        return false;
    }

    float idleWaitSeconds() const override {
        // Idle (wait for input) while the studio is paused, unless a panel animates (editor/frames.h).
        return editor_->active() && editor_->paused() && (!thumbs_ || thumbs_->ready()) && !scripted_ && !editor::framesWanted() ? 0.1f : 0.0f;
    }
    bool devOverlayKey() const override { return !editor_->active(); } // while editing F1 is the help

private:
    struct Spot {
        glm::vec3 feet;
        float yawDeg, pitchDeg;
    };

    Spot here() const {
        const Player& p = ctx_->player;
        return {p.body().position, glm::degrees(p.camera().yaw), glm::degrees(p.camera().pitch)};
    }

    void begin() {
        std::string why;
        if (!editor_->begin(why)) log::warn("editor: {}", why);
    }

    // Game mode with no camera entity: the player walks (the sandbox's first person).
    bool walking() const {
        const EditorView& v = editor_->view();
        return v.mode() == EditorViewMode::Game && !v.gameView(*ctx_->scene());
    }

    void enterStudio() {
        studio_ = true;
        editor_->setStudio(true);
        ctx_->player.suspendPossession(true); // the studio's camera is the Player's own body
        begin();
        input().setMouseCaptured(false);
    }

    // The paused game runs on: the editor goes, the player where it stood when the studio opened.
    void resumeGame() {
        studioCamera_ = here();
        editor_->end();
        studio_ = paused_ = false;
        editor_->setStudio(false);
        ctx_->player.suspendPossession(false);
        if (gameSpot_) {
            ctx_->player.teleport(gameSpot_->feet);
            ctx_->player.lookAngles(gameSpot_->yawDeg, gameSpot_->pitchDeg);
        }
        gameSpot_.reset();
    }

    SimState simState() const {
        if (studio_) return paused_ ? SimState::Paused : SimState::Stopped;
        return editor_->active() ? SimState::Paused : SimState::Running;
    }
    void showSim() { editor_->setSimState(simState()); }

    // Hands the game back where it was.
    void endQuickEdit() {
        editor_->end();
        const bool held = ctx_->player.possessionSuspended();
        if (held) ctx_->player.suspendPossession(false); // its agent again
        if (resume_) { // where it stood: a rebuild while editing made the level (and the agent) anew
            ctx_->player.teleport(resume_->feet);
            if (!held) ctx_->player.lookAngles(resume_->yawDeg, resume_->pitchDeg);
        }
        resume_.reset();
    }

    // The studio's Play: from the level's player start, the studio's camera kept for the way back.
    void play() {
        studioLevel_ = ctx_->scene()->world.name;
        studioCamera_ = here();
        const std::optional<SpawnPoint> start = editor_->playerStart();
        editor_->end();
        studio_ = false;
        editor_->setStudio(false);
        ctx_->player.suspendPossession(false); // the game drives its agent again
        if (start) {
            ctx_->player.teleport(start->position);
            ctx_->player.lookAngles(start->yawDeg, 0.0f);
        }
    }

    // Back to the studio: the level rebuilt from the document, the camera where it was.
    void backToStudio() {
        if (ctx_->scene()->world.name != studioLevel_ && !enterLevel(*ctx_->scene(), studioLevel_, "start")) return;
        enterStudio();
        if (studioCamera_) {
            ctx_->player.teleport(studioCamera_->feet);
            ctx_->player.lookAngles(studioCamera_->yawDeg, studioCamera_->pitchDeg);
        }
        editor_->restore();
        input().setMouseCaptured(false);
    }

    EditorLayer layer_;
    bool studio_; // the studio is open (the studio executable starts in it)
    GameContext* ctx_ = nullptr;
    std::unique_ptr<Editor> editor_;
    std::unique_ptr<Thumbnails> thumbs_;
    bool scripted_ = false;
    bool quickLoaded_ = false; // loadQuickEdit ran for the shell
    int shellFrames_ = 0;      // frames the shell drew (watch ed_shell_frames)
    std::optional<Spot> resume_;       // where the player was when the quick edit mode took over
    std::optional<Spot> studioCamera_; // the studio's camera when it played the level
    std::string studioLevel_;          // the studio's level (empty: the studio was never open)
    bool paused_ = false;              // the studio is open over a paused game (F4 resumes it)
    std::optional<Spot> gameSpot_;     // where the paused game's player stood
};

} // namespace

int runGameWithEditor(Game& game, EditorLayer layer, EditorStart start, GameRun run, int argc, char** argv) {
    EditorAttachment tool(std::move(layer), start);
    run.tool = &tool;
    if (start == EditorStart::Studio) run.app.maximized = true;
    return runGame(game, run, argc, argv);
}

} // namespace dangine
