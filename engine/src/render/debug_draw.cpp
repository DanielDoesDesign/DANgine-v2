// Debug drawing (debug_draw.h): a per-frame queue of segments and labels, drawn on the renderer's
// full-resolution overlay and as ImGui text over the frame.
#include <dangine/debug_draw.h>

#include <dangine/app.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/renderer.h>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

namespace dangine::debug {
namespace {

struct Mark {
    glm::vec3 at;
    std::string label;
};

struct State {
    std::vector<Segment> segments;
    std::vector<Label> labels;
    std::vector<Label> shown; // flushed: drawn by drawLabels this frame
    glm::mat4 viewProj{1.0f};
    std::vector<MeshHandle> meshes; // last frame's line meshes, freed at the next flush
    Renderer* owner = nullptr;
    std::vector<Mark> marks; // dbg_mark
    std::size_t lastSegments = 0, lastLabels = 0;
    const CVar* enabled = nullptr;
};

State& state() {
    static State s;
    return s;
}

} // namespace

void line(const glm::vec3& a, const glm::vec3& b, const glm::vec4& color) { state().segments.push_back({a, b, color}); }

void box(const glm::vec3& mn, const glm::vec3& mx, const glm::vec4& c) {
    const glm::vec3 p[8] = {{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mn.y, mx.z}, {mn.x, mn.y, mx.z},
                            {mn.x, mx.y, mn.z}, {mx.x, mx.y, mn.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}};
    for (int i = 0; i < 4; ++i) {
        line(p[i], p[(i + 1) % 4], c);         // bottom
        line(p[i + 4], p[(i + 1) % 4 + 4], c); // top
        line(p[i], p[i + 4], c);               // sides
    }
}

void arrow(const glm::vec3& from, const glm::vec3& to, const glm::vec4& c) {
    line(from, to, c);
    const glm::vec3 d = to - from;
    const float len = glm::length(d);
    if (len < 1e-5f) return;
    const glm::vec3 dir = d / len;
    // Two side vectors across the shaft; the head is four lines back from the tip.
    const glm::vec3 helper = std::abs(dir.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
    const glm::vec3 s1 = glm::normalize(glm::cross(dir, helper)), s2 = glm::cross(dir, s1);
    const float head = std::min(0.25f, len * 0.3f);
    const glm::vec3 base = to - dir * head;
    for (const glm::vec3& s : {s1, -s1, s2, -s2}) line(to, base + s * (head * 0.45f), c);
}

void cross(const glm::vec3& at, float size, const glm::vec4& c) {
    line(at - glm::vec3(size, 0, 0), at + glm::vec3(size, 0, 0), c);
    line(at - glm::vec3(0, size, 0), at + glm::vec3(0, size, 0), c);
    line(at - glm::vec3(0, 0, size), at + glm::vec3(0, 0, size), c);
}

void circle(const glm::vec3& centre, float radius, const glm::vec4& c) {
    constexpr int kSides = 24;
    for (int i = 0; i < kSides; ++i) {
        const float a0 = glm::two_pi<float>() * i / kSides, a1 = glm::two_pi<float>() * (i + 1) / kSides;
        line(centre + radius * glm::vec3(std::cos(a0), 0, std::sin(a0)),
             centre + radius * glm::vec3(std::cos(a1), 0, std::sin(a1)), c);
    }
}

void text(const glm::vec3& at, std::string_view t, const glm::vec4& color) { state().labels.push_back({at, std::string(t), color}); }

const std::vector<Segment>& segments() { return state().segments; }
const std::vector<Label>& labels() { return state().labels; }
void clear() {
    state().segments.clear();
    state().labels.clear();
}

void flush(Renderer& r, const glm::mat4& viewProj) {
    State& s = state();
    if (s.owner == &r)
        for (const MeshHandle m : s.meshes) r.destroyMesh(m); // drawn last frame, done with now
    s.meshes.clear();
    s.owner = &r;
    for (const Mark& m : s.marks) {
        cross(m.at, 0.3f, {1.0f, 0.3f, 0.9f, 1.0f});
        if (!m.label.empty()) text(m.at + glm::vec3(0, 0.45f, 0), m.label, {1.0f, 0.6f, 1.0f, 1.0f});
    }
    const bool on = !s.enabled || s.enabled->asBool();
    s.lastSegments = on ? s.segments.size() : 0;
    s.lastLabels = on ? s.labels.size() : 0;
    s.shown.clear();
    if (on) {
        // One line mesh per colour (the overlay's wire lines are one flat colour each).
        std::vector<Segment> sorted = std::move(s.segments);
        std::stable_sort(sorted.begin(), sorted.end(), [](const Segment& a, const Segment& b) {
            return std::tie(a.color.r, a.color.g, a.color.b, a.color.a) < std::tie(b.color.r, b.color.g, b.color.b, b.color.a);
        });
        for (std::size_t i = 0; i < sorted.size();) {
            MeshData md;
            md.lines = true;
            const glm::vec4 color = sorted[i].color;
            for (; i < sorted.size() && sorted[i].color == color; ++i) {
                const auto first = static_cast<std::uint32_t>(md.vertices.size());
                Vertex v{};
                v.position = sorted[i].a;
                md.vertices.push_back(v);
                v.position = sorted[i].b;
                md.vertices.push_back(v);
                md.indices.push_back(first);
                md.indices.push_back(first + 1);
            }
            if (const MeshHandle m = r.createMesh(md)) {
                r.drawOverlayWire(m, glm::mat4(1.0f), color, m);
                s.meshes.push_back(m);
            }
        }
        s.shown = std::move(s.labels);
        s.viewProj = viewProj;
    }
    s.segments.clear();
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
