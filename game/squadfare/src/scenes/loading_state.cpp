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

LoadingMode loadingMode() {
    const CVar* v = cvars().find("sf_loading");
    const std::string mode = v ? v->value : "auto";
    if (mode == "fake") return {true, false};
    if (mode == "real") return {false, true};
    if (mode == "both") return {true, true};
    return {!hiddenRun(), true}; // auto: both, the hidden runs (tests, agents) without the wait
}

bool loadingScreenWanted() {
    const CVar* v = cvars().find("sf_loading");
    return !v || v->value != "off";
}

void LoadingState::enter(Scene&) {
    mode_ = loadingMode();
    load_.running = true;
    load_.fake = mode_.fake ? 0.0f : 1.0f;
    load_.real = 0.0f;
    load_.presents = 0;
    if (mode_.fake) {
        const CVar* secs = cvars().find("sf_loading_fake_s");
        fake_.execute(ParallelTask::stall(secs ? secs->asFloat() : 2.0f));
        phase_ = "warming up";
    }
}

void LoadingState::exit(Scene&) {
    fake_.cancel();
    fake_.wait();
    load_.running = false;
}

void LoadingState::update(Scene& scene, float) {
    if (fake_.isStarted() && !fake_.isFinished()) { // the book's way: the thread works, we only read it
        load_.fake = fake_.completion();
        return;
    }
    load_.fake = 1.0f;
    if (built_) return;
    built_ = true;
    // The real load, on this thread (it uploads meshes and spawns entities): each phase it reports
    // moves the bar and draws a frame now, so the screen keeps up while it builds.
    phase_ = "building";
    scene.loadProgress = [this](std::string_view phase, float within) {
        if (!mode_.real) return;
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
    log::info("loading: '{}' {} in {:.0f} ms, {} frames drawn while building", load_.level, load_.ok ? "built" : "FAILED", load_.realMs,
              load_.presents);
    machine_.go("level"); // back to the level state beneath, now with its level
}

float LoadingState::bar() const {
    if (mode_.fake && mode_.real) return 0.5f * load_.fake + 0.5f * load_.real;
    if (mode_.fake) return load_.fake;
    return load_.real;
}

void LoadingState::render(Scene&, SceneFrame& f) {
    Renderer& r = f.frame.renderer;
    r.clear({0.04f, 0.05f, 0.06f, 1.0f});
    const glm::vec2 ui = r.uiSize();
    const std::string title = "LOADING " + load_.level;
    const float w = std::floor(std::min(ui.x * 0.6f, 240.0f)), h = 6.0f;
    const float x = std::floor((ui.x - w) * 0.5f), y = std::floor(ui.y * 0.5f);
    r.drawText(std::floor((ui.x - textWidth(title)) * 0.5f), y - 16.0f, title, {0.9f, 0.88f, 0.8f, 1.0f});
    r.drawRect(x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, {0.35f, 0.35f, 0.38f, 1.0f}); // the frame
    r.drawRect(x, y, w, h, {0.08f, 0.08f, 0.1f, 1.0f});
    const float fill = std::floor(w * std::clamp(bar(), 0.0f, 1.0f));
    if (fill > 0.0f) r.drawRect(x, y, fill, h, {0.85f, 0.65f, 0.25f, 1.0f});
    const std::string label = mode_.fake && !fake_.isFinished() ? std::format("{} (fake task {:.0f}%)", phase_, load_.fake * 100.0f)
                                                                 : std::format("{} {:.0f}%", phase_, bar() * 100.0f);
    r.drawText(std::floor((ui.x - textWidth(label)) * 0.5f), y + h + 6.0f, label, {0.55f, 0.55f, 0.6f, 1.0f});
}

} // namespace squadfare
