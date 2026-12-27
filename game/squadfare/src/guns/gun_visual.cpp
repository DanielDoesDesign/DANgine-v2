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
} // namespace

void GunVisual::update(Scene& scene, const GunSpec* active, float pitchDeg) {
    Registry& reg = scene.registry;
    const EntityId owner = scene.playerEntity;
    if (owner_ != owner || (hand_ != kNoEntity && !reg.alive(hand_))) { // a new level: a new player
        hand_ = kNoEntity;
        owner_ = owner;
        shown_.clear();
    }
    if (owner == kNoEntity || !reg.alive(owner)) return;

    const std::string model = active ? active->model : std::string();
    if (model != shown_) { // _disable_weapon the old, _enable_weapon the new
        if (hand_ != kNoEntity) reg.destroy(hand_), hand_ = kNoEntity;
        shown_ = model;
        const ModelAsset* asset = model.empty() || !scene.renderer ? nullptr : scene.assets.model(*scene.renderer, model);
        if (asset) {
            hand_ = reg.create();
            reg.add<Transform>(hand_, {});
            reg.add<ModelVisual>(hand_, {.model = asset});
            attachChild(scene, owner, hand_);
        }
    }
    if (hand_ == kNoEntity) return;

    // The rig turns with the body's facing (visual_system.gd: agent.rotation.y, eight ways).
    const Transform* body = reg.get<Transform>(owner);
    const sprites8::Sprite8* s = reg.get<sprites8::Sprite8>(owner);
    if (!body) return;
    const float rigYaw = s ? s->facingYaw : 0.0f;
    const glm::vec3 handAt = body->position + glm::vec3(glm::rotate(glm::mat4(1.0f), rigYaw, {0, 1, 0}) * glm::vec4(kHand, 1.0f));
    // The hand's yaw follows the aim (its world heading; +Z is the gun's front), its pitch the arm's.
    float heading = glm::degrees(rigYaw) + 180.0f; // no aim: along the body
    if (const Intent* in = reg.get<Intent>(owner); in && in->hasAim && math::flatLength(in->aim - body->position) > 0.01f)
        heading = math::headingDeg(in->aim - body->position);
    Transform world;
    world.position = handAt;
    world.yawDeg = heading;
    world.pitchDeg = -pitchDeg; // _update_pitch: hand.rotation.x = -pitch
    // As a child of the player: local = inverse(the player's world) x the hand's world.
    Transform& local = *reg.get<Transform>(hand_);
    local = poseFromMatrix(glm::inverse(worldTransform(scene, owner)) * modelMatrix(world));
}

} // namespace squadfare
