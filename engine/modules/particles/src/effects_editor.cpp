// The studio's Effects tab (effects_editor.h): the effect list, a preview drawn as the game draws
// particles (ParticleSystem::draw, into a sub-viewport shown in the panel over its ground grid), and the
// effect's and emitters' fields with the size curve on ImPlot.
#include <dangine/particles/effects_editor.h>

#include <dangine/particles/effect.h>
#include <dangine/particles/particles.h>

#include <dangine/camera.h>
#include <dangine/console.h>
#include <dangine/editor/frame_graph.h>
#include <dangine/editor/frames.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/math.h>
#include <dangine/renderer.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder
#include <imgui_stdlib.h>
#include <implot.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>

namespace dangine::particles {

namespace {

constexpr float kStep = 1.0f / 60.0f; // the preview's tick, as the game's
constexpr float kPi = 3.14159265358979f;

enum class Motion { Standing, Circling, Flying };
enum class View { Side, Top, Iso };
const char* kMotions[] = {"Standing", "Circling", "Flying"};
const char* kViews[] = {"Side", "Top", "Iso"};
const char* kShapes[] = {"Point", "Sphere", "Disc"};

struct State {
    std::string open;  // the effect being edited ("" none)
    EffectSpec edit;   // its copy, applied with setEffect on every change
    bool dirty = false;
    int emitter = 0;
    std::string message;
    std::string newName;
    // The preview.
    ParticleSystem ps;
    EffectPtr playing;
    std::uint32_t id = 0;
    Motion motion = Motion::Standing;
    View view = View::Iso;
    float height = 1.0f, speed = 10.0f, radius = 2.0f, zoom = 80.0f; // m, m/s, m, pixels a metre
    float time = 0.0f, acc = 0.0f;
    bool paused = false;
    std::size_t dots = 0, trailDots = 0; // drawn by the last frame
    ImVec2 pan{0.0f, 0.0f}; // the view's centre moved (middle drag), in metres on the screen
    float previewMs = 0.0f, previewPeakMs = 0.0f; // the preview's step and draw on the CPU last frame, the peak since reset
    // The preview's sub-viewport, rendered each frame the tab shows (renderPreview) at the panel's size
    // the frame before; the panel shows it over the ground.
    Renderer* renderer = nullptr; // the workspace's, for the texture id
    TextureHandle target = 0;
    glm::ivec2 targetSize{0};
    ImVec2 viewSize{0.0f, 0.0f};
    std::uint64_t renders = 0;
    float drawMs = 0.0f;   // queuing and drawing the particles last frame (CPU)
    bool probe = false;    // ed_effect probe: read the preview back once
    double covered = -1.0; // the share of its pixels a particle covered (the last probe; -1 none)
    std::size_t coveredPixels = 0;
};
State& st() {
    static State s;
    return s;
}

void openEffect(const std::string& name) {
    State& s = st();
    const EffectPtr fx = effect(name);
    if (!fx) return void(s.message = std::format("cannot load {}", name));
    s.open = name, s.edit = *fx, s.dirty = false, s.emitter = 0, s.message.clear();
    s.ps.clear(), s.playing = nullptr, s.id = 0;
}

void apply() { // an edit: the game's next use, and the preview, play it
    State& s = st();
    setEffect(s.edit);
    s.dirty = true;
}

// The dummy: where it is, how fast it moves, its heading, at preview time t.
void dummyAt(const State& s, float t, glm::vec3& at, glm::vec3& velocity) {
    switch (s.motion) {
    case Motion::Circling: {
        const float w = s.speed / std::max(s.radius, 0.1f); // the speed along the circle
        at = {s.radius * std::cos(w * t), s.height, s.radius * std::sin(w * t)};
        velocity = {-s.radius * w * std::sin(w * t), 0.0f, s.radius * w * std::cos(w * t)};
        break;
    }
    case Motion::Flying: {
        const float span = 12.0f; // -6 .. 6 m, then round again
        const float x = std::fmod(t * s.speed, span) - span * 0.5f;
        at = {x, s.height, 0.0f}, velocity = {s.speed, 0.0f, 0.0f};
        break;
    }
    default: at = {0.0f, s.height, 0.0f}, velocity = glm::vec3(0.0f);
    }
}

void stepPreview(float dt) {
    State& s = st();
    const EffectPtr fx = s.open.empty() ? nullptr : effect(s.open);
    if (fx != s.playing) { // an edit (a new spec): the old one's particles live out
        if (s.id) s.ps.stop(s.id);
        s.playing = fx, s.id = 0;
    }
    if (s.paused) return;
    s.acc = std::min(s.acc + dt, 0.25f);
    while (s.acc >= kStep) {
        s.acc -= kStep, s.time += kStep;
        glm::vec3 at, velocity;
        dummyAt(s, s.time, at, velocity);
        const float yaw = glm::length(velocity) > 1e-4f ? math::headingDeg(velocity) : 0.0f;
        if (s.playing && (!s.id || !s.ps.playing(s.id))) s.id = s.ps.start(s.playing, at, velocity, yaw); // a timed effect plays again
        else if (s.id) s.ps.move(s.id, at, velocity, yaw);
        s.ps.update(kStep);
    }
}

// A world point on the canvas (metres, y down): the ground grid and the dummy, drawn by the panel.
// previewCamera sees the world the same way, so the particles line up with them.
ImVec2 project(View v, const glm::vec3& p) {
    switch (v) {
    case View::Side: return {p.x, -p.y};
    case View::Top: return {p.x, p.z};
    default: {
        const float c = 0.70710678f, pitch = 30.0f * kPi / 180.0f;
        const float rx = (p.x - p.z) * c, rz = (p.x + p.z) * c;
        return {rx, -p.y * std::cos(pitch) + rz * std::sin(pitch)};
    }
    }
}

// The preview's camera: orthographic at `zoom` pixels a metre, seeing the world as project does, with
// the world's origin where the panel puts it (15% of the height below the centre, except from above)
// moved by the pan.
Camera previewCamera(const State& s) {
    Camera cam;
    cam.ortho = true;
    cam.orthoHeight = static_cast<float>(s.targetSize.y) / s.zoom;
    switch (s.view) {
    case View::Side: break; // yaw 0 looks down -Z: x right, y up
    case View::Top: cam.pitch = glm::radians(-89.9f); break; // straight down: x right, +z down the screen
    default: cam.yaw = glm::radians(45.0f), cam.pitch = glm::radians(-30.0f);
    }
    const float below = s.view == View::Top ? 0.0f : 0.15f * static_cast<float>(s.targetSize.y) / s.zoom; // metres
    const glm::vec3 centre = -cam.right() * s.pan.x + cam.up() * (below + s.pan.y);
    cam.position = centre - cam.forward() * 50.0f;
    cam.nearPlane = 0.1f, cam.farPlane = 100.0f;
    return cam;
}

// The Effects tab's render hook: the particles into the preview's sub-viewport, cleared see-through so
// the panel's ground shows under them.
void renderPreview(Renderer& r) {
    State& s = st();
    const auto t0 = std::chrono::steady_clock::now();
    const glm::ivec2 size(static_cast<int>(s.viewSize.x), static_cast<int>(s.viewSize.y));
    if (size.x < 8 || size.y < 8) return;
    if (size != s.targetSize || !s.target) {
        if (s.target) r.destroyTexture(s.target);
        s.target = r.createSubViewport(size.x, size.y), s.targetSize = size;
    }
    if (!s.target || !r.beginSubViewport(s.target, {0.0f, 0.0f, 0.0f, 0.0f})) return;
    r.setCamera(previewCamera(s));
    r.setFog({});
    s.ps.draw(r, s.acc / kStep);
    r.endSubViewport();
    ++s.renders;
    s.trailDots = s.ps.trailDots(), s.dots = s.ps.drawn() + s.trailDots;
    s.drawMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (s.probe) { // a readback (slow): the pixels a particle covered (the clear's alpha is 0)
        s.probe = false;
        int w = 0, h = 0;
        std::vector<std::uint8_t> rgba;
        if (r.readTexture(s.target, w, h, rgba) && w * h > 0) {
            std::size_t n = 0;
            for (std::size_t i = 3; i < rgba.size(); i += 4) n += rgba[i] > 0;
            s.covered = static_cast<double>(n) / (static_cast<double>(w) * h), s.coveredPixels = n;
        }
    }
}

void previewPanel() {
    State& s = st();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
    int m = static_cast<int>(s.motion);
    if (ImGui::Combo("##motion", &m, kMotions, 3)) s.motion = static_cast<Motion>(m), s.ps.clear(), s.id = 0;
    ImGui::SetItemTooltip("How the dummy moves: standing still, circling, or flying past (to see trails and Inherit)");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
    int v = static_cast<int>(s.view);
    if (ImGui::Combo("##view", &v, kViews, 3)) s.view = static_cast<View>(v);
    ImGui::SetItemTooltip("Where you look from: the side, straight down, or as the game's iso camera sees it");
    ImGui::SameLine();
    if (ImGui::Button(s.paused ? "Play" : "Pause")) s.paused = !s.paused;
    ImGui::SetItemTooltip("Freeze or resume the preview");
    ImGui::SameLine();
    if (ImGui::Button("Restart")) s.ps.clear(), s.id = 0, s.time = 0.0f;
    ImGui::SetItemTooltip("Clear every particle and start the effect again (see Burst and Duration)");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
    ImGui::SliderFloat("##zoom", &s.zoom, 20.0f, 400.0f, "%.0f px/m", ImGuiSliderFlags_Logarithmic);
    ImGui::SetItemTooltip("Zoom: screen pixels per metre (also the mouse wheel; middle drag pans)");
    if (s.motion != Motion::Standing) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        ImGui::SliderFloat("##speed", &s.speed, 0.5f, 40.0f, "%.1f m/s");
        ImGui::SetItemTooltip("How fast the dummy circles or flies");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%zu particles, %zu trail dots", s.ps.count(), s.trailDots);

    if (!s.paused) editor::keepFramesComing(); // the preview simulates without input
    const auto t0 = std::chrono::steady_clock::now();
    stepPreview(ImGui::GetIO().DeltaTime);
    s.previewMs = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count() + s.drawMs;
    s.previewPeakMs = std::max(s.previewPeakMs, s.previewMs);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    s.viewSize = size; // the sub-viewport's size from the next frame
    if (size.x < 8.0f || size.y < 8.0f) return;
    ImGui::InvisibleButton("##canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) s.zoom = std::clamp(s.zoom * std::pow(1.15f, ImGui::GetIO().MouseWheel), 20.0f, 400.0f);
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 0.0f)) { // middle drag pans (metres: it holds as the zoom changes)
        s.pan.x += ImGui::GetIO().MouseDelta.x / s.zoom;
        s.pan.y += ImGui::GetIO().MouseDelta.y / s.zoom;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Middle)) s.pan = {0.0f, 0.0f}; // a middle double click centres it again
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin, {origin.x + size.x, origin.y + size.y}, IM_COL32(24, 26, 30, 255));
    dl->PushClipRect(origin, {origin.x + size.x, origin.y + size.y}, true);
    const ImVec2 centre{origin.x + size.x * 0.5f + s.pan.x * s.zoom, origin.y + size.y * (s.view == View::Top ? 0.5f : 0.65f) + s.pan.y * s.zoom};
    auto toScreen = [&](const glm::vec3& p) {
        const ImVec2 q = project(s.view, p);
        return ImVec2(centre.x + q.x * s.zoom, centre.y + q.y * s.zoom);
    };
    for (int i = -6; i <= 6; ++i) { // the ground, a metre a line
        const ImU32 c = i == 0 ? IM_COL32(70, 74, 82, 255) : IM_COL32(44, 47, 53, 255);
        dl->AddLine(toScreen({float(i), 0, -6}), toScreen({float(i), 0, 6}), c);
        dl->AddLine(toScreen({-6, 0, float(i)}), toScreen({6, 0, float(i)}), c);
    }
    glm::vec3 at, velocity;
    dummyAt(s, s.time + s.acc, at, velocity);
    const ImVec2 d = toScreen(at), foot = toScreen({at.x, 0.0f, at.z});
    dl->AddLine(foot, d, IM_COL32(90, 90, 90, 255)); // its height above the ground
    if (s.target && s.renderer) // the particles, as the game draws them (renderPreview): rows bottom-up
        dl->AddImage(static_cast<ImTextureID>(s.renderer->imguiTexture(s.target)), origin,
                     {origin.x + static_cast<float>(s.targetSize.x), origin.y + static_cast<float>(s.targetSize.y)}, {0.0f, 1.0f}, {1.0f, 0.0f});
    dl->AddCircle(d, 4.0f, IM_COL32(255, 255, 255, 200));
    if (glm::length(velocity) > 1e-4f) dl->AddLine(d, toScreen(at + glm::normalize(velocity) * 0.5f), IM_COL32(255, 255, 255, 200)); // its heading
    dl->PopClipRect();
}

