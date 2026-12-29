#pragma once
// Builds Squadfare's agents (factory/agent_factory.gd): an engine Agent (agent.h) with its slots wired
// for what it is. The engine holds the slots; this file decides what goes in them.
#include "agents/archetypes.h"
#include "agents/player_archetypes.h"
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

// An AdvancedAIAgent (agent_types/AdvancedAIAgent.tscn, made by BaseGameType.create_agent with
// ControlMode.AI): the player's movement (the "squadfare" rules on a character body), the player's
// weapons (all eight guns, slot 3 in hand) and three-piece look, the "ai" brain, health from the
// player archetype, on `team`, named `name` (ALLIED_AI_n / ENEMY_AI_n), standing at `feet`.
dangine::EntityId spawnAiAgent(dangine::Scene& scene, const MoveRules& rules, const PlayerArchetype& archetype, int team,
                               const std::string& name, const glm::vec3& feet);
// The player archetype's stats on an agent (create_player: the player is built from it too).
void applyPlayerArchetype(dangine::Scene& scene, dangine::EntityId e, const PlayerArchetype& archetype);

// A mob of `archetype` standing on the ground at (x, z), on the nearest free occupancy cell: a
// probed body (cheap, no physics shape), its brain, Navigation along `field` (a flow field: the allied
// Command's unless a spawner picks another), its melee weapon, health, the enemy team and its loot; a
// wave's mob stays awake far from the player. kNoEntity when the grid is full.
struct MobSpawn {
    std::string field = "command"; // the flow field it follows when nothing is in reach (spawner.h's kCommandField)
    bool stayAwake = false;
};
dangine::EntityId spawnMob(dangine::Scene& scene, dangine::Occupancy& occ, const MobArchetype& archetype, glm::vec2 at,
                           const MobSpawn& how = {});

// A benchmark mob (the "wander" brain, no sprite); awake: never sleeps. kNoEntity when the grid is full.
struct Wanderer {};
dangine::EntityId spawnWanderer(dangine::Scene& scene, dangine::Occupancy& occ, glm::vec2 at, bool awake);

} // namespace squadfare
