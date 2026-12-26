#pragma once
// Dungeon gates: a stone gateway into one dungeon, and beside it a wall panel with physical
// buttons (aim and press E) that set how the run will be: danger, size, monsters, and whether
// the layout is the usual one or new every time. A lamp on the panel shows the danger. The
// gate itself (E) enters with those settings; leaving the dungeon brings you back here.
#include "game_context.h"

#include <string>

// A gate for `level` (assets/maps/<level>.json) against a south-facing... any wall: its back
// on the wall at z = wallZ, facing -z (north), centred at x. Spawn "gate_<level>" is in front.
void spawnDungeonGate(GameContext& ctx, const std::string& level, float x, float wallZ);
// Interact with a gate button or gate (actions "gate_set" / "gate_enter"); returns what happened.
std::string useGate(GameContext& ctx, dangine::EntityId focus);
// Buttons spring back after a press.
void gateSystem(GameContext& ctx, float dt);
