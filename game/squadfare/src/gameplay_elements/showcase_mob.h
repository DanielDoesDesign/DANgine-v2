#pragma once
// Mobs on display (the showcase level): the prefab "showcase_mob" with the param `archetype` (a
// mob archetype id) and `team` (1 the player's, the default; 2 enemies). The level entity is a marker; the mob itself (spawnMob) is made by the system next to
// it, given the "showcase" brain, no melee weapon (it swings at nothing) and kept awake. Its brain
// drives its animation as in play: about five seconds each of standing, walking one way (the next of
// the eight each time) and attacking. Its feet stay on the marker as if walled in: the body moves by
// the intent each tick and is put back after it.
#include <dangine/registry.h>

#include <glm/vec3.hpp>

#include <string>

namespace dangine {
struct Scene;
class Occupancy;
} // namespace dangine

namespace squadfare {

struct ShowcaseMob {
    std::string archetype;                // a mob archetype id
    int team = 1;                         // its side (common/team.h): the player's unless the level says
    dangine::EntityId mob = dangine::kNoEntity; // the mob made for it
};

// The prefab, its `archetype` param (a dropdown of the mobs table's ids) and the "Showcase" folder.
void registerShowcaseMobs(dangine::Scene& scene);
// The "showcase" brain.
void registerShowcaseBrain();
// Each tick after the bodies moved: makes a marker's mob when it has none, puts each mob back on its
// marker.
void showcaseMobSystem(dangine::Scene& scene, dangine::Occupancy& occ);

} // namespace squadfare
