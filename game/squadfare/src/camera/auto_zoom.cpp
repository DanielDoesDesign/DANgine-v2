#include "camera/auto_zoom.h"

#include "agents/weapon/aim_controller.h"

#include <dangine/agent.h>
#include <dangine/components.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/scene.h>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>

#include <algorithm>
#include <cmath>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
// TexelatedCamera's exports.
constexpr float kStep = 0.5f;         // auto_zoom_step: the zoom snaps in multiples of this
constexpr float kMaxPullback = 1.0f;  // auto_zoom_max_pullback: levels out at full speed
constexpr float kSpeedScale = 4.0f;   // auto_zoom_speed_scale: the speed (m/s) of the full pullback
constexpr float kPadding = 0.85f;     // auto_zoom_padding: the share of the half frame the aim stays inside
} // namespace

void AutoZoom::init() {
    on_ = cvars().add("sf_auto_zoom", "0",
                      "Squadfare camera: the zoom pulls back with the possessed agent's speed and keeps its aim spot in frame (TexelatedCamera's auto zoom; the source's default off)");
    watch("sf_auto_zoom_manual", [this] { return manual_; }, "Squadfare camera: the zoom under the auto zoom's pulls (the keys')");
}

void AutoZoom::update(Scene& scene, pixelcam::PixelCamera& camera, float /*dt*/, bool possessed) {
    CVar* zoom = cvars().find("pc_zoom");
    if (!zoom || !possessed) { active_ = false; return; } // the background camera has the zoom
    if (!on_ || !on_->asBool()) {
        if (std::exchange(active_, false)) cvars().set("pc_zoom", std::format("{:.3f}", manual_)); // off: back to the keys' zoom
        return;
    }
    const glm::vec2 range = camera.zoomRange();
    if (!active_) active_ = true, manual_ = written_ = zoom->asFloat();
    manual_ = std::clamp(manual_ + zoom->asFloat() - written_, range.x, range.y); // the keys, the wheel, the editor

    // Influence 1: the speed pulls back.
    float speed = 0.0f;
    if (const BodyState* b = scene.registry.get<BodyState>(scene.playerEntity)) speed = glm::length(glm::vec2(b->velocity.x, b->velocity.z));
    const float velocityZoom = manual_ + std::clamp(speed / kSpeedScale, 0.0f, 1.0f) * kMaxPullback;

    // Influence 2: the aim spot kept in frame (flat distance against the half frame, as the source).
    float framingZoom = manual_;
    const AimController* aim = scene.registry.get<AimController>(scene.playerEntity);
    const Transform* body = scene.registry.get<Transform>(scene.playerEntity);
    const pixelcam::ZoomConfig& c = camera.config();
    if (aim && aim->valid && body) {
        const glm::vec3 diff = aim->target - body->position;
        const float dist = glm::length(glm::vec2(diff.x, diff.z));
        const float halfHeight = c.baseHeight * std::exp2(camera.zoom()) / c.texelsPerMetre * 0.5f * kPadding;
        if (dist > halfHeight && halfHeight > 0.0f) {
            const float needed = dist / kPadding * 2.0f; // metres high
            framingZoom = std::clamp(std::log2(needed * c.texelsPerMetre / c.baseHeight), range.x, range.y);
        }
    }

    // Whichever wants further out, snapped to the step; the pixel camera eases toward it.
    const float desired = std::clamp(std::round(std::max(velocityZoom, framingZoom) / kStep) * kStep, range.x, range.y);
    if (std::abs(desired - zoom->asFloat()) > 1e-4f) cvars().set("pc_zoom", std::format("{:.3f}", desired));
    written_ = zoom->asFloat();
}

} // namespace squadfare
