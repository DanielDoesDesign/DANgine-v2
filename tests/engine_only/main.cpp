// The isolation proof (M15 step 7): an app built from the engine and its editor library alone, with
// no game code. It has two trivial prefabs (lamp, marker) and a level of its own (eo_room). The
// scenario next to it opens the level in the editor, places a lamp, saves the level under a new
// name and loads the saved file in play.
#include <dangine/area_cull.h>
#include <dangine/area_stream.h>
#include <dangine/bindings.h>
#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/editor_commands.h>
#include <dangine/levels.h>
#include <dangine/player.h>
#include <dangine/scene.h>

#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace dangine;

class EngineOnly final : public App {
public:
    bool onInit(Renderer& renderer) override {
        scene_.renderer = &renderer;
        scene_.player = &player_;
        scene_.prefabs.names = []() -> const std::vector<std::string_view>& {
            static const std::vector<std::string_view> names = {"lamp", "marker"};
            return names;
        };
        scene_.prefabs.spawn = [this](std::string_view kind, const glm::vec3& position, float yawDeg) {
            if (kind != "lamp" && kind != "marker") return kNoEntity;
            const Entity e = scene_.registry.create();
            scene_.registry.add<Name>(e, {std::string(kind)});
            scene_.registry.add<Transform>(e, {position, yawDeg});
            if (kind == "lamp") scene_.registry.add<LightSource>(e, {});
            return e;
        };
        registerBindings();
        registerAreaStream([] { return true; }); // a small level: every area at once
        registerEditorSettings();
        registerEditorCommands(editor_);
        registerLevelWatches(scene_);
        player_.registerWatches();
        watch("eo_lamps", [this] { return static_cast<double>(scene_.registry.count<LightSource>()); }, "engine-only: lamps in the level");
        console().addCommand("level", "level [name]: show or load a level", [this](const Console::Args& a, std::string& out) {
            if (a.size() < 2) {
                out += scene_.world.name + "\n";
                return;
            }
            if (editor_.active()) editor_.end();
            out += loadLevel(scene_, a[1]) ? "ok\n" : "failed (see log)\n";
        });
        levelOk_ = loadLevel(scene_, "eo_room");
        return true;
    }

    void onUpdate(float dt) override {
        if (!levelOk_) return;
        time_ += dt;
        Input& in = input();
        player_.update(dt, in, 0.0025f);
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
        drawLevel(scene_, r, player_.camera(), time_, cull_, true, true, editor_.active());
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
    bool levelOk_ = false;
};

} // namespace

int main(int argc, char** argv) {
    EngineOnly app;
    AppConfig config;
    config.title = "DANgine engine-only test";
    return run(app, config, argc, argv);
}
