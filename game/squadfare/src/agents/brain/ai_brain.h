#pragma once
// The AdvancedAIAgent's brain (brain/ai_brain.gd over brain_base.gd), the brain type "ai":
//   - AGRO: the perception's DetectOthers sphere (player_perception.tscn, 20 m) sees an enemy agent
//     (another character-bodied agent of an enemy team; mobs are not bodies it detects) and the
//     brain holds shoot_range 5 m +- 1 m from it, aims at it and holds the trigger (_do_shoot_at).
//     It lets go when the target leaves the sphere or dies (clear_agro).
//   - WANDER, the fallback of an empty task queue: every roam_interval (1 s) a random one of the nine
//     WANDER_DIRS (standing still among them), aimed a random way 0.1..3 m out.
//   - The task queue (brain/tasks/): when not in agro, the highest-priority task runs and is popped
//     once complete. Wander (for `duration` s, 0 for ever), move to a point (straight at it, done
//     within 1 m: the source asks its navmesh agent), attack a target (as agro, until it dies),
//     retreat from one (until `safeDistance` away). The repair, upgrade and gather tasks are the
//     source's stubs: popped at once. Nothing in the source pushes tasks (GOAP will); the console's
//     sf_task does.
//   - The jet: every state holds it while the obstacle ray hits: 1 m ahead from the torso, the way the
//     torso faces (the user's answer to PARKED 13; Godot's default pointed it straight down).
// A Frozen agent (the countdown, team_game.gd set_frozen) wants nothing.
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <glm/vec3.hpp>

namespace squadfare {

enum class TaskType { Wander, MoveToPoint, AttackTarget, Retreat, RepairBase, UpgradeSelf, UpgradeBuilding, GatherResources };

// One BrainTask (brain_task.gd and its subclasses' fields).
struct BrainTask {
    TaskType type = TaskType::Wander;
    int priority = 0;
    glm::vec3 point{0.0f};                     // MoveToPoint's target_position, GatherResources' point
    dangine::EntityId target = dangine::kNoEntity; // AttackTarget's target, Retreat's retreat_from
    float safeDistance = 15.0f;                // Retreat
    float duration = 0.0f;                     // Wander (0: for ever)
    float elapsed = 0.0f;
};

// brain.push_task: into the agent's queue by priority (the AI brain's agents).
void pushTask(dangine::Scene& scene, dangine::EntityId agent, const BrainTask& task);

// An agent held still (TeamGame: from READY until the match starts).
struct Frozen {};

void registerAiBrain();
// The level's occupancy, for the war tree's building spots (LevelState; nullptr: the bots only follow orders).
void setBotOccupancy(const dangine::Occupancy* occ);
// The console's sf_task.
void registerTaskCommands(dangine::Scene& scene);

} // namespace squadfare
