#include <dangine/combat/team.h>

#include "state.h"

#include <dangine/cvar.h>

namespace dangine::combat {

bool isEnemy(int a, int b) {
    if (a == kNoTeam || b == kNoTeam || a == 0 || b == 0) return false;
    return a != b;
}

HitResult resolveHit(int targetTeam, int sourceTeam, FriendlyFire mode) {
    if (targetTeam == kNoTeam || sourceTeam == kNoTeam) return HitResult::Full; // no team: always a full hit
    if (isEnemy(targetTeam, sourceTeam)) return HitResult::Full;
    switch (mode) { // allies (or team 0): the mode decides
    case FriendlyFire::None: return HitResult::Ignore;
    case FriendlyFire::KnockbackOnly: return HitResult::KnockbackOnly;
    case FriendlyFire::Full: return HitResult::Full;
    }
    return HitResult::Ignore;
}

FriendlyFire friendlyFire() {
    const CVar* v = detail::state().friendlyFire;
    if (!v) return FriendlyFire::Full;
    const int m = v->asInt();
    return m <= 0 ? FriendlyFire::None : m == 1 ? FriendlyFire::KnockbackOnly : FriendlyFire::Full;
}

const char* hitResultName(HitResult r) {
    switch (r) {
    case HitResult::Ignore: return "ignore";
    case HitResult::KnockbackOnly: return "knockback";
    case HitResult::Full: return "full";
    }
    return "?";
}

} // namespace dangine::combat