// Performance: the frame rate (as the engine's overlay) and what the preview costs, for heavy effects.
void perfPanel() {
    State& s = st();
    frameGraph("fx_perf");
    ImGui::SetItemTooltip("Frame time of the whole editor over the last ~4 s (lower is better; the top line is 33 ms = 30 fps)");
    ImGui::Text("Preview %.2f ms on the CPU (peak %.2f)", s.previewMs, s.previewPeakMs);
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset peak")) s.previewPeakMs = 0.0f;
    ImGui::SetItemTooltip("Forget the highest preview time seen so far");
    ImGui::Text("%zu particles, %zu trail dots, %zu drawn", s.ps.count(), s.trailDots, s.dots);
}

void listPanel() {
    State& s = st();
    if (ImGui::Button("New")) ImGui::OpenPopup("New effect"), s.newName.clear();
    ImGui::SetItemTooltip("Make a new effect with one default emitter");
    ImGui::SameLine();
    ImGui::BeginDisabled(s.open.empty());
    if (ImGui::Button("Duplicate")) ImGui::OpenPopup("Duplicate effect"), s.newName = s.open + "_copy";
    ImGui::SetItemTooltip("Copy the open effect under a new name");
    if (ImGui::Button(s.dirty ? "Save*" : "Save")) {
        if (saveEffect(s.open, s.message)) s.dirty = false;
    }
    ImGui::SetItemTooltip("Write it to assets/effects/<name>.json (edits already play in the game before saving; * = unsaved)");
    ImGui::SameLine();
    if (ImGui::Button("Reload")) {
        if (reloadEffect(s.open, s.message)) {
            const std::string name = s.open;
            openEffect(name);
        }
    }
    ImGui::SetItemTooltip("Throw away unsaved edits: read the file again");
    ImGui::EndDisabled();
    for (const char* popup : {"New effect", "Duplicate effect"}) {
        if (ImGui::BeginPopup(popup)) {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            const bool enter = ImGui::InputText("Name", &s.newName, ImGuiInputTextFlags_EnterReturnsTrue);
            const auto names = effectNames();
            const bool taken = std::find(names.begin(), names.end(), s.newName) != names.end();
            ImGui::BeginDisabled(s.newName.empty() || taken);
            if (ImGui::Button("Make") || (enter && !s.newName.empty() && !taken)) {
                EffectSpec fx = std::string(popup) == "New effect" ? EffectSpec{.emitters = {EmitterSpec{}}} : s.edit;
                fx.name = s.newName;
                setEffect(fx);
                openEffect(s.newName);
                s.dirty = true; // in memory until saved
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            if (taken) ImGui::TextDisabled("an effect of that name exists");
            ImGui::EndPopup();
        }
    }
    if (!s.message.empty()) ImGui::TextDisabled("%s", s.message.c_str());
    ImGui::Separator();
    for (const std::string& name : effectNames()) {
        const std::string label = name == s.open && s.dirty ? name + " *" : name;
        if (ImGui::Selectable(label.c_str(), name == s.open) && name != s.open) openEffect(name);
        ImGui::SetItemTooltip("An effect: one file in assets/effects, made of emitters. The game starts it by name");
    }
}

bool range(const char* label, float& lo, float& hi, float speed, float min, float max, const char* format = "%.2f") {
    float v[2] = {lo, hi};
    if (!ImGui::DragFloat2(label, v, speed, min, max, format)) return false;
    lo = std::min(v[0], v[1]), hi = std::max(v[0], v[1]);
    return true;
}

// The size curve: keys dragged on the plot, a double click adds one, a right click on one removes it.
bool sizeCurve(Curve& c) {
    bool changed = false;
    if (!ImPlot::BeginPlot("##size_curve", ImVec2(-1, ImGui::GetFontSize() * 9.0f), ImPlotFlags_NoLegend | ImPlotFlags_NoMenus)) return false;
    float top = 1.2f;
    for (const glm::vec2& k : c.keys) top = std::max(top, k.y * 1.15f);
    ImPlot::SetupAxes("life", "size x", ImPlotAxisFlags_NoLabel, ImPlotAxisFlags_NoLabel);
    ImPlot::SetupAxesLimits(0.0, 1.0, 0.0, top, ImPlotCond_Always);
    std::vector<double> xs, ys;
    if (c.keys.empty()) xs = {0.0, 1.0}, ys = {1.0, 1.0};
    for (int i = 0; i <= 32; ++i) { // the curve as at() reads it
        if (c.keys.empty()) break;
        const float t = static_cast<float>(i) / 32.0f;
        xs.push_back(t), ys.push_back(c.at(t));
    }
    ImPlot::PlotLine("size", xs.data(), ys.data(), static_cast<int>(xs.size()));
    int remove = -1;
    for (int i = 0; i < static_cast<int>(c.keys.size()); ++i) {
        double x = c.keys[i].x, y = c.keys[i].y;
        bool hovered = false;
        if (ImPlot::DragPoint(i, &x, &y, ImVec4(1, 0.8f, 0.2f, 1), 5.0f, 0, nullptr, &hovered)) {
            c.keys[i] = {std::clamp(static_cast<float>(x), 0.0f, 1.0f), std::max(0.0f, static_cast<float>(y))};
            changed = true;
        }
        if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) remove = i;
    }
    if (remove >= 0) c.keys.erase(c.keys.begin() + remove), changed = true;
    if (ImPlot::IsPlotHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
        const ImPlotPoint p = ImPlot::GetPlotMousePos();
        if (c.keys.empty()) c.keys = {{0.0f, 1.0f}, {1.0f, 1.0f}};
        c.keys.push_back({std::clamp(static_cast<float>(p.x), 0.0f, 1.0f), std::max(0.0f, static_cast<float>(p.y))});
        changed = true;
    }
    ImPlot::EndPlot();
    if (changed) std::sort(c.keys.begin(), c.keys.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x; });
    return changed;
}

