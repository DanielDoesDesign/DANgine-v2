// The debug overlay (debug_draw.h): labels and badges as crisp text in the debug target (C2: the
// renderer's screen debug canvas, the engine's 2D batch), markers, r_debug_draw.
#include <dangine/debug_draw.h>

#include <dangine/app.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/renderer.h>

#include <cmath>
#include <format>

namespace dangine::debug {
namespace {

struct Mark {
    glm::vec3 at;
    std::string label;
};

struct State {
    std::vector<Label> labels;
    std::vector<Label> shown; // flushed: drawn by drawScreen this frame
    std::vector<Badge> badges, shownBadges;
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

void text(const glm::vec3& at, std::string_view t, const glm::vec4& color) { state().labels.push_back({at, std::string(t), color}); }

void badge(const glm::vec3& at, const std::vector<glm::vec4>& swatches, std::string_view t) {
    state().badges.push_back({at, swatches, std::string(t)});
}
const std::vector<Badge>& badges() { return state().badges; }

const std::vector<Label>& labels() { return state().labels; }
void clear() {
    draw::clear();
    state().labels.clear();
    state().badges.clear();
}

void flush(Renderer& r, const glm::mat4& viewProj) {
    State& s = state();
    for (const Mark& m : s.marks) {
        draw::cross(m.at, 0.3f, {{1.0f, 0.3f, 0.9f, 1.0f}});
        if (!m.label.empty()) text(m.at + glm::vec3(0, 0.45f, 0), m.label, {1.0f, 0.6f, 1.0f, 1.0f});
    }
    const bool on = !s.enabled || s.enabled->asBool();
    if (!on) draw::clear();
    s.lastSegments = draw::flush(r); // also frees last frame's meshes when off
    s.lastLabels = on ? s.labels.size() : 0;
    s.shown.clear();
    s.shownBadges.clear();
    if (on) {
        s.shown = std::move(s.labels);
        s.shownBadges = std::move(s.badges);
        s.viewProj = viewProj;
    }
    s.labels.clear();
    s.badges.clear();
}

void drawScreen(const Canvas2D& c, const glm::vec4& frame, float k) {
    State& s = state();
    if (s.shown.empty() && s.shownBadges.empty()) return;
    if (frame.z <= 0.0f || frame.w <= 0.0f) return;
    // Sizes in text pixels, times k (the text scale) on the full-resolution canvas.
    const float glyph = 7.0f * k;                 // a capital's height
    const float square = 5.0f * k, gap = 1.0f * k; // a badge's swatches
    const glm::vec4 shadow(0.0f, 0.0f, 0.0f, 0.78f);
    // A world point on the canvas; false behind the camera or outside its depth range.
    const auto place = [&](const glm::vec3& at, glm::vec2& out) {
        const glm::vec4 clip = s.viewProj * glm::vec4(at, 1.0f);
        if (clip.w <= 1e-4f) return false;
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        if (ndc.z < 0.0f || ndc.z > 1.0f) return false;
        out = {frame.x + (ndc.x * 0.5f + 0.5f) * frame.z, frame.y + (0.5f - ndc.y * 0.5f) * frame.w};
        return true;
    };
    // The badges: squares, then text, centred above their point.
    for (const Badge& b : s.shownBadges) {
        glm::vec2 p;
        if (!place(b.at, p)) continue;
        const float squares = b.swatches.empty() ? 0.0f : b.swatches.size() * (square + gap);
        const float textW = b.text.empty() ? 0.0f : textWidth(b.text) * k;
        float x = std::round(p.x - (squares + textW) * 0.5f);
        const float y = std::round(p.y - glyph - 2.0f * k);
        for (const glm::vec4& colour : b.swatches) {
            draw::screenRect(c, x, y + k, square, square, colour);
            draw::screenFrame(c, x, y + k, square, square, {0.0f, 0.0f, 0.0f, 0.86f}, k);
            x += square + gap;
        }
        if (!b.text.empty()) {
            draw::screenText(c, x + k, y + k, b.text, shadow, k);
            draw::screenText(c, x, y, b.text, {1.0f, 1.0f, 1.0f, 0.92f}, k);
        }
    }
    for (const Label& l : s.shown) {
        glm::vec2 p;
        if (!place(l.at, p)) continue;
        const float x = std::round(p.x - textWidth(l.text) * k * 0.5f), y = std::round(p.y - glyph * 0.5f);
        draw::screenText(c, x + k, y + k, l.text, {0.0f, 0.0f, 0.0f, shadow.a * l.color.a}, k);
        draw::screenText(c, x, y, l.text, l.color, k);
    }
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
