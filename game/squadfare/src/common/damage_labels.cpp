#include "common/damage_labels.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/dangine.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/scene.h>

#include "ui/overlays/overlay_zoom.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kRise = 0.6f, kTime = 0.75f; // metres up, seconds
}

void DamageLabels::init() {
    cb::onHit([this](Scene& s, const cb::Hit& h) {
        const Transform* t = s.registry.get<Transform>(h.target);
        const cb::Hurtbox* hb = s.registry.get<cb::Hurtbox>(h.target);
        if (t && hb && h.dealt > 0) numbers_.push_back({t->position + glm::vec3(0.0f, hb->height + 0.3f, 0.0f), h.dealt, 0.0f});
    });
}

void DamageLabels::update(float dt) {
    for (Number& n : numbers_) n.age += dt;
    std::erase_if(numbers_, [](const Number& n) { return n.age >= kTime; });
}

void DamageLabels::draw(const pixelcam::PixelCamera& camera, const Canvas2D& r) const {
    const float fade = overlayFade(camera); // zoomed far out
    if (fade <= 0.0f) return;
    for (const Number& n : numbers_) {
        const float k = std::clamp(n.age / kTime, 0.0f, 1.0f);
        const float rise = 1.0f - std::pow(1.0f - k, 4.0f); // ease-out quart, as the source's tween
        const pixelcam::ScreenAnchor a = overlayAnchor(camera, n.at + glm::vec3(0.0f, kRise * rise, 0.0f));
        if (!a.inFront) continue;
        const float ts = overlayTextScale(camera, a); // sf_overlay_zoom
        const glm::vec2 p = a.at;
        const std::string text = std::to_string(n.value);
        const float x = p.x - textWidth(text) * ts * 0.5f, shadow = std::max(ts, 1.0f);
        r.drawText(x + shadow, p.y + shadow, text, {0.0f, 0.0f, 0.0f, fade}, ts);
        r.drawText(x, p.y, text, {1.0f, 0.35f, 0.3f, fade}, ts);
    }
}

} // namespace squadfare
