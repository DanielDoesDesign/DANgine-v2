#pragma once
// Squadfare's agent slots for the Agents tab's makeup (dangine/editor/composition.h), laid out as the
// source's agent.tscn (docs/diagrams/source_agent.md), one list: its nine slots, the nodes every agent
// has (Intent, Team, Inventory) and those its type adds (Respawn, LootSpawner). Each names the port's
// components that fill it, in its own colour, and the source scene it stands for.
#include <dangine/registry.h>

#include <string>

namespace squadfare {

void registerAgentSlots(); // once
// Which of the source's agent types (PlayerAgent, AdvancedAIAgent, BasicEnemyAgent) `e` is built as.
std::string agentTypeName(const dangine::Registry& reg, dangine::EntityId e);

} // namespace squadfare
