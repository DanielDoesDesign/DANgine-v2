#include "doors.h"

#include "components.h"
#include "hud.h"

#include <dangine/collision.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

using dangine::EntityId;

namespace {

int colliderTag(EntityId e) { return static_cast<int>(0x40000000u | e); } // one CollisionWorld tag per door

glm::vec3 rotY(float yawDeg, const glm::vec3& v) {
    return glm::vec3(glm::rotate(glm::mat4(1.0f), glm::radians(yawDeg), {0, 1, 0}) * glm::vec4(v, 0.0f));
}

// The model's bounds, scaled, placed at (pos, yaw): the shut door's collider.
dangine::AABB leafBox(const dangine::ModelAsset& m, const dangine::Transform& t, const glm::vec3& pos, float yaw) {
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 c((i & 1) ? m.obj.boundsMax.x : m.obj.boundsMin.x, (i & 2) ? m.obj.boundsMax.y : m.obj.boundsMin.y,
                          (i & 4) ? m.obj.boundsMax.z : m.obj.boundsMin.z);
        const glm::vec3 w = pos + rotY(yaw, c * t.scale);
        lo = glm::min(lo, w);
        hi = glm::max(hi, w);
    }
    return {lo, hi};
}

bool sameBox(const dangine::AABB& a, const dangine::AABB& b) {
    return glm::all(glm::lessThan(glm::abs(a.min - b.min), glm::vec3(1e-4f))) &&
           glm::all(glm::lessThan(glm::abs(a.max - b.max), glm::vec3(1e-4f)));
}

void dropCollider(GameContext& ctx, EntityId e, Door& d) {
    if (!d.collider) return;
    ctx.scene.world.collision.removeTagged(colliderTag(e));
    d.collider = false;
}

} // namespace

const char* doorStateName(Door::State s) {
    switch (s) {
    case Door::State::Closed: return "closed";
    case Door::State::Opening: return "opening";
    case Door::State::Open: return "open";
    case Door::State::Closing: return "closing";
    }
    return "?";
}

DoorUse doorUse(Door& d, const std::set<std::string>& flags) {
    if (d.state == Door::State::Open || d.state == Door::State::Opening) {
        d.state = Door::State::Closing;
        return DoorUse::Closing;
    }
    if (!d.flag.empty() && !flags.contains(d.flag)) return DoorUse::Locked;
    if (d.hold) return DoorUse::Held;
    d.state = Door::State::Opening;
    return DoorUse::Opening;
}

void doorStep(Door& d, float dt) {
    if (d.hold && (d.state == Door::State::Opening || d.state == Door::State::Open)) d.state = Door::State::Closing;
    if (d.state == Door::State::Opening) {
        d.amount = std::min(1.0f, d.amount + d.speed * dt);
        if (d.amount >= 1.0f) d.state = Door::State::Open;
    } else if (d.state == Door::State::Closing) {
        d.amount = std::max(0.0f, d.amount - d.speed * dt);
        if (d.amount <= 0.0f) d.state = Door::State::Closed;
    }
}

float doorAngle(const Door& d) {
    const float a = std::clamp(d.amount, 0.0f, 1.0f);
    return d.swing * a * a * (3.0f - 2.0f * a); // smoothstep: eases out of the frame and into the stop
}

void setupDoor(GameContext& ctx, EntityId e) {
    if (dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e)) t->scale = {1.37f, 2.4f, 0.17f}; // a crate, made a 1.2 x 2.1 m leaf
    ctx.scene.registry.add<Door>(e, {});
    ctx.scene.registry.add<dangine::Interactable>(e, {"Open the door", "door", 2.4f});
    // The collider (and Solid) comes on the first doorSystem tick, after any level scale.
}

std::string useDoor(GameContext& ctx, EntityId e) {
    Door* d = ctx.scene.registry.get<Door>(e);
    if (!d) return "nothing happens";
    switch (doorUse(*d, ctx.scene.flags)) {
    case DoorUse::Opening: return "door opening";
    case DoorUse::Closing: return "door closing";
    case DoorUse::Locked:
        ctx.hud->message(d->message.empty() ? "The door is locked." : d->message);
        return "door locked";
    case DoorUse::Held: ctx.hud->message("The door won't budge."); return "door held";
    }
    return "nothing happens";
}

void doorSystem(GameContext& ctx, float dt) {
    const dangine::Transform* pt = ctx.scene.registry.get<dangine::Transform>(ctx.scene.playerEntity);
    ctx.scene.registry.each<Door, dangine::Transform>([&](EntityId e, Door& d, dangine::Transform& t) {
        const dangine::ModelVisual* mv = ctx.scene.registry.get<dangine::ModelVisual>(e);
        if (!mv || !mv->model) return;
        // Shut and still: the Transform is the truth (the editor may have moved it).
        if (d.state == Door::State::Closed || !d.posed) {
            d.closedPos = t.position;
            d.closedYaw = t.yawDeg;
            d.posed = true;
        }
        doorStep(d, dt);
        if (dangine::Interactable* it = ctx.scene.registry.get<dangine::Interactable>(e)) {
            const bool opening = d.state == Door::State::Open || d.state == Door::State::Opening;
            it->prompt = opening ? "Close the door" : "Open the door";
        }
        // The leaf turns about its hinge, the model's -x edge.
        const glm::vec3 hinge = d.closedPos + rotY(d.closedYaw, {mv->model->obj.boundsMin.x * t.scale.x, 0.0f, 0.0f});
        const float yaw = d.closedYaw + doorAngle(d);
        t.position = hinge + rotY(yaw, {-mv->model->obj.boundsMin.x * t.scale.x, 0.0f, 0.0f});
        t.yawDeg = yaw;

        if (d.state != Door::State::Closed) {
            dropCollider(ctx, e, d);
            return;
        }
        const dangine::AABB box = leafBox(*mv->model, t, d.closedPos, d.closedYaw);
        if (d.collider && sameBox(box, d.box)) return;
        dropCollider(ctx, e, d);
        // Not onto someone standing in the doorway: wait until they step out.
        if (pt) {
            const dangine::AABB body{pt->position + glm::vec3(-0.35f, 0.0f, -0.35f), pt->position + glm::vec3(0.35f, 1.8f, 0.35f)};
            if (body.overlaps(box)) return;
        }
        ctx.scene.world.collision.addBox(box, colliderTag(e));
        d.box = box;
        d.collider = true;
        if (dangine::Solid* s = ctx.scene.registry.get<dangine::Solid>(e)) s->box = box;
        else ctx.scene.registry.add<dangine::Solid>(e, {box});
    });
}

int doorsOpen(GameContext& ctx) {
    int n = 0;
    ctx.scene.registry.each<Door>([&](EntityId, Door& d) { n += d.state == Door::State::Open || d.state == Door::State::Opening; });
    return n;
}
