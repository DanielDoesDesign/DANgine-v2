#include "agents/brain/ai_brain.h"

#include "agents/movement/move_actions.h"

#include <dangine/ai/brain.h>
#include <dangine/console.h>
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
constexpr float kDetectRadius = 20.0f;
constexpr std::array<glm::vec2, 9> kWanderDirs{{{0, 0}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}}};

// What the brain keeps between ticks beyond the Blackboard: the wander's move and aim, the queue.
struct AiBrainState {
    glm::vec2 move{0.0f};   // world (x, z)
    float aimAngle = 0.0f, aimDistance = 0.0f;
    float wanderTimer = 0.0f;
    std::vector<BrainTask> tasks; // highest priority first (task_queue.gd)
    bool activated = false;       // the top task has been started (_active_task)
};

constexpr float kArrival = 1.0f; // task_move_to_point.gd arrival_threshold_sq (1 m squared)

bool alive(Scene& scene, EntityId e) {
    const cb::Health* h = scene.registry.get<cb::Health>(e);
    return scene.registry.alive(e) && (!h || !h->dead);
}

// DetectOthers: the nearest living character-bodied agent of an enemy team within the sphere.
EntityId detect(Scene& scene, EntityId self, const glm::vec3& from, int team) {
    EntityId best = kNoEntity;
    float bestDist = kDetectRadius;
    scene.registry.each<AgentBody, cb::Team, Transform>([&](EntityId e, AgentBody&, cb::Team& t, Transform& tr) {
        if (e == self || !cb::isEnemy(team, t.id) || !alive(scene, e)) return;
        const float d = math::flatLength(tr.position - from);
        if (d <= bestDist) best = e, bestDist = d;
    });
    return best;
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

void registerAiBrain() {
    registerBrain("ai", [](Agent& a, Brain& b, float dt) {
        Intent& in = a.intent();
        in = Intent{};
        if (a.has<Frozen>()) return;
        Scene& scene = a.scene();
        if (!a.has<AiBrainState>()) a.add<AiBrainState>({});
        AiBrainState& s = *a.get<AiBrainState>();
        const glm::vec3 from = a.transform().position;
        const cb::Team* team = a.get<cb::Team>();

        // The perception: agro on the first enemy in the sphere; cleared when it leaves or dies.
        if (b.board.target != kNoEntity) {
            const Transform* t = scene.registry.get<Transform>(b.board.target);
            if (!t || !alive(scene, b.board.target) || math::flatLength(t->position - from) > kDetectRadius) {
                b.board.target = kNoEntity; // clear_agro: back to the queue
                s.activated = false;        // on_agro_cleared: the top task starts again
            }
        }
        if (b.board.target == kNoEntity) {
            if (const EntityId seen = detect(scene, a.id(), from, team ? team->id : cb::kNoTeam); seen != kNoEntity) {
                b.board.target = seen; // set_agro
                setBrainState(b, "agro");
            }
        }

        if (b.board.target != kNoEntity) { // _do_shoot_at
            const glm::vec3 target = scene.registry.get<Transform>(b.board.target)->position;
            const glm::vec2 to(target.x - from.x, target.z - from.z);
            const float dist = glm::length(to);
            s.move = std::abs(dist - kShootRange) > kShootRangeTolerance && dist > 1e-4f ? to / dist : glm::vec2(0.0f);
            in.aim = target;
            in.hasAim = true;
            in.setAction(moveActions().shoot, true, false);
        } else { // _tick_queue: pop the finished, start the new top, run its state
            while (!s.tasks.empty() && taskComplete(scene, s.tasks.front(), from)) {
                s.tasks.erase(s.tasks.begin());
                s.activated = false;
            }
            BrainTask* top = s.tasks.empty() ? nullptr : &s.tasks.front();
            if (!s.activated) { // _activate_task
                s.activated = true;
                if (!top || top->type == TaskType::Wander) setRandomWander(b, s);
                setBrainState(b, top ? taskTypeName(top->type) : "wander");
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
            } else { // WANDER (and the stub tasks, popped next tick)
                s.wanderTimer -= dt;
                if (s.wanderTimer <= 0.0f) {
                    s.wanderTimer = kRoamInterval;
                    setRandomWander(b, s);
                }
            }
            in.aim = from + glm::vec3(std::cos(s.aimAngle), 0.0f, std::sin(s.aimAngle)) * s.aimDistance; // set_aim_polar
            in.hasAim = true;
        }
        in.move = s.move == glm::vec2(0.0f) ? glm::vec2(0.0f) : moveFromWorld(glm::normalize(s.move));
        in.setAction(moveActions().jet, obstacleRay(scene, a.id(), from), false); // request_jet
    });
}

} // namespace squadfare
