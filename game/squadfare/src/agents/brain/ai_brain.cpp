#include "agents/brain/ai_brain.h"

#include "agents/brain/bot_callouts.h"
#include "agents/brain/bot_knowledge.h"
#include "agents/brain/bot_tuning.h"
#include "agents/brain/war_tree.h"
#include "buildings/actions.h"
#include "guns/gun_controller.h"
#include "agents/movement/move_actions.h"

#include <dangine/ai/brain.h>
#include <dangine/ai/decision_tree.h>
#include <dangine/console.h>
#include <dangine/data_tables.h>
#include <dangine/log.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/math.h>
#include <dangine/scene.h>
#include <dangine/sprites8/sprites8.h>

#include <array>
#include <vector>
#include <cmath>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
// ai_brain.gd's exports and player_perception.tscn's sphere.
constexpr float kRoamInterval = 1.0f, kMoveSpeedRadius = 3.0f, kShootRange = 5.0f, kShootRangeTolerance = 1.0f;
constexpr std::array<glm::vec2, 9> kWanderDirs{{{0, 0}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}}};

// What the brain keeps between ticks beyond the Blackboard: the wander's move and aim, the queue.
struct AiBrainState {
    glm::vec2 move{0.0f};   // world (x, z)
    float aimAngle = 0.0f, aimDistance = 0.0f;
    float wanderTimer = 0.0f;
    std::vector<BrainTask> tasks; // highest priority first (task_queue.gd)
    bool activated = false;       // the top task has been started (_active_task)
    BotGoal goal;                 // the war tree's last choice (war_tree.h)
    float thinkTimer = 0.0f;      // seconds to the next think
};

constexpr dangine::log::Channel kAiLog{"ai"};

// guns.csv's repair gun's slot (its fire mode "repair"); 6 when the table has none.
int repairSlot() {
    if (const DataTable* t = dataTable("guns"))
        for (int r = 0; r < t->rowCount(); ++r)
            if (t->getString(r, "fire") == "repair") return t->getInt(r, "slot");
    return 6;
}

const Occupancy* gOcc = nullptr;     // the level's, for building spots (setBotOccupancy)

// How close each job walks to its point before it stops (metres).
float arriveAt(const std::string& job) {
    if (job == "repair") return 2.5f;
    if (job == "heal teammate") return 3.0f; // it heals from the tuning's heal reach, walking on in
    if (job.starts_with("build")) return buildReach() - 1.5f;
    if (job == "push") return 8.0f;
    if (job == "defend") return 10.0f;
    return 4.0f; // retreat, save up: by the Command
}

constexpr float kArrival = 1.0f; // task_move_to_point.gd arrival_threshold_sq (1 m squared)

bool alive(Scene& scene, EntityId e) {
    const cb::Health* h = scene.registry.get<cb::Health>(e);
    return scene.registry.alive(e) && (!h || !h->dead);
}

// The obstacle ray (PerceptionSystem/ForwardRay): a bare RayCast3D, so Godot's default target, 1 m
// straight down from the agent's origin. It collides whenever the ground is within 1 m below, and
// every state jets while it does (request_jet = obstacle_ray.is_colliding()).
// The ForwardRay: 1 m ahead from the torso, the way the torso faces (the user: forward, not Godot's
// default straight down). Something in the way: the agent jets over it.
bool obstacleRay(const Scene& scene, EntityId e, const glm::vec3& feet) {
    constexpr float kTorso = 0.3f, kLength = 1.0f;
    const sprites8::Sprite8* s = scene.registry.get<sprites8::Sprite8>(e);
    const float yaw = s ? s->facingYaw : 0.0f; // math::viewYaw: 0 looks down -Z
    const glm::vec3 dir(-std::sin(yaw), 0.0f, -std::cos(yaw));
    RayHit hit;
    return scene.world.collision.raycast(feet + glm::vec3(0.0f, kTorso, 0.0f), dir, kLength, hit);
}

const char* taskTypeName(TaskType t) {
    switch (t) {
    case TaskType::Wander: return "wander";
    case TaskType::MoveToPoint: return "move_to_point";
    case TaskType::AttackTarget: return "attack_target";
    case TaskType::Retreat: return "retreat";
    case TaskType::RepairBase: return "repair_base";
    case TaskType::UpgradeSelf: return "upgrade_self";
    case TaskType::UpgradeBuilding: return "upgrade_building";
    case TaskType::GatherResources: return "gather_resources";
    }
    return "wander";
}

