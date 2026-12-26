#pragma once
// Stamina (stats/stamina.gd): running, dodging and the melee lunge spend it; it comes back after a pause.
#include <dangine/scene.h>

namespace squadfare {

struct MoveRules;

struct Stamina {
    float current = 100.0f, max = 100.0f;
    float regen = 15.0f, regenDelay = 1.0f;
    float runDrain = 10.0f, dodgeCost = 25.0f, meleeCost = 20.0f;
    float delay = 0.0f; // seconds until regeneration starts again

    bool depleted() const { return current <= 0.0f; }
    bool hasEnough(float cost) const { return current >= cost; }
    void drain(float amount) {
        current = current - amount > 0.0f ? current - amount : 0.0f;
        delay = regenDelay;
    }
};
Stamina staminaFrom(const MoveRules& rules);

// Regeneration, every tick.
void staminaSystem(dangine::Scene& scene, float dt);

} // namespace squadfare
