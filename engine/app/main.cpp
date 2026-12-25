// dangine-engine: the engine running without a game. The engine menu (F12) shows from the start; a
// game is not loaded, so the window holds only the engine's own tools (menu, console, overlay).
#include <dangine/dangine.h>
#include <dangine/engine_menu.h>

#include <imgui.h>

namespace {

class EngineApp final : public dangine::App {
public:
    void onRender(dangine::FrameContext& frame) override { frame.renderer.clear({0.05f, 0.05f, 0.07f, 1.0f}); }

    void onImGui() override {
        const ImGuiViewport* vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBackground |
                                       ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings;
        if (ImGui::Begin("##no_game", nullptr, flags)) {
            ImGui::TextUnformatted("DANgine - no game running");
            ImGui::TextDisabled(dangine::engineMenuAvailable() ? "F12: the engine menu   `: the console" : "`: the console");
        }
        ImGui::End();
    }

    bool wantsMouseCapture() const override { return false; } // nothing to look around in
};

} // namespace

int main(int argc, char** argv) {
    EngineApp app;
    dangine::AppConfig config;
    config.title = "DANgine";
    config.engineMenuOpen = true;
    return dangine::run(app, config, argc, argv);
}
