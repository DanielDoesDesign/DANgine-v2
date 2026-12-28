// The studio's Effects tab (effects_editor.h): the effect list, a preview drawn as the game draws
// particles (ParticleSystem::sprites, onto an ImGui canvas), and the effect's and emitters' fields with
// the size curve on ImPlot.
#include <dangine/particles/effects_editor.h>

#include <dangine/particles/effect.h>
#include <dangine/particles/particles.h>

#include <dangine/console.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/math.h>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder
#include <imgui_stdlib.h>
#include <implot.h>

#include <algorithm>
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

// A world point on the canvas (metres, y down) and its depth (larger: nearer).
ImVec2 project(View v, const glm::vec3& p, float& depth) {
    switch (v) {
    case View::Side: depth = p.z; return {p.x, -p.y};
    case View::Top: depth = p.y; return {p.x, p.z};
    default: {
        const float c = 0.70710678f, pitch = 30.0f * kPi / 180.0f;
        const float rx = (p.x - p.z) * c, rz = (p.x + p.z) * c;
        depth = rz * std::cos(pitch) + p.y * std::sin(pitch);
        return {rx, -p.y * std::cos(pitch) + rz * std::sin(pitch)};
    }
    }
}

void previewPanel() {
    State& s = st();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.0f);
    int m = static_cast<int>(s.motion);
    if (ImGui::Combo("##motion", &m, kMotions, 3)) s.motion = static_cast<Motion>(m), s.ps.clear(), s.id = 0;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
    int v = static_cast<int>(s.view);
    if (ImGui::Combo("##view", &v, kViews, 3)) s.view = static_cast<View>(v);
    ImGui::SameLine();
    if (ImGui::Button(s.paused ? "Play" : "Pause")) s.paused = !s.paused;
    ImGui::SameLine();
    if (ImGui::Button("Restart")) s.ps.clear(), s.id = 0, s.time = 0.0f;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
    ImGui::SliderFloat("##zoom", &s.zoom, 20.0f, 400.0f, "%.0f px/m", ImGuiSliderFlags_Logarithmic);
    if (s.motion != Motion::Standing) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        ImGui::SliderFloat("##speed", &s.speed, 0.5f, 40.0f, "%.1f m/s");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("%zu particles, %zu trail dots", s.ps.count(), s.trailDots);

    stepPreview(ImGui::GetIO().DeltaTime);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 size = ImGui::GetContentRegionAvail();
    if (size.x < 8.0f || size.y < 8.0f) return;
    ImGui::InvisibleButton("##canvas", size);
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) s.zoom = std::clamp(s.zoom * std::pow(1.15f, ImGui::GetIO().MouseWheel), 20.0f, 400.0f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(origin, {origin.x + size.x, origin.y + size.y}, IM_COL32(24, 26, 30, 255));
    dl->PushClipRect(origin, {origin.x + size.x, origin.y + size.y}, true);
    const ImVec2 centre{origin.x + size.x * 0.5f, origin.y + size.y * (s.view == View::Top ? 0.5f : 0.65f)};
    float depth = 0.0f;
    auto toScreen = [&](const glm::vec3& p) {
        const ImVec2 q = project(s.view, p, depth);
        return ImVec2(centre.x + q.x * s.zoom, centre.y + q.y * s.zoom);
    };
    for (int i = -6; i <= 6; ++i) { // the ground, a metre a line
        const ImU32 c = i == 0 ? IM_COL32(70, 74, 82, 255) : IM_COL32(44, 47, 53, 255);
        dl->AddLine(toScreen({float(i), 0, -6}), toScreen({float(i), 0, 6}), c);
        dl->AddLine(toScreen({-6, 0, float(i)}), toScreen({6, 0, float(i)}), c);
    }
    struct Dot {
        ImVec2 at;
        float size, depth;
        ImU32 colour;
    };
    std::vector<Dot> dots;
    s.trailDots = 0;
    s.ps.sprites(s.acc / kStep, [&](const ParticleSystem::Sprite& sp) {
        static const float kCover[] = {1.0f, 0.75f, 0.5f, 0.25f}; // the dither's share of pixels, as alpha
        const ImVec2 at = toScreen(sp.at);
        if (sp.trail) ++s.trailDots;
        const ImVec4 c{sp.colour.r, sp.colour.g, sp.colour.b, kCover[std::clamp(sp.level, 0, 3)]};
        dots.push_back({at, std::max(1.0f, sp.size * s.zoom), depth, ImGui::ColorConvertFloat4ToU32(c)});
    });
    s.dots = dots.size();
    std::sort(dots.begin(), dots.end(), [](const Dot& a, const Dot& b) { return a.depth < b.depth; }); // far first
    glm::vec3 at, velocity;
    dummyAt(s, s.time + s.acc, at, velocity);
    const ImVec2 d = toScreen(at), foot = toScreen({at.x, 0.0f, at.z});
    dl->AddLine(foot, d, IM_COL32(90, 90, 90, 255)); // its height above the ground
    for (const Dot& dot : dots) {
        const float h = dot.size * 0.5f;
        dl->AddRectFilled({dot.at.x - h, dot.at.y - h}, {dot.at.x + h, dot.at.y + h}, dot.colour);
    }
    dl->AddCircle(d, 4.0f, IM_COL32(255, 255, 255, 200));
    if (glm::length(velocity) > 1e-4f) dl->AddLine(d, toScreen(at + glm::normalize(velocity) * 0.5f), IM_COL32(255, 255, 255, 200)); // its heading
    dl->PopClipRect();
}

