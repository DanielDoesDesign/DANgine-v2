#pragma once
// Squadfare's economy (docs/design/ECONOMY.md): gems per team, the one team resource. Buildings cost
// the team's gems (placement.h); extractors bring them in (income.h). Coins are not the team's: an agent
// keeps the coins it picks up in its own Inventory. Every level starts each team with sf_start_gems.
#include <dangine/scene.h>

namespace squadfare {

// The reset on each level load, console sf_gems, watches sf_gems and sf_coins (the player's own).
void registerEconomy(dangine::Scene& scene);

int teamGems(int team);
void addGems(int team, int amount);
// Takes `amount` when the team has it; false (nothing taken) when it does not.
bool spendGems(int team, int amount);

} // namespace squadfare
