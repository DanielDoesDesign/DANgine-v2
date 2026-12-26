// The level editor as the engine's tool over a running game (editor_host.h).
#include <dangine/editor/editor_host.h>

#include <dangine/bindings.h>
#include <dangine/camera/active_camera.h>
#include <dangine/camera/camera_lens.h>
#include <dangine/scene_node.h>
#include <dangine/cvar.h>
#include <dangine/editor/editor_commands.h>
#include <dangine/editor/editor_tools.h>
#include <dangine/editor/thumbnails.h>
#include <dangine/levels.h>
#include <dangine/log.h>
#include <dangine/player.h>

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
        editor_ = std::make_unique<Editor>(ctx.scene, layer_.hooks);
        editor_->setModules(layer_.modules);
        editor_->setViewHomes(EditorViewMode::Game, layer_.studioView);
        if (layer_.modules & edmod::Thumbnails) { // the Place palette's pictures
            thumbs_ = std::make_unique<Thumbnails>();
            editor_->setThumbnails(thumbs_.get());
        }
        registerEditorSettings(); // the ed_* cvars
        if (layer_.addSettings) layer_.addSettings();
        registerEditorCommands(*editor_);
        registerEditorTools(*editor_); // ed_tools, ed_tool_<id>, ed_action_<id>
        scripted_ = cvars().find("script_active") && cvars().find("script_active")->asBool();
        if (studio_) cvars().set("dev_overlay", "0"); // off at start (the studio's saved settings may turn it on)
        if (!scripted_) loadEditorSettings(!studio_); // the studio: all its settings; in game: the ed_* keys
        if (studio_) {
            cvars().set("r_fullscreen", "0"); // a maximized window, not the game's fullscreen
            ImGuiIO& io = ImGui::GetIO();
            io.FontDefault = io.Fonts->AddFontDefaultVector(); // scalable, so ed_font_size stays sharp
        }
    }

    void start() override {
        if (!studio_) return;
        editor_->setStudio(true);
        ctx_->player.suspendPossession(true); // the studio's camera is the Player's own body
        begin();
        input().setMouseCaptured(false);
    }

    bool active() const override { return editor_ && editor_->active(); }

    // F10 from the game: the game stops and the studio opens as if launched, the level from its file.
    void openStudio() override {
        if (studio_) return;
        if (editor_->active()) {
            editor_->end();
            resume_.reset();
        }
        Scene& scene = ctx_->scene;
        scene.levelOverride.clear(); // the file, not the live edits
        if (!enterLevel(scene, scene.world.name, "start")) log::warn("studio: level {} did not load from its file", scene.world.name);
        studio_ = true;
        cvars().set("r_fullscreen", "0");
        if (!scripted_) loadEditorSettings(false); // all the studio's settings
        start();
    }

    void toggle() override {
        if (studio_) {
            if (playing_) backToStudio();
            else if (editor_->active()) play();
            else begin();
            return;
        }
        if (editor_->active()) { // hand the game back where it was
            editor_->end();
            const bool held = ctx_->player.possessionSuspended();
            if (held) ctx_->player.suspendPossession(false); // its agent again
            if (resume_) { // where it stood: a rebuild while editing made the level (and the agent) anew
                ctx_->player.teleport(resume_->feet);
                if (!held) ctx_->player.lookAngles(resume_->yawDeg, resume_->pitchDeg);
            }
            resume_.reset();
            return;
        }
        resume_ = here();
        begin();
        if (editor_->view().gameView(ctx_->scene)) input().setMouseCaptured(false); // the game's own camera: picked with the cursor
    }

    void update(Input& in, float dt) override {
        const bool keys = editor_->cameraKeys() && !held(in, Act::Nudge); // nudging moves the selection, not the camera
        if (!walking()) {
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
        if (editor_->takePlay()) toggle(); // Play from the menu: as F4
        if (const std::string level = editor_->takeOpenLevel(); !level.empty() && enterLevel(ctx_->scene, level, "start")) {
            editor_->end();
            begin();
        }
        editor_->takeFullWindow(); // the sandbox's full-window edit mode: not offered here yet
    }

    void render(Renderer& r) override {
        if (thumbs_) thumbs_->update(ctx_->scene, r); // the Place palette (a few per frame, then nothing)
        editor_->draw(r);                // after the thumbnails: it sets the frame's camera back
    }

    void imgui() override { editor_->imgui(); }
    std::optional<Camera> viewCamera() const override {
        if (editor_->view().gameView(ctx_->scene)) return std::nullopt; // the game draws its own view
        if (walking()) return ctx_->player.viewCamera();                // the sandbox: the player's eyes, blended
        return editor_->viewCamera();
    }
    ScreenRect sceneArea() const override { return editor_->sceneArea(); }
    bool showsFrame() const override { return editor_->showsFrame(); }
    bool wantsMouseCapture() const override { return false; } // the editor captures the mouse itself

    bool onEscape() override {
        if (editor_->capturingKey()) { // Editor controls: Esc cancels binding a key
            editor_->cancelKeyCapture();
            return true;
        }
        if (editor_->active() && input().mouseCaptured()) {
            input().setMouseCaptured(false); // the cursor, for the editor's window
            return true;
        }
        if (studio_ && playing_) {
            backToStudio();
            return true;
        }
        return false;
    }

    float idleWaitSeconds() const override {
        return editor_->active() && editor_->paused() && (!thumbs_ || thumbs_->ready()) && !scripted_ ? 0.1f : 0.0f;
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
        return v.mode() == EditorViewMode::Game && !v.gameView(ctx_->scene);
    }

    // The studio's Play: from the level's player start, the editor's camera kept for the way back.
    void play() {
        studioLevel_ = ctx_->scene.world.name;
        resume_ = here();
        const std::optional<SpawnPoint> start = editor_->playerStart();
        editor_->end();
        ctx_->player.suspendPossession(false); // the game drives its agent again
        if (start) {
            ctx_->player.teleport(start->position);
            ctx_->player.lookAngles(start->yawDeg, 0.0f);
        }
        playing_ = true;
    }

    // Back to the studio: the level rebuilt from the document, the camera where it was.
    void backToStudio() {
        playing_ = false;
        editor_->end();
        if (ctx_->scene.world.name != studioLevel_ && !enterLevel(ctx_->scene, studioLevel_, "start")) return;
        ctx_->player.suspendPossession(true);
        begin();
        if (resume_) {
            ctx_->player.teleport(resume_->feet);
            ctx_->player.lookAngles(resume_->yawDeg, resume_->pitchDeg);
        }
        resume_.reset();
        editor_->restore();
        input().setMouseCaptured(false);
    }

    EditorLayer layer_;
    bool studio_;
    GameContext* ctx_ = nullptr;
    std::unique_ptr<Editor> editor_;
    std::unique_ptr<Thumbnails> thumbs_;
    bool scripted_ = false;
    bool playing_ = false;       // the studio's Play is running
    std::optional<Spot> resume_; // where the player was when the editor took over (or the studio camera)
    std::string studioLevel_;
};

} // namespace

int runGameWithEditor(Game& game, EditorLayer layer, EditorStart start, GameRun run, int argc, char** argv) {
    EditorAttachment tool(std::move(layer), start);
    run.tool = &tool;
    if (start == EditorStart::Studio) run.app.maximized = true;
    return runGame(game, run, argc, argv);
}

} // namespace dangine