// Each task's is_complete().
bool taskComplete(Scene& scene, const BrainTask& t, const glm::vec3& from) {
    const Transform* other = t.target != kNoEntity ? scene.registry.get<Transform>(t.target) : nullptr;
    switch (t.type) {
    case TaskType::Wander: return t.duration > 0.0f && t.elapsed >= t.duration;
    case TaskType::MoveToPoint: return math::flatLength(t.point - from) * math::flatLength(t.point - from) <= kArrival;
    case TaskType::AttackTarget: return !other || !alive(scene, t.target);
    case TaskType::Retreat: return !other || glm::length(from - other->position) >= t.safeDistance;
    default: return true; // the stubs: "not yet implemented", popped next tick
    }
}

void setRandomWander(Brain& b, AiBrainState& s) {
    s.move = kWanderDirs[static_cast<std::size_t>(brainRandom(b) * kWanderDirs.size()) % kWanderDirs.size()];
    s.aimAngle = brainRandom(b) * 6.2831853f;
    s.aimDistance = 0.1f + brainRandom(b) * (kMoveSpeedRadius - 0.1f);
}
} // namespace

void pushTask(Scene& scene, EntityId agent, const BrainTask& task) {
    Registry& reg = scene.registry;
    if (!reg.has<AiBrainState>(agent)) reg.add<AiBrainState>(agent, {});
    std::vector<BrainTask>& q = reg.get<AiBrainState>(agent)->tasks;
    auto at = q.begin(); // task_queue.gd push: after every task of the same or higher priority
    while (at != q.end() && at->priority >= task.priority) ++at;
    const bool newTop = at == q.begin();
    q.insert(at, task);
    if (newTop) reg.get<AiBrainState>(agent)->activated = false;
}

void registerTaskCommands(Scene& scene) {
    Scene* sc = &scene;
    console().addCommand("sf_task", "sf_task <agent> wander [seconds] | move <x> <z> | attack <entity|player> | retreat <entity|player> [safe m] | repair | upgrade_self | upgrade_building | gather  [priority=]: push a brain task (ai_brain.gd push_task)",
        [sc](const Console::Args& a, std::string& out) {
            if (a.size() < 3) return void(out += "usage: sf_task <agent> <task> ...\n");
            const EntityId agent = static_cast<EntityId>(std::stoul(a[1]));
            const auto entity = [&](std::size_t i) { return a.size() > i ? (a[i] == "player" ? sc->playerEntity : static_cast<EntityId>(std::stoul(a[i]))) : kNoEntity; };
            const std::string& kind = a[2];
            BrainTask t;
            std::size_t next = 3;
            if (kind == "wander") { t.type = TaskType::Wander; if (a.size() > 3 && a[3].find('=') == std::string::npos) t.duration = std::stof(a[next++]); }
            else if (kind == "move" && a.size() > 4) { t.type = TaskType::MoveToPoint; t.point = {std::stof(a[3]), 0.0f, std::stof(a[4])}; next = 5; }
            else if (kind == "attack") { t.type = TaskType::AttackTarget; t.priority = 10; t.target = entity(3); next = 4; }
            else if (kind == "retreat") { t.type = TaskType::Retreat; t.priority = 8; t.target = entity(3); next = 4; if (a.size() > 4 && a[4].find('=') == std::string::npos) t.safeDistance = std::stof(a[next++]); }
            else if (kind == "repair") { t.type = TaskType::RepairBase; t.priority = 3; }
            else if (kind == "upgrade_self") { t.type = TaskType::UpgradeSelf; t.priority = 2; }
            else if (kind == "upgrade_building") { t.type = TaskType::UpgradeBuilding; t.priority = 2; }
            else if (kind == "gather") { t.type = TaskType::GatherResources; t.priority = 1; }
            else return void(out += "unknown task (or missing arguments)\n");
            for (std::size_t i = next; i < a.size(); ++i)
                if (a[i].rfind("priority=", 0) == 0) t.priority = std::stoi(a[i].substr(9));
            if (!sc->registry.has<Brain>(agent)) return void(out += "no brain on that entity\n");
            pushTask(*sc, agent, t);
            out += std::format("{} queued (priority {}), {} in the queue\n", taskTypeName(t.type), t.priority, sc->registry.get<AiBrainState>(agent)->tasks.size());
        });
}

