#pragma once
// Squadfare's economy: gold per team. Coins the player picks up go to the player's team; building
// costs it (placement.h). Every level starts each team with sf_start_gold.
#include <dangine/scene.h>

namespace squadfare {

// The coin pickups, the reset on each level load, console sf_gold, watch sf_gold.
void registerEconomy(dangine::Scene& scene);

int teamGold(int team);
void addGold(int team, int amount);
// Takes `amount` when the team has it; false (nothing taken) when it does not.
bool spendGold(int team, int amount);

} // namespace squadfare
