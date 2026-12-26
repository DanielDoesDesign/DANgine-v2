#pragma once
// Builds Squadfare's agents (factory/agent_factory.gd): an engine Agent (agent.h) with its slots wired
// for what it is. The engine holds the slots; this file decides what goes in them.
#include "agents/movement/move_rules.h"

#include <dangine/agent.h>

#include <string>

namespace squadfare {

// The player: the level's player entity made an agent with the keys as its controller, the
// "squadfare" rules (run, dodge, lunge, stamina, jetpack) on a character body, possessed by the
// local player, looking like `visual`.
dangine::Agent wirePlayer(dangine::Scene& scene, const MoveRules& rules, const std::string& visual);

} // namespace squadfare
