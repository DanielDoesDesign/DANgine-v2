#include "agents/stats/stamina.h"

#include "agents/movement/move_rules.h"

#include <algorithm>

namespace squadfare {

using namespace dangine;

Stamina staminaFrom(const MoveRules& r) {
    Stamina s;
    s.current = s.max = r.stamina;
    s.regen = r.staminaRegen;
    s.regenDelay = r.staminaRegenDelay;
    s.runDrain = r.staminaRunDrain;
    s.dodgeCost = r.staminaDodgeCost;
    s.meleeCost = r.staminaMeleeCost;
    return s;
}

void staminaSystem(Scene& scene, float dt) {
    scene.registry.each<Stamina>([&](EntityId, Stamina& s) {
        if (s.delay > 0.0f) { // stamina.gd: the tick that counts the delay down does not regenerate
            s.delay -= dt;
            return;
        }
        s.current = std::min(s.current + s.regen * dt, s.max);
    });
}

} // namespace squadfare