// The colour gradient: a bar of it, then its keys (time and colour).
bool gradient(Gradient& g) {
    bool changed = false;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetFontSize();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < 64; ++i) {
        const glm::vec4 c = g.at((static_cast<float>(i) + 0.5f) / 64.0f);
        dl->AddRectFilled({at.x + w * i / 64.0f, at.y}, {at.x + w * (i + 1) / 64.0f + 1.0f, at.y + h}, ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, 1.0f}));
    }
    ImGui::Dummy({w, h});
    int remove = -1;
    for (int i = 0; i < static_cast<int>(g.keys.size()); ++i) {
        ImGui::PushID(i);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.0f);
        changed |= ImGui::SliderFloat("##t", &g.keys[i].t, 0.0f, 1.0f, "%.2f");
        ImGui::SetItemTooltip("When in the life this colour is reached (0 birth, 1 death)");
        ImGui::SameLine();
        changed |= ImGui::ColorEdit4("##c", &g.keys[i].colour.r, ImGuiColorEditFlags_NoInputs);
        ImGui::SetItemTooltip("The colour at that point (alpha: how solid, shown as dither)");
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) remove = i;
        ImGui::SetItemTooltip("Remove this colour key");
        ImGui::PopID();
    }
    if (remove >= 0) g.keys.erase(g.keys.begin() + remove), changed = true;
    const bool addKey = ImGui::SmallButton("+ colour key");
    ImGui::SetItemTooltip("Add a colour key at the end");
    if (addKey) {
        g.keys.push_back({g.keys.empty() ? 0.0f : 1.0f, g.keys.empty() ? glm::vec4(1.0f) : g.keys.back().colour});
        changed = true;
    }
    if (changed) std::stable_sort(g.keys.begin(), g.keys.end(), [](const Gradient::Key& a, const Gradient::Key& b) { return a.t < b.t; });
    return changed;
}

