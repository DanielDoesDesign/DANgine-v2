#include "scenes/loading_state.h"

#include <dangine/app.h>
#include <dangine/cvar.h>
#include <dangine/levels.h>
#include <dangine/log.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <string_view>

namespace squadfare {

using namespace dangine;

namespace {

// Where each reported phase of a tile level's load sits on the real bar: shares from Riverlands' load
// in debug (meshes about 1.5 s, entities 1.7 s with their models, lighting 0.4 s of 3.6 s).
struct PhaseSpan {
    std::string_view phase;
    float from, to;
};
constexpr PhaseSpan kPhases[] = {
    {"clear", 0.00f, 0.03f}, {"meshes", 0.03f, 0.43f}, {"entities", 0.43f, 0.88f}, {"lighting", 0.88f, 0.99f}, {"done", 1.0f, 1.0f},
};

float realShare(std::string_view phase, float within) {
    for (const PhaseSpan& p : kPhases)
        if (p.phase == phase) return p.from + (p.to - p.from) * std::clamp(within, 0.0f, 1.0f);
    return -1.0f; // a phase this bar does not know: it stays where it is
}

} // namespace

void LoadingState::enter(Scene&) {
    load_.running = true;
    load_.real = 0.0f;
    load_.presents = 0;
}

void LoadingState::exit(Scene&) { load_.running = false; }

void LoadingState::update(Scene& scene, float) {
    if (built_) return;
    built_ = true;
    // The real load, on this thread (it uploads meshes and spawns entities): each phase it reports
    // moves the bar and draws a frame now, so the screen keeps up while it builds.
    phase_ = "building";
    scene.loadProgress = [this](std::string_view phase, float within) {
        const float share = realShare(phase, within);
        if (share < 0.0f) return;
        load_.real = std::max(load_.real, share);
        phase_ = std::string(phase);
        if (presentNow()) ++load_.presents;
    };
    const auto start = std::chrono::steady_clock::now();
    load_.ok = loadLevel(scene, load_.level);
    load_.realMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    scene.loadProgress = nullptr;
    load_.real = 1.0f;
    load_.finished = true;
    dangine::log::Channel{"level"}.info("loading screen: '{}' {} in {:.0f} ms, {} frames drawn while building", load_.level, load_.ok ? "built" : "FAILED", load_.realMs,
              load_.presents);
    machine_.go("level"); // back to the level state beneath, now with its level
}

void LoadingState::render(Scene&, SceneFrame& f) {
    f.frame.renderer.clear({0.04f, 0.05f, 0.06f, 1.0f});
    const Canvas2D r = f.frame.renderer.pixel2d(); // the loading screen, in the frame's pixels
    const glm::vec2 ui = r.size();
    const std::string title = "LOADING " + load_.level;
    const float w = std::floor(std::min(ui.x * 0.6f, 240.0f)), h = 6.0f;
    const float x = std::floor((ui.x - w) * 0.5f), y = std::floor(ui.y * 0.5f);
    r.drawText(std::floor((ui.x - textWidth(title)) * 0.5f), y - 16.0f, title, {0.9f, 0.88f, 0.8f, 1.0f});
    r.drawRect(x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, {0.35f, 0.35f, 0.38f, 1.0f}); // the frame
    r.drawRect(x, y, w, h, {0.08f, 0.08f, 0.1f, 1.0f});
    const float fill = std::floor(w * std::clamp(load_.real, 0.0f, 1.0f));
    if (fill > 0.0f) r.drawRect(x, y, fill, h, {0.85f, 0.65f, 0.25f, 1.0f});
    const std::string label = std::format("{} {:.0f}%", phase_, load_.real * 100.0f);
    r.drawText(std::floor((ui.x - textWidth(label)) * 0.5f), y + h + 6.0f, label, {0.55f, 0.55f, 0.6f, 1.0f});
}

} // namespace squadfare
