#pragma once
// A death (common/death.gd, agent.gd die()): an agent that respawns (the player, the AI agents:
// agents/respawn/respawn.h) is left to that. Another agent (a mob) plays its sprite's death action
// (one-shot), wants nothing more (Frozen), and is removed once the action has finished
// (_on_oneshot_animation_finished), or after 2 s (_on_death_cleanup's fallback). Anything else (a
// building) is removed at once, unless it is Wreckable: then it stays, dead, as a wreck.
#include <dangine/scene.h>

namespace squadfare {

// A dying agent's clock.
struct Dying {
    float time = 0.0f;     // since it died
    float finished = -1.0f; // when its death action reached its last frame (-1 not yet)
};

// Stays in the world when its Health reaches 0 (buildings.csv wreck: the generator), dead (no hits, no
// work) until repaired to full (repairBuilding, building.h) brings it back. docs/design/ECONOMY.md.
struct Wreckable {};

// Subscribes to the combat module's deaths. Register after anything that reads the body (death_drop).
void registerDeath();
// The fixed tick: removes the dying whose action is done.
void dyingSystem(dangine::Scene& scene, float dt);

} // namespace squadfare
