#include "agents/brain/melee_enemy_brain.h"

#include "agents/brain/ai_brain.h"
#include "agents/movement/move_actions.h"
#include "agents/perception/perception.h"
#include "buildings/building.h"
#include "navigation/tile_navigation.h"

#include <dangine/ai/brain.h>
#include <dangine/ai/navigation.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>

#include <glm/geometric.hpp>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kDetectRadius = 7.0f; // mob_perception.tscn's DetectOthers sphere: enemy agents are seen within it
const Occupancy* g_occ = nullptr;

// The move with the perception's say: separation added (a rush mob's at 30%), then round a held cell.
glm::vec2 perceive(Agent& a, MeleeEnemyTuning& t, glm::vec2 dir) {
    if (!g_occ) return dir;
    const glm::vec3 at = a.transform().position;
    const float strength = t.separationStrength * (t.rushTarget ? 0.3f : 1.0f);
    const glm::vec2 combined = dir + separation(*g_occ, a.scene(), a.id(), at, t.separationRadius, strength);
    const glm::vec2 move = glm::dot(combined, combined) > 0.0001f ? glm::normalize(combined) : dir;
    return resolveMovement(*g_occ, a.id(), at, move, t.rng);
}

// Moves towards a world direction (x, z), the intent's yaw 0.
void steer(Intent& in, glm::vec2 dir) {
    const float len = glm::length(dir);
    in.move = len > 1e-5f ? moveFromWorld(dir / len) : glm::vec2(0.0f);
}

bool alive(const Scene& scene, EntityId e) {
    const cb::Health* h = scene.registry.get<cb::Health>(e);
    return scene.registry.has<Transform>(e) && (!h || !h->dead);
}

float flatDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

// What it goes for, as the source's aggro (brain_base.gd, perception_system.gd, melee_enemy_brain.gd):
// - an enemy agent (the player, an AI agent; not another mob) that came within the detect radius,
//   kept until it leaves that radius (DetectOthers' body_exited) or dies;
// - else its field's target (the allied Command), once within the aggro radius of it, kept while it
//   stands (_tick_flow's set_agro(target_node));
// kNoEntity when neither: it follows its field again. A new agent does not take over a held target.
// The target's distance (a building's: to its face) in `dist`.
EntityId pickTarget(Scene& scene, const glm::vec3& from, int team, float aggroRadius, const std::string& field, EntityId current, float& dist) {
    const auto enemy = [&](EntityId e) {
        const cb::Team* t = scene.registry.get<cb::Team>(e);
        return alive(scene, e) && cb::isEnemy(t ? t->id : cb::kNoTeam, team);
    };
    const auto at = [&](EntityId e) { return scene.registry.get<Transform>(e)->position; };
    if (current != kNoEntity && enemy(current)) {
        const bool building = scene.registry.has<Building>(current);
        if (building || flatDistance(at(current), from) <= kDetectRadius) return dist = targetDistance(scene, current, from), current;
    }
    EntityId best = kNoEntity;
    float bestD = kDetectRadius;
    const auto consider = [&](EntityId e) {
        if (!enemy(e)) return;
        if (const float d = flatDistance(at(e), from); d <= bestD) best = e, bestD = d;
    };
    consider(scene.playerEntity);
    scene.registry.each<Brain>([&](EntityId e, Brain&) { // AI agents: an agent with a brain that is not a mob
        if (e != scene.playerEntity && !scene.registry.has<MeleeEnemyTuning>(e)) consider(e);
    });
    if (best == kNoEntity) {
        const EntityId goal = flowFieldTarget(scene, field);
        if (goal != kNoEntity && enemy(goal) && flatDistance(at(goal), from) <= aggroRadius) best = goal;
    }
    if (best != kNoEntity) dist = targetDistance(scene, best, from);
    return best;
}

void tickAggro(Agent& a, Brain& b, MeleeEnemyTuning& t, glm::vec2 toTarget, float dist, bool building, float dt) {
    if (dist <= t.attackRange) return setBrainState(b, "attack");
    const float len = glm::length(toTarget);
    if (len < 1e-4f) return;
    const glm::vec2 dir = toTarget / len;
    if (building) { // a building does not dodge: along the flow field round the terrain, the last metres straight
        const glm::vec3 nav = dist > 2.0f ? navigate(a) : glm::vec3(0.0f);
        return steer(a.intent(), nav != glm::vec3(0.0f) ? glm::vec2(nav.x, nav.z) : dir);
    }
    if (t.rushTarget) return steer(a.intent(), perceive(a, t, dir)); // mob_strategy.rush_target
    t.strafeTimer += dt;
    if (t.strafeTimer >= t.strafeFlipInterval) {
        t.strafeTimer = 0.0f;
        t.strafeRight = !t.strafeRight;
    }
    const glm::vec2 strafe(-dir.y, dir.x); // 90 degrees on the ground
    float fwd = t.forwardWeight, side = t.strafeWeight;
    if (dist < t.preferredRange * 1.5f) { // close: circle more, press less
        fwd *= 0.5f;
        side *= 1.5f;
    }
    const glm::vec2 move = dir * fwd + strafe * side * (t.strafeRight ? 1.0f : -1.0f);
    steer(a.intent(), perceive(a, t, glm::length(move) > 1e-5f ? glm::normalize(move) : move));
}

void tickAttack(Agent& a, Brain& b, const MeleeEnemyTuning& t, float dist) {
    if (dist > t.attackRange) return setBrainState(b, "aggro");
    const PlayerAction melee = moveActions().melee;
    a.intent().setAction(melee, true, true);
}
} // namespace

void registerMeleeEnemyBrain(Occupancy& occ) {
    g_occ = &occ;
    registerBrain("melee_enemy", [](Agent& a, Brain& b, float dt) {
        MeleeEnemyTuning* t = a.get<MeleeEnemyTuning>();
        Intent& in = a.intent();
        in = Intent{}; // decided fresh each tick
        if (!t || a.has<Frozen>()) return; // dying (common/death.h)
        Scene& scene = a.scene();
        const glm::vec3 from = a.transform().position;
        const cb::Team* team = a.get<cb::Team>();
        float dist = 0.0f;
        const Navigation* nav = a.get<Navigation>();
        b.board.target = pickTarget(scene, from, team ? team->id : cb::kNoTeam, t->aggroRadius, nav ? nav->target : std::string(), b.board.target, dist);
        const Transform* target = scene.registry.get<Transform>(b.board.target);
        if (!target) { // no target: along its flow field, tile by tile (back to it after a chase)
            setBrainState(b, "flow");
            b.board.hasGoal = false;
            const glm::vec3 nav = navigate(a);
            const glm::vec2 dir(nav.x, nav.z);
            steer(in, glm::dot(dir, dir) > 1e-8f ? perceive(a, *t, glm::normalize(dir)) : dir);
            return;
        }
        if (b.state.empty() || b.state == "flow") setBrainState(b, "aggro");
        b.board.goal = target->position;
        b.board.hasGoal = true;
        in.aim = target->position; // it faces its target when it stands
        in.hasAim = true;
        const glm::vec2 toTarget(target->position.x - from.x, target->position.z - from.z);
        if (b.state == "aggro") tickAggro(a, b, *t, toTarget, dist, scene.registry.has<Building>(b.board.target), dt);
        else if (b.state == "attack") tickAttack(a, b, *t, dist);
    });
}

} // namespace squadfare
