// Debug drawing (debug_draw.h): the shapes through draw.h, the labels as ImGui text over the frame.
#include <dangine/debug_draw.h>

#include <dangine/app.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/renderer.h>

#include <imgui.h>

#include <format>

namespace dangine::debug {
namespace {

struct Mark {
    glm::vec3 at;
    std::string label;
};

struct State {
    std::vector<Label> labels;
    std::vector<Label> shown; // flushed: drawn by drawLabels this frame
    glm::mat4 viewProj{1.0f};
    std::vector<Mark> marks; // dbg_mark
    std::size_t lastSegments = 0, lastLabels = 0;
    const CVar* enabled = nullptr;
};

State& state() {
    static State s;
    return s;
}

} // namespace

void line(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color) { draw::line(a, b, {color}); }
void box(const glm::vec3& mn, const glm::vec3& mx, const glm::vec4& c) { draw::box(mn, mx, {c}); }
void arrow(const glm::vec3& from, const glm::vec3& to, const glm::vec4& c) { draw::arrow(from, to, {c}); }
void cross(const glm::vec3& at, float size, const glm::vec4& c) { draw::cross(at, size, {c}); }
void circle(const glm::vec3& centre, float radius, const glm::vec4& c) { draw::circle(centre, radius, {c}); }

void text(const glm::vec3& at, std::string_view t, const glm::vec4& color) { state().labels.push_back({at, std::string(t), color}); }

const std::vector<Label>& labels() { return state().labels; }
void clear() {
    draw::clear();
    state().labels.clear();
}

void flush(Renderer& r, const glm::mat4& viewProj) {
    State& s = state();
    for (const Mark& m : s.marks) {
        cross(m.at, 0.3f, {1.0f, 0.3f, 0.9f, 1.0f});
        if (!m.label.empty()) text(m.at + glm::vec3(0, 0.45f, 0), m.label, {1.0f, 0.6f, 1.0f, 1.0f});
    }
    const bool on = !s.enabled || s.enabled->asBool();
    if (!on) draw::clear();
    s.lastSegments = draw::flush(r); // also frees last frame's meshes when off
    s.lastLabels = on ? s.labels.size() : 0;
    s.shown.clear();
    if (on) {
        s.shown = std::move(s.labels);
        s.viewProj = viewProj;
    }
    s.labels.clear();
}

void drawLabels() {
    State& s = state();
    if (s.shown.empty()) return;
    const ScreenRect frame = sceneRect(); // where the frame is shown, window pixels
    if (frame.w <= 0.0f || frame.h <= 0.0f) return;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->PushClipRect({frame.x, frame.y}, {frame.x + frame.w, frame.y + frame.h});
    for (const Label& l : s.shown) {
        const glm::vec4 clip = s.viewProj * glm::vec4(l.at, 1.0f);
        if (clip.w <= 1e-4f) continue; // behind the camera
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (ndc.z < 0.0f || ndc.z > 1.0f) continue;
        const ImVec2 size = ImGui::CalcTextSize(l.text.c_str());
        const float x = frame.x + (ndc.x * 0.5f + 0.5f) * frame.w - size.x * 0.5f;
        const float y = frame.y + (0.5f - ndc.y * 0.5f) * frame.h - size.y * 0.5f;
        const ImU32 shadow = IM_COL32(0, 0, 0, static_cast<int>(200 * l.color.a));
        dl->AddText({x + 1.0f, y + 1.0f}, shadow, l.text.c_str());
        dl->AddText({x, y}, ImGui::GetColorU32(ImVec4(l.color.r, l.color.g, l.color.b, l.color.a)), l.text.c_str());
    }
    dl->PopClipRect();
}

void registerDebugDraw() {
    State& s = state();
    s.enabled = cvars().add("r_debug_draw", "1", "debug drawing (lines, boxes, arrows, floating text) over the frame; 0 hides it");
    console().addCommand("dbg_mark", "dbg_mark x y z [label]: pin a debug marker in the world (until dbg_clear)",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 4) {
                                 out += "usage: dbg_mark x y z [label]\n";
                                 return;
                             }
                             Mark m{{std::stof(a[1]), std::stof(a[2]), std::stof(a[3])}, {}};
                             for (std::size_t i = 4; i < a.size(); ++i) m.label += (i > 4 ? " " : "") + a[i];
                             state().marks.push_back(m);
                             out += std::format("marker {} at {} {} {}\n", state().marks.size(), a[1], a[2], a[3]);
                         });
    console().addCommand("dbg_clear", "remove every dbg_mark marker", [](const Console::Args&, std::string& out) {
        out += std::format("{} markers removed\n", state().marks.size());
        state().marks.clear();
    });
    watch("dbg_lines", [] { return static_cast<double>(state().lastSegments); }, "debug-draw line segments the last frame drew (debug_draw.h)");
    watch("dbg_texts", [] { return static_cast<double>(state().lastLabels); }, "debug-draw floating texts the last frame drew");
    watch("dbg_marks", [] { return static_cast<double>(state().marks.size()); }, "dbg_mark markers pinned");
}

} // namespace dangine::debug