bool emitterFields(EmitterSpec& e) {
    bool c = false;
    c |= ImGui::InputText("Name", &e.name);
    ImGui::SetItemTooltip("Just a label for this emitter");
    if (ImGui::CollapsingHeader("Emission", ImGuiTreeNodeFlags_DefaultOpen)) {
        c |= ImGui::DragFloat("Rate /s", &e.rate, 0.5f, 0.0f, 2000.0f, "%.1f");
        ImGui::SetItemTooltip("Particles spawned per second while the effect plays (0: none, use Burst)");
        c |= ImGui::DragInt("Burst", &e.burst, 0.2f, 0, 2000);
        ImGui::SetItemTooltip("Particles spawned all at once when the effect starts (an explosion's puff)");
        int shape = static_cast<int>(e.shape);
        if (ImGui::Combo("Shape", &shape, kShapes, 3)) e.shape = static_cast<EmitShape>(shape), c = true;
        ImGui::SetItemTooltip("Where particles appear: one point, inside a sphere, or on a flat disc");
        if (e.shape != EmitShape::Point) {
            c |= ImGui::DragFloat("Radius", &e.radius, 0.01f, 0.0f, 20.0f, "%.2f m");
            ImGui::SetItemTooltip("Size of the sphere or disc they appear in");
            c |= ImGui::Checkbox(e.shape == EmitShape::Disc ? "Rim only" : "Surface only", &e.surface);
            ImGui::SetItemTooltip("Only on the edge (a ring or a shell), not inside");
        }
    }
    if (ImGui::CollapsingHeader("Motion", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::DragFloat3("Direction", &e.direction.x, 0.02f, -1.0f, 1.0f, "%.2f")) c = true;
        ImGui::SetItemTooltip("In the effect's frame: +Z forward (its entity's heading), +Y up");
        c |= ImGui::SliderFloat("Spread", &e.spread, 0.0f, 180.0f, "%.1f deg");
        ImGui::SetItemTooltip("How far off Direction they may go: 0 a straight jet, 180 every way");
        c |= range("Speed m/s", e.speedMin, e.speedMax, 0.05f, 0.0f, 200.0f);
        ImGui::SetItemTooltip("Launch speed, picked at random between the two values");
        c |= ImGui::SliderFloat("Inherit", &e.inherit, 0.0f, 1.5f, "%.3f");
        ImGui::SetItemTooltip("How much of the emitter's own movement they carry (1: they keep up with a moving thing; try Flying)");
        c |= range("Orbit turns/s", e.orbitMin, e.orbitMax, 0.01f, -20.0f, 20.0f);
        ImGui::SetItemTooltip("Swirl round the emitter's point about the vertical, turns per second (negative: the other way)");
        c |= ImGui::DragFloat("Gravity", &e.gravity, 0.05f, -50.0f, 50.0f, "%.2f m/s2");
        ImGui::SetItemTooltip("Pull down per second (negative floats up; 9.8 is real gravity)");
        c |= ImGui::DragFloat("Drag", &e.drag, 0.01f, 0.0f, 50.0f, "%.2f /s");
        ImGui::SetItemTooltip("Air resistance: how quickly they slow down (0: never)");
    }
    if (ImGui::CollapsingHeader("Life and look", ImGuiTreeNodeFlags_DefaultOpen)) {
        c |= range("Life s", e.lifeMin, e.lifeMax, 0.01f, 0.01f, 30.0f);
        ImGui::SetItemTooltip("How long each particle lives, random between the two values");
        c |= ImGui::DragFloat("Size", &e.size, 0.002f, 0.0f, 5.0f, "%.3f m");
        ImGui::SetItemTooltip("Particle width in metres, multiplied by the curve below");
        ImGui::TextDisabled("Size over life (double click: a key, right click: remove)");
        ImGui::SetItemTooltip("Left to right: birth to death. Up and down: a multiplier on Size. Drag the yellow points");
        c |= sizeCurve(e.sizeCurve);
        ImGui::TextDisabled("Colour over life");
        ImGui::SetItemTooltip("The bar is birth (left) to death (right). Each key: a point in life (0..1) and its colour");
        c |= gradient(e.colour);
        c |= ImGui::SliderFloat("Fade from", &e.fadeFrom, 0.0f, 1.0f, "%.2f");
        ImGui::SetItemTooltip("The share of the life after which it dithers out (1: never)");
    }
    if (ImGui::CollapsingHeader("Trail", ImGuiTreeNodeFlags_DefaultOpen)) {
        c |= ImGui::DragFloat("Time", &e.trailTime, 0.01f, 0.0f, 5.0f, "%.2f s");
        ImGui::SetItemTooltip("How many seconds of path each particle leaves behind as dots (0: no trail)");
        if (e.trailTime > 0.0f) {
            c |= ImGui::DragFloat("Width", &e.trailSize, 0.002f, 0.0f, 2.0f, "%.3f m");
            ImGui::SetItemTooltip("Trail width at its head; it narrows and fades to the tail");
            c |= ImGui::ColorEdit4("Colour", &e.trailColour.r);
            ImGui::SetItemTooltip("Alpha: how solid its head is (dither steps)");
        }
    }
    return c;
}

