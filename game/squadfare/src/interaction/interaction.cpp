#include "interaction/interaction.h"

#include "ui/overlays/overlay_zoom.h"
#include "common/logging.h"

#include "agents/movement/move_actions.h"
#include "buildings/building_visual.h"
#include "buildings/power.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/core_systems.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/input.h>
#include <dangine/log.h>

#include <cmath>
#include <limits>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kDetectRadius = 0.46f, kDetectLift = 0.22858632f; // SphereShape3D_idet over the feet
constexpr float kCharW = 6.0f, kLineH = 12.0f;

glm::vec3 centreOf(const Transform& t, const Interactable& i) { return t.position + glm::vec3(0.0f, i.centre, 0.0f); }

// The detector's sphere overlaps the interactable's cylinder.
bool overlaps(const glm::vec3& sphere, const glm::vec3& centre, const Interactable& i) {
    const float dx = sphere.x - centre.x, dz = sphere.z - centre.z;
    const float flat = std::sqrt(dx * dx + dz * dz);
    const float outX = std::max(0.0f, flat - i.radius);
    const float outY = std::max(0.0f, std::abs(sphere.y - centre.y) - i.height * 0.5f);
    return outX * outX + outY * outY <= kDetectRadius * kDetectRadius;
}
} // namespace

void Interaction::init(Scene& scene) {
    scene_ = &scene;
    watch("sf_interact_focus", [this] { return focus_ == kNoEntity ? -1.0 : static_cast<double>(focus_); }, "Squadfare: the interactable in focus (-1 none)");
    watch("sf_interactions", [this] { return uses_; }, "Squadfare: interactions so far (E)");
    console().addCommand("sf_interact", "sf_interact: use the interactable in focus, as the interact key (E)", [this](const Console::Args&, std::string& out) {
        if (focus_ == kNoEntity) return void(out += "nothing in focus\n");
        use(*scene_);
        out += "used\n";
    });
}

void Interaction::update(Scene& scene, bool keyAllowed) {
    Registry& reg = scene.registry;
    const Transform* pt = scene.playerEntity != kNoEntity ? reg.get<Transform>(scene.playerEntity) : nullptr;
    if (!pt) {
        focus_ = last_ = kNoEntity;
        return;
    }
    const glm::vec3 sphere = pt->position + glm::vec3(0.0f, kDetectLift, 0.0f);
    // _update_closest_interactable over the overlapping ones.
    EntityId closest = kNoEntity;
    float best = std::numeric_limits<float>::max();
    bool lastInside = false;
    reg.each<Interactable, Transform>([&](EntityId e, Interactable& i, Transform& t) {
        // Building._transition_to_state: QUARTER_DAMAGED and DESTROYED disable the interaction.
        if (const cb::Health* h = reg.get<cb::Health>(e); h && (h->dead || buildingState(h->value, h->max) >= BuildingState::QuarterDamaged)) return;
        const glm::vec3 c = centreOf(t, i);
        if (!overlaps(sphere, c, i)) return;
        if (e == last_) lastInside = true;
        const glm::vec3 d = c - sphere;
        if (const float d2 = glm::dot(d, d); d2 < best) best = d2, closest = e;
    });
    if (!lastInside) last_ = kNoEntity; // _on_area_exited: the used one may take the focus again
    if (focus_ != kNoEntity && !reg.alive(focus_)) focus_ = kNoEntity;
    if (closest == kNoEntity) focus_ = kNoEntity;
    else if (closest != focus_ && closest != last_) focus_ = closest; // the last used waits until left

    if (focus_ != kNoEntity && keyAllowed)
        if (const PlayerInput* intent = localIntent(scene); intent && intent->hit(moveActions().interact)) use(scene);
}

void Interaction::use(Scene& scene) {
    const Interactable* i = scene.registry.get<Interactable>(focus_);
    if (!i) return;
    if (!powered(scene, focus_)) return void(kInteractionsLog.info("{}: low power", i->prompt)); // buildings/power.h
    kInteractionsLog.info("interacting with {}", i->prompt);
    if (onAction) onAction(scene, focus_, i->action);
    ++uses_;
    last_ = focus_; // last_interacted; the prompt goes (interactable_focus_exited)
    focus_ = kNoEntity;
}

void Interaction::drawPrompt(const Canvas2D& r, Scene& scene, const pixelcam::PixelCamera& camera) const {
    if (focus_ == kNoEntity) return;
    Registry& reg = scene.registry;
    const Interactable* i = reg.get<Interactable>(focus_);
    const Transform* t = reg.get<Transform>(focus_);
    if (!i || !t) return;
    const glm::vec3 at = shownTransform(reg, focus_, *t).position + glm::vec3(0.0f, i->promptLift, 0.0f);
    const pixelcam::ScreenAnchor a = overlayAnchor(camera, at); // sf_overlay_zoom
    if (!a.inFront) return;
    const float ts = overlayTextScale(camera, a), o = std::max(ts, 1.0f), fade = overlayFade(camera); // zoomed far out
    if (fade <= 0.0f) return;
    // PromptOverlay.tscn: a Label of 58 x 36 centred on the anchor, white, font 14. Low power: red, said so.
    const bool on = powered(scene, focus_);
    const std::string text = on ? i->prompt : i->prompt + " (low power)";
    const float x = a.at.x - static_cast<float>(text.size()) * kCharW * ts * 0.5f, y = a.at.y - (kLineH * 0.5f - 2.0f) * ts;
    for (const glm::vec2 d : {glm::vec2(-1, 0), glm::vec2(1, 0), glm::vec2(0, -1), glm::vec2(0, 1)})
        draw::screenText(r, x + d.x * o, y + d.y * o, text, {0.0f, 0.0f, 0.0f, fade}, ts);
    draw::screenText(r, x, y, text, on ? glm::vec4(1.0f, 1.0f, 1.0f, fade) : glm::vec4(1.0f, 0.35f, 0.3f, fade), ts);
}

} // namespace squadfare