void setBotOccupancy(const Occupancy* occ) { gOcc = occ; }

void registerAiBrain() {
    registerBotTuning(); // the bots' numbers, and the "ai" brain's tuning row for the studio's Brain tab
    registerBrain("ai", [](Agent& a, Brain& b, float dt) {
        Intent& in = a.intent();
        in = Intent{};
        if (Hurt* h = a.get<Hurt>()) h->age += dt; // bot_knowledge.h: the last hit's age
        if (a.has<Frozen>()) return;
        Scene& scene = a.scene();
        if (!alive(scene, a.id())) { // down until it respawns: no goal, no claim
            if (BotClaim* c = a.get<BotClaim>()) *c = BotClaim{};
            if (AiBrainState* st = a.get<AiBrainState>()) st->goal = BotGoal{}, st->thinkTimer = 0.0f;
            return;
        }
        if (!a.has<AiBrainState>()) a.add<AiBrainState>({});
        AiBrainState& s = *a.get<AiBrainState>();
        const glm::vec3 from = a.transform().position;

        // Think (the war tree, war_tree.h) every think_every (bot_tuning.h), or at once when the fight's target is gone.
        s.thinkTimer -= dt;
        if (s.goal.job == "fight" && !alive(scene, s.goal.target)) s.thinkTimer = 0.0f;
        if (s.thinkTimer <= 0.0f) {
            s.thinkTimer = botTuning().thinkEvery;
            while (!s.tasks.empty() && taskComplete(scene, s.tasks.front(), from)) { // _tick_queue: pop the finished
                s.tasks.erase(s.tasks.begin());
                s.activated = false;
            }
            const BotKnowledge k = knowBot(scene, a.id());
            Decision d;
            const BotGoal was = s.goal;
            s.goal = gOcc ? decideWar(scene, *gOcc, k, !s.tasks.empty(), was, d) : BotGoal{.job = "orders"};
            setDecision(b, d);
            if (s.goal.job != was.job) s.activated = false; // back to the queue: its top starts again
            if (!a.has<BotClaim>()) a.add<BotClaim>({});
            *a.get<BotClaim>() = BotClaim{.job = s.goal.job, .target = s.goal.target};
            b.board.target = s.goal.target;
            b.board.goal = s.goal.point;
            b.board.hasGoal = s.goal.hasPoint;
            setBrainState(b, s.goal.job);
        }
        const BotGoal& goal = s.goal;
        botCallout(a, goal, dt); // "ALLIED_AI_1: building a Turret" (bot_callouts.h)
        int slot = GunController{}.slot; // the disc launcher, unless the job wants the repair gun

        if (goal.job == "fight") { // _do_shoot_at
            if (const Transform* t = alive(scene, goal.target) ? scene.registry.get<Transform>(goal.target) : nullptr) {
                const glm::vec2 to(t->position.x - from.x, t->position.z - from.z);
                const float dist = glm::length(to);
                s.move = std::abs(dist - kShootRange) > kShootRangeTolerance && dist > 1e-4f ? to / dist : glm::vec2(0.0f);
                in.aim = t->position;
                in.hasAim = true;
                in.setAction(moveActions().shoot, true, false);
            } else {
                s.move = glm::vec2(0.0f);
            }
        } else if (goal.job != "orders") { // walk to the goal's point; there, hold (by the base: mill about)
            const glm::vec2 to(goal.point.x - from.x, goal.point.z - from.z);
            const float dist = glm::length(to);
            if (goal.hasPoint && dist > arriveAt(goal.job)) {
                s.move = to / dist;
            } else if (goal.job == "save up" || goal.job == "retreat") {
                s.wanderTimer -= dt;
                if (s.wanderTimer <= 0.0f) {
                    s.wanderTimer = kRoamInterval;
                    setRandomWander(b, s);
                }
            } else {
                s.move = glm::vec2(0.0f);
            }
            if (s.move != glm::vec2(0.0f)) s.aimAngle = std::atan2(s.move.y, s.move.x), s.aimDistance = 1.0f;
            in.aim = from + glm::vec3(std::cos(s.aimAngle), 0.0f, std::sin(s.aimAngle)) * s.aimDistance;
            in.hasAim = true;

            // There: the job's act (AI.md step 5).
            const bool there = !goal.hasPoint || dist <= arriveAt(goal.job);
            const Transform* target = goal.target != kNoEntity && alive(scene, goal.target) ? scene.registry.get<Transform>(goal.target) : nullptr;
            if (goal.job == "heal") { // the repair gun at its own feet: a hurt teammate or building there first, else itself
                slot = repairSlot();
                in.aim = from;
                in.setAction(moveActions().shoot, true, false);
            } else if (target && (goal.job == "repair" ? there : goal.job == "heal teammate" && dist <= botTuning().healReach)) {
                slot = repairSlot();
                in.aim = target->position;
                in.setAction(moveActions().shoot, true, false);
            } else if (goal.job.starts_with("build") && there && gOcc) { // as the player builds (actions.h)
                std::string why;
                if (build(scene, *gOcc, a.id(), goal.kind, goal.point, &why) == kNoEntity) kAiLog.debug("{}: could not build {}: {}", a.id(), goal.kind, why);
                s.thinkTimer = 0.0f; // built (or the spot is gone): think again
            } else if (goal.job == "push" && there && target) { // at the enemy's Command: fire on it
                in.aim = target->position;
                in.setAction(moveActions().shoot, true, false);
            }
        } else { // orders: the queue's top runs (sf_task)
            BrainTask* top = s.tasks.empty() ? nullptr : &s.tasks.front();
            if (!s.activated) { // _activate_task
                s.activated = true;
                if (!top || top->type == TaskType::Wander) setRandomWander(b, s);
            }
            if (top) top->elapsed += dt; // tick
            const Transform* other = top && top->target != kNoEntity ? scene.registry.get<Transform>(top->target) : nullptr;
            if (top && top->type == TaskType::MoveToPoint) { // _process_move_to_point (straight at it)
                const glm::vec2 to(top->point.x - from.x, top->point.z - from.z);
                s.move = glm::length(to) > 1e-4f ? glm::normalize(to) : glm::vec2(0.0f);
                s.aimAngle = std::atan2(s.move.y, s.move.x);
                s.aimDistance = 1.0f; // dir3.length() of a unit direction
            } else if (top && top->type == TaskType::AttackTarget && other) { // _process_attack_target: _do_shoot_at
                const glm::vec2 to(other->position.x - from.x, other->position.z - from.z);
                const float dist = glm::length(to);
                s.move = std::abs(dist - kShootRange) > kShootRangeTolerance && dist > 1e-4f ? to / dist : glm::vec2(0.0f);
                s.aimAngle = std::atan2(to.y, to.x);
                s.aimDistance = dist;
                in.setAction(moveActions().shoot, true, false);
            } else if (top && top->type == TaskType::Retreat && other) { // _process_retreat
                const glm::vec2 away(from.x - other->position.x, from.z - other->position.z);
                s.move = glm::length(away) > 1e-4f ? glm::normalize(away) : glm::vec2(0.0f);
                s.aimAngle = std::atan2(s.move.y, s.move.x);
            } else { // WANDER (and the stub tasks, popped next think)
                s.wanderTimer -= dt;
                if (s.wanderTimer <= 0.0f) {
                    s.wanderTimer = kRoamInterval;
                    setRandomWander(b, s);
                }
            }
            in.aim = from + glm::vec3(std::cos(s.aimAngle), 0.0f, std::sin(s.aimAngle)) * s.aimDistance; // set_aim_polar
            in.hasAim = true;
        }
        in.setAction(gunSlotAction(slot), false, true); // weapon_slot_requested: its GunController equips it
        in.move = s.move == glm::vec2(0.0f) ? glm::vec2(0.0f) : moveFromWorld(glm::normalize(s.move));
        in.setAction(moveActions().jet, obstacleRay(scene, a.id(), from), false); // request_jet
    });
}

} // namespace squadfare
