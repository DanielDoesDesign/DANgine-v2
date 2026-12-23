// Sandbox game: exercises the engine. Currently draws the renderer's test pattern.
#include <dangine/dangine.h>

class Sandbox final : public dangine::App {
public:
    bool onInit() override {
        dangine::log::info("Sandbox ready. F1 toggles the overlay, Esc quits.");
        return true;
    }

    void onRender(dangine::FrameContext& frame) override {
        frame.renderer.clear({0.0f, 0.0f, 0.0f, 1.0f});
        frame.renderer.drawTestPattern(static_cast<float>(frame.time));
    }
};

int main(int argc, char** argv) {
    Sandbox app;
    dangine::AppConfig config;
    config.title = "DANgine Sandbox";
    return dangine::run(app, config, argc, argv);
}
