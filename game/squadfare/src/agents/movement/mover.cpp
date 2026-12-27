#include "agents/movement/mover.h"

#include "agents/movement/jetpack.h"
#include "agents/movement/move_actions.h"
#include "agents/stats/stamina.h"

#include <dangine/math.h>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <algorithm>
#include <utility>
#include <cmath>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kEps = 1e-5f;

// Starts a dodge or a lunge: `dir` (world x, z, unit) at `speed` for `seconds`.
void startBurst(Mover& m, MoveState state, glm::vec2 dir, float speed, float seconds) {
    m.state = state;
    m.burst = dir * speed;
    m.burstLeft = seconds;
}

// One tick of a dodge or lunge: the thrust, the last tick scaled to the time left, so a burst
// covers exactly speed x duration.
void burstTick(Mover& m, PlayerInput& in, float dt) {
    in.move = glm::vec2(0.0f);
    in.run = false;
    in.thrust = m.burst * (std::min(m.burstLeft, dt) / dt);
    m.burstLeft -= dt;
    if (m.burstLeft <= kEps) {
        m.burstLeft = 0.0f;
        m.state = MoveState::Idle;
    }
}
} // namespace

const char* moveStateName(MoveState s) {
    switch (s) {
    case MoveState::Idle: return "idle";
    case MoveState::Walking: return "walking";
    case MoveState::Running: return "running";
    case MoveState::Dodge: return "dodge";
    case MoveState::Lunge: return "lunge";
    case MoveState::Knockback: return "knockback";
    }
    return "?";
}

void playerMoveTick(PlayerInput& in, const BodyState& body, const glm::vec3& position, Mover& m, Stamina* st, float dt) {
    const MoveActions& act = moveActions();
    const MoveRules& r = m.rules;
    in.thrust = glm::vec2(0.0f);
    m.cooldown = std::max(0.0f, m.cooldown - dt);
    const bool lunge = std::exchange(m.lungeQueued, false); // on_melee_triggered: not in knockback, a dodge or a lunge

    // Knockback owns the body until it ends (and cuts a dodge or lunge short).
    if (body.knockedBack) {
        m.state = MoveState::Knockback;
        m.burstLeft = 0.0f;
        in.move = glm::vec2(0.0f);
        in.run = false;
        return;
    }
    if (m.state == MoveState::Dodge || m.state == MoveState::Lunge) {
        burstTick(m, in, dt);
        return;
    }

    in.move = snap8(in.move);
    const bool moving = in.move != glm::vec2(0.0f);
    const glm::vec2 dir = moving ? glm::normalize(worldDirection(in.move, in.yaw)) : glm::vec2(0.0f);
    if (moving) m.facing = dir;
    in.run = in.run && moving && (!st || !st->depleted());
    if (in.run && st) st->drain(st->runDrain * dt);
    m.state = !moving ? MoveState::Idle : in.run ? MoveState::Running : MoveState::Walking;

    if (in.hit(act.dodge) && m.cooldown <= 0.0f && body.onGround && (!st || st->hasEnough(st->dodgeCost))) {
        // In the direction moved; standing still, backwards from the facing.
        startBurst(m, MoveState::Dodge, moving ? dir : -m.facing, r.dodgeSpeed, r.dodgeDuration);
        m.cooldown = r.dodgeCooldown;
        if (st) st->drain(st->dodgeCost);
        burstTick(m, in, dt);
    } else if (lunge && (!st || st->hasEnough(st->meleeCost))) {
        // Towards the aim point when there is one, else the facing.
        glm::vec2 to = m.facing;
        if (in.hasAim) {
            const glm::vec2 d(in.aim.x - position.x, in.aim.z - position.z);
            if (glm::dot(d, d) > kEps) to = glm::normalize(d);
        }
        startBurst(m, MoveState::Lunge, to, r.lungeSpeed, r.lungeDuration);
        if (st) st->drain(st->meleeCost);
        burstTick(m, in, dt);
    }
}

void mobMoveTick(PlayerInput& in, const glm::vec3& position, Mover& m) {
    in.thrust = glm::vec2(0.0f);
    in.move = snap8(in.move);
    const bool moving = in.move != glm::vec2(0.0f);
    if (moving) {
        m.facing = glm::normalize(worldDirection(in.move, in.yaw));
    } else if (in.hasAim) {
        const glm::vec2 d(in.aim.x - position.x, in.aim.z - position.z);
        if (glm::dot(d, d) > kEps) m.facing = glm::normalize(d);
    }
    if (moving) m.state = in.run ? MoveState::Running : MoveState::Walking;
    else m.state = in.holding(moveActions().melee) ? MoveState::Lunge : MoveState::Idle;
}

void registerMoverRules() {
    registerMovementRules("squadfare", [](Agent& a, float dt) {
        if (Mover* m = a.get<Mover>()) playerMoveTick(a.intent(), a.bodyState(), a.transform().position, *m, a.get<Stamina>(), dt);
        if (Jetpack* j = a.get<Jetpack>()) jetTick(a.intent(), *j, dt);
    });
    registerMovementRules("squadfare_mob", [](Agent& a, float) {
        Mover* m = a.get<Mover>();
        if (!m) return;
        mobMoveTick(a.intent(), a.transform().position, *m);
        a.transform().yawDeg = math::headingDeg(m->facing); // +z at 0
    });
}

} // namespace squadfare