void effectPanel() {
    State& s = st();
    if (s.open.empty()) return ImGui::TextDisabled("Pick an effect at the left, or make a New one.");
    bool changed = false;
    ImGui::Text("%s%s", s.open.c_str(), s.dirty ? "  (not saved)" : "");
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    ImGui::SetItemTooltip("How it works: an effect has emitters. Each emitter spawns particles (Rate, Burst) from a Shape,\n"
                          "sends them off along Direction within Spread at a Speed, then moves them (Gravity, Drag, Orbit).\n"
                          "Each particle lives for its Life, changing size (the curve) and colour (the gradient),\n"
                          "and dithers out after Fade from. A Trail leaves dots behind it. Edits apply at once.");
    changed |= ImGui::DragFloat("Duration", &s.edit.duration, 0.01f, 0.0f, 60.0f, "%.2f s");
    ImGui::SetItemTooltip("Seconds it emits once started (0: until stopped, or its entity goes)");
    ImGui::SeparatorText("Emitters");
    auto& ems = s.edit.emitters;
    for (int i = 0; i < static_cast<int>(ems.size()); ++i) {
        ImGui::PushID(i);
        if (ImGui::Selectable(ems[i].name.c_str(), s.emitter == i, 0, ImVec2(ImGui::GetFontSize() * 8.0f, 0))) s.emitter = i;
        ImGui::SetItemTooltip("An emitter: one stream of particles with its own settings. Click to edit it below");
        ImGui::PopID();
        if (i + 1 < static_cast<int>(ems.size())) ImGui::SameLine();
    }
    if (ImGui::SmallButton("+ emitter")) ems.push_back(EmitterSpec{.name = std::format("emitter{}", ems.size() + 1)}), s.emitter = int(ems.size()) - 1, changed = true;
    ImGui::SetItemTooltip("Add another stream (e.g. sparks plus smoke in one effect)");
    if (!ems.empty()) {
        s.emitter = std::clamp(s.emitter, 0, static_cast<int>(ems.size()) - 1);
        ImGui::SameLine();
        const bool duplicate = ImGui::SmallButton("Duplicate");
        ImGui::SetItemTooltip("Copy the selected emitter");
        if (duplicate) {
            EmitterSpec copy = ems[s.emitter];
            copy.name += "_copy";
            ems.insert(ems.begin() + s.emitter + 1, copy), ++s.emitter, changed = true;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) ems.erase(ems.begin() + s.emitter), s.emitter = std::max(0, s.emitter - 1), changed = true;
        ImGui::SetItemTooltip("Delete the selected emitter");
    }
    if (!ems.empty()) {
        ImGui::Separator();
        ImGui::PushID(s.emitter);
        changed |= emitterFields(ems[s.emitter]);
        ImGui::PopID();
    }
    if (changed) apply();
}

