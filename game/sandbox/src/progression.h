#pragma once
// Player progression: experience from kills (and later quests) raises the player from level 1
// to 5. Each level adds max HP and hits harder. Monsters carry a Bounty, scaled by their Level.
#include "game_context.h"

#include <string_view>

inline constexpr int kMaxPlayerLevel = 5;

// Total XP needed to reach `level` (1 -> 0).
int xpForLevel(int level);

// Adds XP to the player and handles level-ups (HUD banner, more max HP, full heal).
void giveXp(GameContext& ctx, int amount, std::string_view reason);

// Multiplier on the player's weapon damage from their level.
float playerDamageScale(const GameContext& ctx);

// Fraction of the way from this level to the next (1 at max level), for the HUD bar.
float levelProgress(const Experience& e);
