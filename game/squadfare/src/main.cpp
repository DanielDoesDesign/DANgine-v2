// Squadfare on DANgine (docs/design/SQUADFARE.md). Step 2: the skeleton. The game boots a test level
// (sf_test) with the engine's player, level commands, watches and editor; everything Squadfare adds
// (pixel camera, tiles, sprites, flow fields, the match loop) arrives in later steps.
#include <dangine/area_cull.h>
#include <dangine/area_stream.h>
#include <dangine/bindings.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/editor_commands.h>
#include <dangine/editor/editor_tools.h>
#include <dangine/levels.h>
#include <dangine/log.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/scene_commands.h>
#include <dangine/scene_tools.h>

#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace dangine;

class Squadfare final : public App {
public:
    explicit Squadfare(bool editor) : startInEditor_(editor) {}

    bool onInit(Renderer& renderer) override {
        scene_.renderer = &renderer;
        scene_.player = &player_;
        scene_.prefabs.names = []() -> const std::vector<std::string_view>& {
            static const std::vector<std::string_view> none;
            return none; // Squadfare's prefabs arrive with its content
        };
        scene_.prefabs.spawn = [](std::string_view, const glm::vec3&, float) { return kNoEntity; };
        registerBindings();
        registerAreaStream([] { return true; }); // small levels: every area at once
        registerEditorSettings();
        registerEditorCommands(editor_);
        registerEditorTools(editor_); // ed_tools, ed_tool_<id>, ed_action_<id>
        registerSceneWatches(scene_);
        player_.registerWatches();
        registerSceneTools(player_, scene_); // player_look, player_teleport, player_goto...
        registerSceneCommands(scene_, "# Squadfare\n");
        scene_.takeControl = [this] { // `level` while editing: play
            if (editor_.active()) editor_.end();
        };
        levelOk_ = loadLevel(scene_, "sf_test");
        return true;
    }

    void onUpdate(float dt) override {
        if (!levelOk_) return;
        time_ += dt;
        Input& in = input();
        if (!started_) { // the first frame: squadfare-editor opens the level in the editor, the game takes the mouse
            started_ = true;
            std::string why;
            if (startInEditor_ && !editor_.begin(why)) log::warn("editor: {}", why);
            // The engine's first-person controller until the pixel camera's free cursor (SQUADFARE.md).
            if (!editor_.active()) in.setMouseCaptured(true);
        }
        player_.update(dt, in);
        if (editor_.active()) {
            editor_.update(in, dt);
            return;
        }
        playerSyncSystem(scene_);
    }

    void onRender(FrameContext& frame) override {
        Renderer& r = frame.renderer;
        r.clear({scene_.world.view.clearColor, 1.0f});
        if (!levelOk_) return;
        drawLevel(scene_, r, player_.camera(), time_, cull_, editor_.active());
        if (editor_.active()) editor_.draw(r);
    }

    void onImGui() override { editor_.imgui(); }
    ScreenRect sceneArea() const override { return editor_.sceneArea(); }
    bool showsFrame() const override { return editor_.showsFrame(); }
    bool wantsMouseCapture() const override { return !editor_.active(); }

private:
    Player player_;
    Scene scene_;
    Editor editor_{scene_};
    AreaCull cull_;
    double time_ = 0.0;
    bool startInEditor_ = false;
    bool started_ = false;
    bool levelOk_ = false;
};

} // namespace

int runSquadfare(int argc, char** argv, bool editor) {
    setSourceAssets(SQUADFARE_SOURCE_ASSETS); // the editor saves levels there too
    Squadfare app(editor);
    AppConfig config;
    config.title = editor ? "Squadfare Editor" : "Squadfare";
    config.maximized = editor;
    config.imguiLayoutFile = editor ? "editor_layout.ini" : "game_layout.ini";
    return run(app, config, argc, argv);
}