void listPanel() {
    State& s = st();
    if (ImGui::Button("New")) ImGui::OpenPopup("New effect"), s.newName.clear();
    ImGui::SameLine();
    ImGui::BeginDisabled(s.open.empty());
    if (ImGui::Button("Duplicate")) ImGui::OpenPopup("Duplicate effect"), s.newName = s.open + "_copy";
    if (ImGui::Button(s.dirty ? "Save*" : "Save")) {
        if (saveEffect(s.open, s.message)) s.dirty = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload")) {
        if (reloadEffect(s.open, s.message)) {
            const std::string name = s.open;
            openEffect(name);
        }
    }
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
        ImGui::SameLine();
        changed |= ImGui::ColorEdit4("##c", &g.keys[i].colour.r, ImGuiColorEditFlags_NoInputs);
        ImGui::SameLine();
        if (ImGui::SmallButton("x")) remove = i;
        ImGui::PopID();
    }
    if (remove >= 0) g.keys.erase(g.keys.begin() + remove), changed = true;
    if (ImGui::SmallButton("+ colour key")) {
        g.keys.push_back({g.keys.empty() ? 0.0f : 1.0f, g.keys.empty() ? glm::vec4(1.0f) : g.keys.back().colour});
        changed = true;
    }
    if (changed) std::stable_sort(g.keys.begin(), g.keys.end(), [](const Gradient::Key& a, const Gradient::Key& b) { return a.t < b.t; });
    return changed;
}

