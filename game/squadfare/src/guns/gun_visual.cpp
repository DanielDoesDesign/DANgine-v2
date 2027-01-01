#include "guns/gun_visual.h"

#include <dangine/agent.h>
#include <dangine/core_systems.h>
#include <dangine/math.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/sprites8/sprites8.h>

#include <glm/gtc/matrix_transform.hpp>

namespace squadfare {

using namespace dangine;

namespace {
// concept_player_visual.tscn: AttachmentRig/Hand's origin, in the rig (whose -Z is the body's front).
constexpr glm::vec3 kHand(0.12707755f, 0.50614583f, -0.15277693f);

// A point's frame in the model's space (Transform's order: yaw, pitch, roll).
glm::mat4 pointMatrix(const GunPoint& p) {
    Transform t;
    t.position = p.position, t.yawDeg = p.yawDeg, t.pitchDeg = p.pitchDeg, t.rollDeg = p.rollDeg;
    return modelMatrix(t);
}
} // namespace

glm::mat4 heldGunMatrix(const Scene& scene, EntityId owner, const GunSpec& gun, float headingDeg, float pitchDeg) {
    const Registry& reg = scene.registry;
    const Transform* body = reg.get<Transform>(owner);
    if (!body) return glm::mat4(1.0f);
    // The rig turns with the body's facing (visual_system.gd: agent.rotation.y, eight ways).
    const sprites8::Sprite8* s = reg.get<sprites8::Sprite8>(owner);
    const float rigYaw = s ? s->facingYaw : 0.0f;
    Transform hand;
    hand.position = body->position + glm::vec3(glm::rotate(glm::mat4(1.0f), rigYaw, {0, 1, 0}) * glm::vec4(kHand, 1.0f));
    hand.yawDeg = headingDeg;
    hand.pitchDeg = -pitchDeg; // _update_pitch: hand.rotation.x = -pitch
    // The hand holds the grip: the model placed so its grip point (at the gun's scale) lands on the hand.
    return modelMatrix(hand) * glm::scale(glm::mat4(1.0f), glm::vec3(gun.scale)) * glm::inverse(pointMatrix(gun.grip));
}

MuzzleFrame muzzleFrame(const glm::mat4& gunMatrix, const GunSpec& gun) {
    const glm::mat4 m = gunMatrix * pointMatrix(gun.muzzle);
    MuzzleFrame f;
    f.at = glm::vec3(m[3]);
    if (const glm::vec3 z(m[2]); glm::dot(z, z) > 0.0f) f.forward = glm::normalize(z);
    if (const glm::vec3 y(m[1]); glm::dot(y, y) > 0.0f) f.up = glm::normalize(y);
    return f;
}

void poseHeldGun(Scene& scene, EntityId owner, HeldGun& held, const GunSpec* active, float pitchDeg) {
    Registry& reg = scene.registry;
    if (held.hand != kNoEntity && !reg.alive(held.hand)) held = {}; // gone with a level
    if (owner == kNoEntity || !reg.alive(owner)) return;

    const std::string model = active ? active->model : std::string();
    if (model != held.shown) { // _disable_weapon the old, _enable_weapon the new
        if (held.hand != kNoEntity) reg.destroy(held.hand), held.hand = kNoEntity;
        held.shown = model;
        const ModelAsset* asset = model.empty() || !scene.renderer ? nullptr : scene.assets.model(*scene.renderer, model);
        if (asset) {
            held.hand = reg.create();
            reg.add<Transform>(held.hand, {});
            reg.add<ModelVisual>(held.hand, {.model = asset});
            attachChild(scene, owner, held.hand);
        }
    }
    if (held.hand == kNoEntity) return;

    const Transform* body = reg.get<Transform>(owner);
    if (!body || !active) return;
    // The hand's yaw follows the aim (its world heading; +Z is the gun's front), its pitch the arm's.
    const sprites8::Sprite8* s = reg.get<sprites8::Sprite8>(owner);
    float heading = glm::degrees(s ? s->facingYaw : 0.0f) + 180.0f; // no aim: along the body
    if (const Intent* in = reg.get<Intent>(owner); in && in->hasAim && math::flatLength(in->aim - body->position) > 0.01f)
        heading = math::headingDeg(in->aim - body->position);
    // As a child of the agent: local = inverse(the agent's world) x the gun's world.
    Transform& local = *reg.get<Transform>(held.hand);
    local = poseFromMatrix(glm::inverse(worldTransform(scene, owner)) * heldGunMatrix(scene, owner, *active, heading, pitchDeg));
}

} // namespace squadfare
