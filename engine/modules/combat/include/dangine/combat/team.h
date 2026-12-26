#pragma once
// Teams and friendly fire: who may hurt whom. Mirrors Squadfare's team.gd: an entity without a Team
// always takes the full hit; enemies (two different teams, neither 0) always do; otherwise the hit
// is between allies (or involves team 0, "none") and the friendly-fire mode decides.
//
//   reg.add<Team>(e, {.id = 1});
//   const HitResult r = resolveHit(targetTeam, sourceTeam, friendlyFire());
#include <cstdint>

namespace dangine::combat {

// No Team component (on the target, or on whoever dealt the hit).
inline constexpr int kNoTeam = -1;

// The side an entity fights on. 0 is "none" (never anybody's enemy); 1, 2... are teams.
struct Team {
    int id = 0;
};

// How hits between allies land (cvar cb_friendly_fire: 0, 1, 2).
enum class FriendlyFire : std::uint8_t { None, KnockbackOnly, Full };
// What a hit does to its target.
enum class HitResult : std::uint8_t { Ignore, KnockbackOnly, Full };

// True when both have a team, neither is 0, and they differ.
bool isEnemy(int a, int b);

// What a hit from `sourceTeam` does to `targetTeam` (team ids, or kNoTeam for no Team component).
HitResult resolveHit(int targetTeam, int sourceTeam, FriendlyFire mode);

// The mode set by cvar cb_friendly_fire (Full until registerCombat has run).
FriendlyFire friendlyFire();

const char* hitResultName(HitResult r); // "ignore", "knockback", "full"

} // namespace dangine::combat
