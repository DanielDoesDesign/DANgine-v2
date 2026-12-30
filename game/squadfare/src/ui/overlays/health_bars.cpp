#include "ui/overlays/health_bars.h"

#include "ui/overlays/overlay_zoom.h"
#include "common/death.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/scene_node.h>

#include <algorithm>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kCharW = 6.0f, kLineH = 12.0f;
// Godot's default theme: ProgressBar background and fill.
const glm::vec4 kGodotBack(0.1f, 0.1f, 0.1f, 0.3f), kGodotFill(1.0f, 1.0f, 1.0f, 0.4f);
// WaveHealthOverlay.tscn's styles.
const glm::vec4 kWaveBack(0.0f, 0.0f, 0.0f, 1.0f), kWaveFill(0.16862746f, 0.7137255f, 0.16862746f, 1.0f);
const glm::vec4 kText(1.0f, 1.0f, 1.0f, 1.0f), kOutline(0.0f, 0.0f, 0.0f, 1.0f);

int g_drawn = 0;

bool hiddenChain(const Registry& reg, EntityId e) {
    for (int depth = 0; e != kNoEntity && depth < 16; ++depth) {
        if (reg.has<Hidden>(e)) return true;
        const SceneNode* n = reg.get<SceneNode>(e);
        e = n ? n->parent : kNoEntity;
    }
    return false;
}

glm::vec4 faded(glm::vec4 c, float fade) { return {c.r, c.g, c.b, c.a * fade}; }

// The label: white with a black outline (theme_override_constants/outline_size), centred in a box.
// `ts`: the text's scale (overlayTextScale).
void label(const Canvas2D& r, float cx, float cy, const std::string& text, float ts, float fade) {
    const float x = cx - static_cast<float>(text.size()) * kCharW * ts * 0.5f, y = cy - (kLineH * 0.5f - 2.0f) * ts;
    const float o = std::max(ts, 1.0f); // the outline, a text pixel wide
    for (const glm::vec2 d : {glm::vec2(-1, 0), glm::vec2(1, 0), glm::vec2(0, -1), glm::vec2(0, 1)})
        draw::screenText(r, x + d.x * o, y + d.y * o, text, faded(kOutline, fade), ts);
    draw::screenText(r, x, y, text, faded(kText, fade), ts);
}

// A ProgressBar from (x0, y0) to (x1, y1) in texels from the anchor.
void bar(const Canvas2D& r, const pixelcam::ScreenAnchor& a, float x0, float y0, float x1, float y1, float t, glm::vec4 back, glm::vec4 fill,
         float fade) {
    back.a *= fade, fill.a *= fade;
    const float s = a.scale, x = a.at.x + x0 * s, y = a.at.y + y0 * s, w = (x1 - x0) * s, h = std::max((y1 - y0) * s, 1.0f);
    draw::screenRect(r, x, y, w, h, back);
    if (t > 0.0f) draw::screenRect(r, x, y, w * std::clamp(t, 0.0f, 1.0f), h, fill);
}
} // namespace

std::optional<HealthBarStyle> healthBarStyle(std::string_view name) {
    if (name == "health") return HealthBarStyle::Health;
    if (name == "building") return HealthBarStyle::Building;
    if (name == "wave") return HealthBarStyle::Wave;
    return std::nullopt;
}

void registerHealthBars() {
    watch("sf_health_bars", [] { return g_drawn; }, "Squadfare: health bars drawn last frame (ui/overlays/health_bars.h)");
}

void drawHealthBars(const Canvas2D& r, Scene& scene, const pixelcam::PixelCamera& camera) {
    Registry& reg = scene.registry;
    int drawn = 0;
    const glm::vec2 canvas = camera.screenCanvas();
    const float fade = overlayFade(camera); // zoomed far out
    if (fade <= 0.0f) return void(g_drawn = 0);
    reg.each<HealthBar, cb::Health, Transform>([&](EntityId e, HealthBar& hb, cb::Health& h, Transform& t) {
        if ((h.dead && !reg.has<Wreckable>(e)) || hiddenChain(reg, e)) return; // a wreck's bar shows its repair
        const glm::vec3 at = shownTransform(reg, e, t).position + glm::vec3(0.0f, hb.lift, 0.0f);
        const pixelcam::ScreenAnchor a = overlayAnchor(camera, at); // sf_overlay_zoom
        const float ts = overlayTextScale(camera, a);
        const float reach = 100.0f * a.scale; // the widest bar's half plus its label
        if (!a.inFront || a.at.x < -reach || a.at.y < -reach || a.at.x > canvas.x + reach || a.at.y > canvas.y + reach) return;
        const float frac = h.max > 0 ? static_cast<float>(h.value) / static_cast<float>(h.max) : 0.0f;
        const std::string value = std::format("{} / {}", h.value, h.max); // "%s / %s" of the ints
        switch (hb.style) {
        case HealthBarStyle::Health: // bar (-50, -4) to (50, 0); label (-52, -15) to (-18, -2)
            bar(r, a, -50.0f, -4.0f, 50.0f, 0.0f, frac, kGodotBack, kGodotFill, fade);
            label(r, a.at.x - 35.0f * a.scale, a.at.y - 8.5f * a.scale, value, ts, fade);
            break;
        case HealthBarStyle::Building: // bar (-80, -16) to (80, 0), label across it
            bar(r, a, -80.0f, -16.0f, 80.0f, 0.0f, frac, kGodotBack, kGodotFill, fade);
            label(r, a.at.x, a.at.y - 8.0f * a.scale, value, ts, fade);
            break;
        case HealthBarStyle::Wave: // bar (-10, -1) to (10, 0); its label is transparent
            bar(r, a, -10.0f, -1.0f, 10.0f, 0.0f, frac, kWaveBack, kWaveFill, fade);
            break;
        }
        ++drawn;
    });
    g_drawn = drawn;
}

} // namespace squadfare
