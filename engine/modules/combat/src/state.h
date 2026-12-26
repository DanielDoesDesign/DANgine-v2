#pragma once
// The module's shared state: defined weapons, subscribers, the friendly-fire cvar.
#include <dangine/combat/combat.h>

#include <map>
#include <string>
#include <vector>

namespace dangine {
struct CVar;
}

namespace dangine::combat::detail {

struct State {
    std::map<std::string, ProjectileSpec, std::less<>> projectiles;
    std::map<std::string, ExplosionSpec, std::less<>> explosions;
    std::vector<HitFn> hit, death;
    std::vector<ExplodeFn> exploded;
    std::vector<ImpactFn> impact;
    CombatStats stats;
    CVar* friendlyFire = nullptr;
};
State& state();

} // namespace dangine::combat::detail
