#pragma once
// Squadfare's benchmark mobs (docs/engine/occupancy.md, "The benchmark"): probed bodies that hold
// an occupancy cell and wander with a placeholder brain, to measure many movers at once. The real
// mobs (prefabs, sprites, brains) come with later steps.
//
// Commands: sf_mobs <n> [awake] spawns n on random free cells of the level (awake: StayAwake);
// sf_mobs clear removes them; sf_mob x z [awake] spawns one at (x, z). Watch sf_mobs: how many.
#include <dangine/occupancy/occupancy.h>

#include <cstdint>

namespace squadfare {

// The placeholder brain: every few seconds a new heading at `speed`, or a pause.
struct Wander {
    std::uint32_t rng = 1; // its own random stream (xorshift), so runs repeat
    float timer = 0.0f;    // seconds to the next choice
    float speed = 1.5f;
};

// Commands and the watch (the game's init).
void registerMobs(dangine::Scene& scene, dangine::Occupancy& occ);

// One tick of the wanderers' choices (asleep ones skip it); the bodies move in probedBodySystem.
void wanderSystem(dangine::Scene& scene, float dt);

} // namespace squadfare
