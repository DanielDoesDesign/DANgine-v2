// dangine.exe: the engine running without a game. It runs the scene state machine with only the
// engine's own states (docs/design/SCENE_STACK.md): the intro, then "no_game" (a dark window with the
// F12 / console hint), where the engine menu opens. Later: engine tech demo scenes from there.
#include <dangine/dangine.h>
#include <dangine/engine_menu.h>
#include <dangine/intro.h>
#include <dangine/scene_machine.h>

namespace {

class EngineApp final : public dangine::App {
public:
    bool onInit(dangine::Renderer& renderer) override {
        scenes_.prepare = [&renderer](dangine::Scene& s) { s.renderer = &renderer; };
        dangine::addEngineIntro(scenes_, "no_game");
        dangine::addEngineNoGame(scenes_);
        dangine::registerSceneMachineCommands(scenes_);
        return true;
    }

    void onUpdate(float dt) override {
        if (scenes_.current().empty()) scenes_.go(dangine::introWanted() ? "intro" : "no_game"); // the first tick: +intro 0 has applied
        scenes_.apply();
        if (scenes_.current() == "no_game" && !menuShown_) { // the engine menu, as it opened before the intro
            menuShown_ = true;
            dangine::setEngineMenuOpen(true);
        }
        scenes_.update(dt);
    }

    void onRender(dangine::FrameContext& frame) override {
        if (scenes_.current().empty()) frame.renderer.clear({0.04f, 0.04f, 0.06f, 1.0f});
        dangine::SceneFrame f{frame, {}};
        scenes_.render(f);
    }

    bool wantsMouseCapture() const override { return false; } // nothing to look around in

private:
    dangine::SceneMachine scenes_;
    bool menuShown_ = false;
};

} // namespace

int main(int argc, char** argv) {
    EngineApp app;
    dangine::AppConfig config;
    config.title = "DANgine";
    return dangine::run(app, config, argc, argv);
}