void workspace(ImGuiViewport* vp, Renderer* renderer) {
    st().renderer = renderer;
    if (!ImPlot::GetCurrentContext()) ImPlot::CreateContext();
    static bool checked = false;
    studioDock(vp, "studio_effects", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.16f, nullptr, &centre);
        const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.34f, nullptr, &centre);
        const ImGuiID perf = ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.22f, nullptr, &left);
        ImGui::DockBuilderDockWindow("Effects###fx_list", left);
        ImGui::DockBuilderDockWindow("Performance###fx_perf", perf);
        ImGui::DockBuilderDockWindow("Preview###fx_preview", centre);
        ImGui::DockBuilderDockWindow("Effect###fx_props", right);
    });
    studioPanel("Effects###fx_list", listPanel);
    studioPanel("Preview###fx_preview", previewPanel, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    studioPanel("Effect###fx_props", effectPanel);
    studioPanel("Performance###fx_perf", perfPanel);
}

std::string describe() {
    const State& s = st();
    std::string out = s.open.empty() ? std::string("no effect open\n")
                                     : std::format("effect {}{}, duration {}, {} emitter(s)\n", s.open, s.dirty ? " (not saved)" : "", s.edit.duration,
                                                   s.edit.emitters.size());
    for (std::size_t i = 0; i < s.edit.emitters.size(); ++i) {
        const EmitterSpec& e = s.edit.emitters[i];
        out += std::format("  {}{}: rate {}, burst {}, {} r {}, speed {}..{}, life {}..{}, size {} ({} curve keys), {} colour keys, trail {} s\n",
                           static_cast<int>(i) == s.emitter ? "> " : "  ", e.name, e.rate, e.burst, kShapes[static_cast<int>(e.shape)], e.radius,
                           e.speedMin, e.speedMax, e.lifeMin, e.lifeMax, e.size, e.sizeCurve.keys.size(), e.colour.keys.size(), e.trailTime);
    }
    out += std::format("preview: {}, {} view, {} particles, {} trail dots{}\n", kMotions[static_cast<int>(s.motion)], kViews[static_cast<int>(s.view)],
                       s.ps.count(), s.trailDots, s.paused ? ", paused" : "");
    out += std::format("sub-viewport {} x {}, renders {}, {} sprites drawn\n", s.targetSize.x, s.targetSize.y, s.renders, s.dots);
    if (s.covered >= 0.0)
        out += std::format("particles cover {} pixels, {:.2f}% of the preview (the last probe)\n", s.coveredPixels, s.covered * 100.0);
    if (!s.message.empty()) out += s.message + "\n";
    return out;
}

} // namespace

