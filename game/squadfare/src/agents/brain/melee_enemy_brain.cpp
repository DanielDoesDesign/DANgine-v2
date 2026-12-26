#include "agents/brain/melee_enemy_brain.h"

#include "agents/movement/move_actions.h"

#include <dangine/ai/brain.h>
#include <dangine/ai/navigation.h>

#include <glm/geometric.hpp>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kLeaveAggro = 1.5f; // times the aggro radius: beyond it, back to following the field

// Moves towards a world direction (x, z), the intent's yaw 0.
void steer(Intent& in, glm::vec2 dir) {
    const float len = glm::length(dir);
    in.move = len > 1e-5f ? moveFromWorld(dir / len) : glm::vec2(0.0f);
}

void tickFlow(Agent& a, Brain& b, const MeleeEnemyTuning& t, glm::vec2 toTarget, float dist) {
    const glm::vec3 nav = navigate(a);
    steer(a.intent(), nav != glm::vec3(0.0f) ? glm::vec2(nav.x, nav.z) : toTarget);
    if (dist <= t.aggroRadius) setBrainState(b, "aggro");
}

void tickAggro(Agent& a, Brain& b, MeleeEnemyTuning& t, glm::vec2 toTarget, float dist, float dt) {
    if (dist <= t.attackRange) return setBrainState(b, "attack");
    if (dist > t.aggroRadius * kLeaveAggro) return setBrainState(b, "flow");
    t.strafeTimer += dt;
    if (t.strafeTimer >= t.strafeFlipInterval) {
        t.strafeTimer = 0.0f;
        t.strafeRight = !t.strafeRight;
    }
    const glm::vec2 dir = toTarget / dist;
    const glm::vec2 strafe(-dir.y, dir.x); // 90 degrees on the ground
    float fwd = t.forwardWeight, side = t.strafeWeight;
    if (dist < t.preferredRange * 1.5f) { // close: circle more, press less
        fwd *= 0.5f;
        side *= 1.5f;
    }
    steer(a.intent(), dir * fwd + strafe * side * (t.strafeRight ? 1.0f : -1.0f));
}

void tickAttack(Agent& a, Brain& b, const MeleeEnemyTuning& t, float dist) {
    if (dist > t.attackRange) return setBrainState(b, "aggro");
    const PlayerAction melee = moveActions().melee;
    a.intent().setAction(melee, true, true);
}
} // namespace

void registerMeleeEnemyBrain() {
    registerBrain("melee_enemy", [](Agent& a, Brain& b, float dt) {
        MeleeEnemyTuning* t = a.get<MeleeEnemyTuning>();
        Intent& in = a.intent();
        in = Intent{}; // decided fresh each tick
        if (!t) return;
        if (b.state.empty()) setBrainState(b, "flow");
        Scene& scene = a.scene();
        b.board.target = scene.playerEntity;
        const Transform* target = scene.registry.get<Transform>(b.board.target);
        if (!target) return setBrainState(b, "flow");
        b.board.goal = target->position;
        b.board.hasGoal = true;
        in.aim = target->position; // it faces its target when it stands
        in.hasAim = true;

        const glm::vec3 from = a.transform().position;
        const glm::vec2 toTarget(target->position.x - from.x, target->position.z - from.z);
        const float dist = glm::length(toTarget);
        if (b.state == "flow") tickFlow(a, b, *t, toTarget, dist);
        else if (b.state == "aggro" && dist > 1e-4f) tickAggro(a, b, *t, toTarget, dist, dt);
        else if (b.state == "attack") tickAttack(a, b, *t, dist);
    });
}

} // namespace squadfare
