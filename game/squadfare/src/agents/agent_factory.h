#pragma once
// Builds Squadfare's agents (factory/agent_factory.gd): an engine Agent (agent.h) with its slots wired
// for what it is. The engine holds the slots; this file decides what goes in them.
#include "agents/archetypes.h"
#include "agents/movement/move_rules.h"

#include <dangine/agent.h>
#include <dangine/occupancy/occupancy.h>

#include <glm/vec2.hpp>
#include <string>

namespace squadfare {

// The player: the level's player entity made an agent with the keys as its controller, the
// "squadfare" rules (run, dodge, lunge, stamina, jetpack) on a character body, possessed by the
// local player, looking like `visual`.
dangine::Agent wirePlayer(dangine::Scene& scene, const MoveRules& rules, const std::string& visual);

// A mob of `archetype` standing on the ground at (x, z), on the nearest free occupancy cell: a
// probed body (cheap, no physics shape), its brain, Navigation towards the player's flow field, its
// melee weapon, health, the enemy team and its loot. kNoEntity when the grid is full.
dangine::EntityId spawnMob(dangine::Scene& scene, dangine::Occupancy& occ, const MobArchetype& archetype, glm::vec2 at);

// A benchmark mob (the "wander" brain, no sprite); awake: never sleeps. kNoEntity when the grid is full.
struct Wanderer {};
dangine::EntityId spawnWanderer(dangine::Scene& scene, dangine::Occupancy& occ, glm::vec2 at, bool awake);

} // namespace squadfare