void registerEffectsEditor() {
    setStudioEffects({.workspace = workspace,
                      .render = renderPreview,
                      .hint = "Effects: edits apply live (the game's next use); Save writes assets/effects/<name>.json",
                      .describe = describe});
    console().addCommand("ed_effect", "ed_effect [<name>] [standing|circling|flying] [side|top|iso] [probe]: open an effect in the studio's Effects tab (without a name: the one open plays on), and set its preview (probe: read it back next frame, the pixels covered)",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += describe());
                             static const char* kOptions[] = {"standing", "circling", "flying", "side", "top", "iso", "probe"};
                             const bool named = std::find(std::begin(kOptions), std::end(kOptions), a[1]) == std::end(kOptions);
                             if (named) openEffect(a[1]);
                             State& s = st();
                             for (std::size_t i = named ? 2 : 1; i < a.size(); ++i) {
                                 if (a[i] == "standing") s.motion = Motion::Standing;
                                 else if (a[i] == "circling") s.motion = Motion::Circling;
                                 else if (a[i] == "flying") s.motion = Motion::Flying;
                                 else if (a[i] == "side") s.view = View::Side;
                                 else if (a[i] == "top") s.view = View::Top;
                                 else if (a[i] == "iso") s.view = View::Iso;
                                 else if (a[i] == "probe") s.probe = true;
                             }
                             out += describe();
                         });
}

} // namespace dangine::particles
