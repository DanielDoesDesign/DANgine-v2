#pragma once
// Squadfare's buildings (common/Building.gd and gameplay/buildings/): the Command, spawners, turrets
// and generators placed in a level ({"type": "command", "team": 1, "props": {...}}). Each is a
// prefab with a team, Health and a hurtbox (dangine_combat), a collision box the player walks into,
// and a footprint the mobs walk round. The kinds are assets/data/buildings.csv: a kind with a model
// shows it by damage (building_visual.h); one without is a blockout box tinted by team.
// When one dies its box and cells go with it.
#include <dangine/math.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

// A building kind: assets/data/buildings.csv (the source's BuildingData and its scene's shapes:
// commandBuilding.tscn, spawner.tscn, turret.tscn, generator.tscn).
struct BuildingKind {
    std::string name;
    glm::vec3 size{1.0f}; // metres (the source's collision boxes)
    int health = 100;     // the source's Health
    int cost = 0;         // gold to build one (0: not built by players)
    std::array<std::string, 4> models; // by BuildingState (building_visual.h); none: the blockout box
    float modelScale = 1.0f, modelLift = 0.0f;
    std::string healthBar; // the HealthBarBroadcaster's overlay (health_bars.h): health, building, or none
    float healthBarLift = 0.0f; // its HealthOverlayPosition (the generator's PromptOverlayPosition), metres
    bool requiresFlat = true;   // PlaceableObject.requires_flat: placement wants level ground under it
    int footprint = 0;          // PlaceableObject.footprint_size: occupancy cells across (0: its box)
    int income = 0;             // gold it pays its team every incomeEvery seconds while it stands (0: none; income.h)
    float incomeEvery = 0.0f;
};
// The kinds, in the table's order.
const std::vector<BuildingKind>& buildingKinds();

struct Building {
    std::string kind;     // "command", "spawner", "turret", "small_turret", "generator", "inventory_station"
    glm::vec3 size{1.0f}; // the box: width (x), height, depth (z)
    int colliderTag = 0;  // its collision box (removed with it)
};

// The prefabs, their params (team), the death clean-up, watches; probed bodies (mobs) treat a living
// building's box as a wall (the occupancy grid's blockedHook, chained). Before the combat module's
// own death subscriber (which destroys the dead), after the navigation set its own hook.
void registerBuildings(dangine::Scene& scene, dangine::Occupancy& occ);

// A building of `kind` standing at `at` (its base) for `team`; kNoEntity for an unknown kind.
dangine::EntityId placeBuilding(dangine::Scene& scene, std::string_view kind, const glm::vec3& at, int team);
// A kind's box (0 for an unknown kind), its gold cost (0: players do not build it), a team's colour.
glm::vec3 buildingSize(std::string_view kind);
int buildingCost(std::string_view kind);
bool buildingRequiresFlat(std::string_view kind); // PlaceableObject.requires_flat (buildings.csv requires_flat)
// PlaceableObject.footprint_size: the occupancy cells (0.5 m) across its square footprint, centred on
// its cell (buildings.csv footprint; 0: the kind is not placeable in the source, its box is used).
int buildingFootprint(std::string_view kind);
glm::vec3 buildingTint(int team);

// The ground rectangle a building of that box covers standing at `at`.
dangine::math::Rect2 footprintOf(const Building& b, const glm::vec3& at);
// Metres from `p` to the building's box on the ground (0 inside): reach checks against a building.
float buildingDistance(const dangine::Scene& scene, dangine::EntityId building, const glm::vec3& p);
// Metres from `p` to a target on the ground: a building's box, else its position.
float targetDistance(const dangine::Scene& scene, dangine::EntityId target, const glm::vec3& p);
// The living building of `kind` on `team`, or kNoEntity.
dangine::EntityId findBuilding(const dangine::Scene& scene, const std::string& kind, int team);

} // namespace squadfare
