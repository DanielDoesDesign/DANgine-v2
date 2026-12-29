#include <dangine/intro.h>

#include <dangine/app.h>
#include <dangine/cvar.h>
#include <dangine/engine_menu.h>
#include <dangine/input.h>
#include <dangine/renderer.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string_view>

namespace dangine {
namespace {

// "DANgine" in 5 x 8 block pixels ('#' set; the last row is the g's tail).
constexpr int kGlyphW = 5, kGlyphH = 8;
constexpr std::array<std::array<std::string_view, kGlyphH>, 7> kLogo{{
    {"####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####.", "....."}, // D
    {".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#", "....."}, // A
    {"#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#", "....."}, // N
    {".....", ".....", ".####", "#...#", "#...#", ".####", "....#", ".###."}, // g
    {"..#..", ".....", ".##..", "..#..", "..#..", "..#..", ".###.", "....."}, // i
    {".....", ".....", "####.", "#...#", "#...#", "#...#", "#...#", "....."}, // n
    {".....", ".....", ".###.", "#...#", "#####", "#....", ".###.", "....."}, // e
}};
constexpr std::string_view kLine = "simple graphics, craftly made";

constexpr float kLetterGap = 0.09f; // s between letters coming in
constexpr float kLetterIn = 0.25f;  // s a letter takes to land
constexpr float kHold = 2.0f;       // s from the start until the fade begins
constexpr float kFade = 0.6f;       // s of fade out
constexpr glm::vec4 kBack{0.04f, 0.04f, 0.06f, 1.0f};
constexpr glm::vec4 kInk{0.95f, 0.86f, 0.62f, 1.0f}; // warm, old-school

float smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

class IntroState final : public SceneState {
public:
    IntroState(SceneMachine& machine, std::string next) : machine_(machine), next_(std::move(next)) {}

    void update(Scene&, float dt) override {
        t_ += dt;
        const Input& in = input();
        if (!done_ && (t_ >= kHold + kFade || (t_ > 0.1f && in.anyPressed()))) {
            done_ = true;
            machine_.go(next_);
        }
    }

    bool editable() const override { return false; }
    void render(Scene&, SceneFrame& f) override {
        f.frame.renderer.clear(kBack);
        const Canvas2D r = f.frame.renderer.pixel2d(); // the splash, in the frame's pixels
        const glm::vec2 ui = r.size();
        const float fade = 1.0f - smooth((t_ - kHold) / kFade);
        const int cols = static_cast<int>(kLogo.size()) * (kGlyphW + 1) - 1;
        const float cell = std::max(1.0f, std::floor(ui.x * 0.55f / static_cast<float>(cols)));
        const float x0 = std::floor((ui.x - cell * static_cast<float>(cols)) * 0.5f);
        const float y0 = std::floor(ui.y * 0.5f - cell * kGlyphH * 0.7f);
        for (size_t l = 0; l < kLogo.size(); ++l) {
            const float in = smooth((t_ - static_cast<float>(l) * kLetterGap) / kLetterIn);
            if (in <= 0.0f) continue;
            const float drop = std::floor((1.0f - in) * cell * 3.0f); // lands from above
            const glm::vec4 ink(glm::vec3(kInk), in * fade);
            for (int y = 0; y < kGlyphH; ++y)
                for (int x = 0; x < kGlyphW; ++x)
                    if (kLogo[l][y][x] == '#')
                        r.drawRect(x0 + (static_cast<float>(l) * (kGlyphW + 1) + x) * cell, y0 - drop + y * cell, cell - 1.0f, cell - 1.0f, ink);
        }
        const float lineIn = smooth((t_ - static_cast<float>(kLogo.size()) * kLetterGap - kLetterIn) / 0.4f);
        const float lineY = y0 + cell * (kGlyphH + 2);
        r.drawText(std::floor((ui.x - textWidth(kLine)) * 0.5f), lineY, kLine, glm::vec4(0.6f, 0.6f, 0.65f, lineIn * fade));
    }

private:
    SceneMachine& machine_;
    std::string next_;
    float t_ = 0.0f;
    bool done_ = false;
};

class NoGameState final : public SceneState {
public:
    bool editable() const override { return false; }
    void render(Scene&, SceneFrame& f) override {
        f.frame.renderer.clear({0.05f, 0.05f, 0.07f, 1.0f});
        const Canvas2D r = f.frame.renderer.pixel2d();
        const glm::vec2 ui = r.size();
        constexpr std::string_view kTitle = "DANgine - no game running";
        const std::string_view hint = engineMenuAvailable() ? "F12: the engine menu   `: the console" : "`: the console";
        r.drawText(std::floor((ui.x - textWidth(kTitle)) * 0.5f), std::floor(ui.y * 0.5f - 8.0f), kTitle, {0.9f, 0.9f, 0.9f, 1.0f});
        r.drawText(std::floor((ui.x - textWidth(hint)) * 0.5f), std::floor(ui.y * 0.5f + 6.0f), hint, {0.55f, 0.55f, 0.6f, 1.0f});
    }
};

} // namespace

void registerIntroCvar() {
    cvars().add("intro", "1", "the engine's intro splash before the game: 0 straight in, 1 on (hidden runs and the studio skip it), 2 even in hidden runs (tests); "
                              "kept between runs (F12 > Settings > Display: Skip intro)");
}

void addEngineIntro(SceneMachine& machine, std::string next) {
    registerIntroCvar();
    SceneMachine* m = &machine;
    machine.add({.name = "intro", .make = [m, next] { return std::make_unique<IntroState>(*m, next); }});
}

bool introWanted() {
    const CVar* v = cvars().find("intro");
    const int mode = v ? v->asInt() : 1;
    return mode >= 2 || (mode == 1 && !hiddenRun());
}

void addEngineNoGame(SceneMachine& machine) { machine.add<NoGameState>({.name = "no_game"}); }

} // namespace dangine
