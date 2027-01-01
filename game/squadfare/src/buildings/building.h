#pragma once
// Squadfare's buildings (common/Building.gd and gameplay/buildings/): the Command, spawners, turrets
// and generators placed in a level ({"type": "command", "team": 1, "props": {...}}). Each is a
// prefab file (dangine/prefab_files.h), assets/prefabs/buildings/<kind>.json: a list of components. What
// those need beyond their values is added when one is made (finishBuilding, building.cpp): a collision box
// the player walks into and the mobs walk round, and its look. A kind with a BuildingVisual shows its model
// by damage (building_visual.h), one with shapes in building_parts.cpp those, any other a box tinted by team.
// A new kind is a new file.
// When one dies its box and cells go with it.
#include <dangine/math.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

// A building, on its entity and in its prefab file (assets/prefabs/buildings/<kind>.json): what every kind has.
// The rest of a kind is the other components in its file: Health, a TurretGun, Income, a Wreckable...
// The values are the source's BuildingData and PlaceableObject.
struct Building {
    glm::vec3 size{1.0f};     // its box in metres: width (x), height, depth (z); the source's collision boxes
    int cost = 0;             // team gems to build one (0: not built by players)
    int menuOrder = 0;        // its place in the build menu and the editor's list, low first
    bool requiresFlat = true; // placement wants level ground under it
    int footprint = 0;        // occupancy cells across (0: its box)
    std::string needsNear;    // placement wants a building of this kind within nearRange metres ("": anywhere; the extractor: gem_deposit)
    float nearRange = 0.0f;
    int power = 0;            // its team's power level (power.h): above 0 it produces (the generator), below 0 it uses
    // Set when one is made:
    std::string kind;         // "command", "spawner", "turret", "small_turret"...: its file's name
    int colliderTag = 0;      // its collision box (removed with it)
};
// Every kind, as its file has it, in menu order.
const std::vector<Building>& buildingKinds();

// The buildings' recipes alone, on `scene`'s prefabs: their look, params (team) and folder. Touches nothing
// else, so the studio's bench can have them too (editor/bench_prefabs.h). It starts the list: call it first.
void registerBuildingPrefabs(dangine::Scene& scene);
// The prefabs (registerBuildingPrefabs), the death clean-up, watches; probed bodies (mobs) treat a living
// building's box as a wall (the occupancy grid's blockedHook, chained). Before the combat module's
// own death subscriber (which destroys the dead), after the navigation set its own hook.
void registerBuildings(dangine::Scene& scene, dangine::Occupancy& occ);

// A building of `kind` standing at `at` (its base) for `team`; kNoEntity for an unknown kind.
dangine::EntityId placeBuilding(dangine::Scene& scene, std::string_view kind, const glm::vec3& at, int team);
// The one way a building joins a side: its Team, and its look in the team's colour (its team parts, its
// box, or its model washed with it). The level's entries and placeBuilding both go through it; a kind on a
// side with nothing team-coloured is warned about (building_parts.cpp: mark a part `team`).
void assignTeam(dangine::Scene& scene, dangine::EntityId building, int team);
// A kind's box (0 for an unknown kind), its gem cost (0: players do not build it), a team's colour.
glm::vec3 buildingSize(std::string_view kind);
int buildingCost(std::string_view kind);
bool buildingRequiresFlat(std::string_view kind); // PlaceableObject.requires_flat (Building::requiresFlat)
// PlaceableObject.footprint_size: the occupancy cells (0.5 m) across its square footprint, centred on
// its cell (Building::footprint; 0: the kind is not placeable in the source, its box is used).
int buildingFootprint(std::string_view kind);
glm::vec3 buildingTint(int team);

// The ground rectangle a building of that box covers standing at `at`.
dangine::math::Rect2 footprintOf(const Building& b, const glm::vec3& at);
// Metres from `p` to the building's box on the ground (0 inside): reach checks against a building.
float buildingDistance(const dangine::Scene& scene, dangine::EntityId building, const glm::vec3& p);
// Metres from `p` to a target on the ground: a building's box, else its position.
float targetDistance(const dangine::Scene& scene, dangine::EntityId target, const glm::vec3& p);
// A kind's name for players: "small_turret" -> "Small turret".
std::string buildingTitle(std::string_view kind);
// The kinds players build (a cost above 0), in menu order: the build menu's list.
std::vector<std::string> buildableKinds();
// A kind's power (power.h): produced above 0, used below 0.
int buildingPower(std::string_view kind);
// Heals `building` by `amount` up to its full health (the repair gun). A wreck (dead, Wreckable) comes
// back up at full health. False: nothing to heal (no Health, full, or dead and not a wreck).
bool repairBuilding(dangine::Scene& scene, dangine::EntityId building, int amount);
// Can the repair gun heal it: damaged, or a wreck.
bool repairable(const dangine::Scene& scene, dangine::EntityId building);

// The building of `kind` nearest `at` on the ground within `range` metres (its box), any team, living; kNoEntity: none.
dangine::EntityId buildingNear(const dangine::Scene& scene, std::string_view kind, const glm::vec3& at, float range);
// Placement's "near" rule for `kind` (Building::needsNear, nearRange) at `at`: "" when it holds,
// else why not ("needs a gem deposit within 2 m").
std::string whyNotNear(const dangine::Scene& scene, std::string_view kind, const glm::vec3& at);
// The living building of `kind` on `team`, or kNoEntity.
dangine::EntityId findBuilding(const dangine::Scene& scene, const std::string& kind, int team);

} // namespace squadfare