bool emitterFields(EmitterSpec& e) {
    bool c = false;
    c |= ImGui::InputText("Name", &e.name);
    if (ImGui::CollapsingHeader("Emission", ImGuiTreeNodeFlags_DefaultOpen)) {
        c |= ImGui::DragFloat("Rate /s", &e.rate, 0.5f, 0.0f, 2000.0f, "%.1f");
        c |= ImGui::DragInt("Burst", &e.burst, 0.2f, 0, 2000);
        int shape = static_cast<int>(e.shape);
        if (ImGui::Combo("Shape", &shape, kShapes, 3)) e.shape = static_cast<EmitShape>(shape), c = true;
        if (e.shape != EmitShape::Point) {
            c |= ImGui::DragFloat("Radius", &e.radius, 0.01f, 0.0f, 20.0f, "%.2f m");
            c |= ImGui::Checkbox(e.shape == EmitShape::Disc ? "Rim only" : "Surface only", &e.surface);
        }
    }
    if (ImGui::CollapsingHeader("Motion", ImGuiTreeNodeFlags_DefaultOpen)) {
        if (ImGui::DragFloat3("Direction", &e.direction.x, 0.02f, -1.0f, 1.0f, "%.2f")) c = true;
        ImGui::SetItemTooltip("In the effect's frame: +Z forward (its entity's heading), +Y up");
        c |= ImGui::SliderFloat("Spread", &e.spread, 0.0f, 180.0f, "%.1f deg");
        c |= range("Speed m/s", e.speedMin, e.speedMax, 0.05f, 0.0f, 200.0f);
        c |= ImGui::SliderFloat("Inherit", &e.inherit, 0.0f, 1.5f, "%.3f");
        c |= range("Orbit turns/s", e.orbitMin, e.orbitMax, 0.01f, -20.0f, 20.0f);
        c |= ImGui::DragFloat("Gravity", &e.gravity, 0.05f, -50.0f, 50.0f, "%.2f m/s2");
        c |= ImGui::DragFloat("Drag", &e.drag, 0.01f, 0.0f, 50.0f, "%.2f /s");
    }
    if (ImGui::CollapsingHeader("Life and look", ImGuiTreeNodeFlags_DefaultOpen)) {
        c |= range("Life s", e.lifeMin, e.lifeMax, 0.01f, 0.01f, 30.0f);
        c |= ImGui::DragFloat("Size", &e.size, 0.002f, 0.0f, 5.0f, "%.3f m");
        ImGui::TextDisabled("Size over life (double click: a key, right click: remove)");
        c |= sizeCurve(e.sizeCurve);
        ImGui::TextDisabled("Colour over life");
        c |= gradient(e.colour);
        c |= ImGui::SliderFloat("Fade from", &e.fadeFrom, 0.0f, 1.0f, "%.2f");
        ImGui::SetItemTooltip("The share of the life after which it dithers out (1: never)");
    }
    if (ImGui::CollapsingHeader("Trail", ImGuiTreeNodeFlags_DefaultOpen)) {
        c |= ImGui::DragFloat("Time", &e.trailTime, 0.01f, 0.0f, 5.0f, "%.2f s");
        if (e.trailTime > 0.0f) {
            c |= ImGui::DragFloat("Width", &e.trailSize, 0.002f, 0.0f, 2.0f, "%.3f m");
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
    changed |= ImGui::DragFloat("Duration", &s.edit.duration, 0.01f, 0.0f, 60.0f, "%.2f s");
    ImGui::SetItemTooltip("Seconds it emits once started (0: until stopped, or its entity goes)");
    ImGui::SeparatorText("Emitters");
    auto& ems = s.edit.emitters;
    for (int i = 0; i < static_cast<int>(ems.size()); ++i) {
        ImGui::PushID(i);
        if (ImGui::Selectable(ems[i].name.c_str(), s.emitter == i, 0, ImVec2(ImGui::GetFontSize() * 8.0f, 0))) s.emitter = i;
        ImGui::PopID();
        if (i + 1 < static_cast<int>(ems.size())) ImGui::SameLine();
    }
    if (ImGui::SmallButton("+ emitter")) ems.push_back(EmitterSpec{.name = std::format("emitter{}", ems.size() + 1)}), s.emitter = int(ems.size()) - 1, changed = true;
    if (!ems.empty()) {
        s.emitter = std::clamp(s.emitter, 0, static_cast<int>(ems.size()) - 1);
        ImGui::SameLine();
        if (ImGui::SmallButton("Duplicate")) {
            EmitterSpec copy = ems[s.emitter];
            copy.name += "_copy";
            ems.insert(ems.begin() + s.emitter + 1, copy), ++s.emitter, changed = true;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Remove")) ems.erase(ems.begin() + s.emitter), s.emitter = std::max(0, s.emitter - 1), changed = true;
    }
    if (!ems.empty()) {
        ImGui::Separator();
        ImGui::PushID(s.emitter);
        changed |= emitterFields(ems[s.emitter]);
        ImGui::PopID();
    }
    if (changed) apply();
}

void workspace(ImGuiViewport* vp, Renderer*) {
    if (!ImPlot::GetCurrentContext()) ImPlot::CreateContext();
    static bool checked = false;
    studioDock(vp, "studio_effects", checked, [](ImGuiID dock) {
        ImGuiID centre = dock;
        const ImGuiID left = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Left, 0.16f, nullptr, &centre);
        const ImGuiID right = ImGui::DockBuilderSplitNode(centre, ImGuiDir_Right, 0.34f, nullptr, &centre);
        ImGui::DockBuilderDockWindow("Effects###fx_list", left);
        ImGui::DockBuilderDockWindow("Preview###fx_preview", centre);
        ImGui::DockBuilderDockWindow("Effect###fx_props", right);
    });
    studioPanel("Effects###fx_list", listPanel);
    studioPanel("Preview###fx_preview", previewPanel, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    studioPanel("Effect###fx_props", effectPanel);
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
    if (!s.message.empty()) out += s.message + "\n";
    return out;
}

} // namespace

void registerEffectsEditor() {
    setStudioEffects({.workspace = workspace,
                      .hint = "Effects: edits apply live (the game's next use); Save writes assets/effects/<name>.json",
                      .describe = describe});
    console().addCommand("ed_effect", "ed_effect <name> [standing|circling|flying] [side|top|iso]: open an effect in the studio's Effects tab, and set its preview",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += describe());
                             openEffect(a[1]);
                             State& s = st();
                             for (std::size_t i = 2; i < a.size(); ++i) {
                                 if (a[i] == "standing") s.motion = Motion::Standing;
                                 else if (a[i] == "circling") s.motion = Motion::Circling;
                                 else if (a[i] == "flying") s.motion = Motion::Flying;
                                 else if (a[i] == "side") s.view = View::Side;
                                 else if (a[i] == "top") s.view = View::Top;
                                 else if (a[i] == "iso") s.view = View::Iso;
                             }
                             out += describe();
                         });
}

} // namespace dangine::particles
