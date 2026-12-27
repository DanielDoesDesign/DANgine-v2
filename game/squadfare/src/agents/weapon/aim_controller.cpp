#include "agents/weapon/aim_controller.h"

#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <array>
#include <cmath>

namespace squadfare {

using namespace dangine;

namespace {
CVar* g_tilt = nullptr;
CVar* g_radius = nullptr;
CVar* g_debug = nullptr;
constexpr float kGizmoRadius = 2.0f; // the player scene's CorrectedPlane radius
constexpr int kDirections = 8;
constexpr glm::vec4 kMagenta{0.934f, 0.001f, 0.939f, 1.0f}; // the source's aim line colour
constexpr glm::vec4 kMagentaFaint{0.934f, 0.001f, 0.939f, 0.5f};
} // namespace

void AimController::init() {
    CVarRegistry& cv = cvars();
    g_tilt = cv.add("sf_aim_tilt", "0.3", "Squadfare aim: the corrected plane's tilt toward the camera, a fraction of the camera's angle from straight down (0: flat at the body; the source's gamepad 0.3)");
    g_radius = cv.add("sf_aim_radius", "20", "Squadfare aim: the farthest the aim target goes from the body, metres");
    g_debug = cv.add("sf_aim_debug", "1", "Squadfare aim: draw the aim gizmo (the corrected plane's circle and directions, the aim line, the target)");
    watch("sf_aim_on", [this] { return valid_ ? 1.0 : 0.0; }, "Squadfare aim: 1 when the cursor gives an aim");
    watch("sf_aim_x", [this] { return target_.x; }, "Squadfare aim: the target, x");
    watch("sf_aim_z", [this] { return target_.z; }, "Squadfare aim: the target, z");
    watch("sf_aim_dist", [this] { return distance_; }, "Squadfare aim: the target's distance from the body, metres (capped at sf_aim_radius)");
    watch("sf_aim_deg", [this] { return glm::degrees(angle_); }, "Squadfare aim: the aim's angle in the xz plane, degrees (atan2(z, x))");
}

std::optional<glm::vec3> AimController::update(const std::optional<ViewRay>& ray, const glm::vec3& body, const Camera& camera) {
    valid_ = false;
    body_ = body;
    // The corrected plane: up, tilted toward the camera by the tilt's share of the camera's angle
    // from vertical (corrected_plane.gd: rotated about the camera's right).
    glm::vec3 back = -camera.forward(); // toward the camera
    const float fromUp = std::acos(std::clamp(glm::dot(glm::normalize(back), glm::vec3(0, 1, 0)), -1.0f, 1.0f));
    back.y = 0.0f;
    towardCamera_ = glm::length(back) > 1e-5f ? glm::normalize(back) : glm::vec3(0, 0, 1);
    const float a = std::clamp(g_tilt ? g_tilt->asFloat() : 0.3f, 0.0f, 1.0f) * fromUp;
    normal_ = std::cos(a) * glm::vec3(0, 1, 0) + std::sin(a) * towardCamera_;
    if (!ray) return std::nullopt;
    const float facing = glm::dot(ray->dir, normal_);
    if (std::abs(facing) < 1e-6f) return std::nullopt;
    const float t = glm::dot(body - ray->origin, normal_) / facing;
    if (t < 0.0f) return std::nullopt;
    hit_ = ray->origin + ray->dir * t;
    // Polar from the body, on the flat (AimController.apply_aim): the target keeps the body's height.
    const glm::vec2 local(hit_.x - body.x, hit_.z - body.z);
    angle_ = std::atan2(local.y, local.x);
    distance_ = std::min(glm::length(local), std::max(g_radius ? g_radius->asFloat() : 20.0f, 0.0f));
    target_ = body + glm::vec3(std::cos(angle_), 0.0f, std::sin(angle_)) * distance_;
    valid_ = true;
    return target_;
}

void AimController::drawDebug() const {
    if (!g_debug || !g_debug->asBool()) return;
    // The plane's frame: its x along the flat side to side, its z up the tilt.
    const glm::vec3 side = glm::normalize(glm::cross(normal_, towardCamera_));
    const glm::vec3 along = glm::normalize(glm::cross(side, normal_));
    const auto onPlane = [&](float angle, float r) { return body_ + (side * std::cos(angle) + along * std::sin(angle)) * r; };
    std::array<glm::vec3, 16> circle{};
    for (std::size_t i = 0; i < circle.size(); ++i) circle[i] = onPlane(glm::two_pi<float>() * static_cast<float>(i) / circle.size(), kGizmoRadius);
    draw::polyline(circle, {kMagentaFaint}, true);
    for (int i = 0; i < kDirections; ++i) { // the sector edges, between the eight facings
        const float angle = glm::two_pi<float>() * static_cast<float>(i) / kDirections + glm::pi<float>() / kDirections;
        draw::line(body_, onPlane(angle, kGizmoRadius), {kMagentaFaint, true});
    }
    if (!valid_) return;
    draw::line(body_, target_, {kMagenta});
    draw::cross(target_, 0.2f, {kMagenta});
}

} // namespace squadfare
