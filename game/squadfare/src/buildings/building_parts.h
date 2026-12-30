#pragma once
// The buildings' looks from their source scenes' shapes (BoxMesh, SphereMesh, CapsuleMesh,
// CylinderMesh, CSG): each shape a child node with a Draw3D primitive (engine primitives.h), at the
// scene's place, turn and colour, times the scale the maps instance it at (both maps agree; the
// exporter does not carry it). Shapes with no colour in the source (Godot's white) take the team's.
//   spawner            spawner.tscn: the box, its doorway (a subtracted box: drawn as a dark panel),
//                      the hemisphere on top
//   generator          generator.tscn: the box and sphere (the team's colour), six capsules (x3, instanced at x0.5)
//   turret             turret.tscn: the base box, the ring and two barrels (x2); it does not shoot
//   small_turret       small_turret.tscn: the base box, and on its Pivot (which turns to the target:
//                      a BuildingPivot child, turret.h) the head sphere and the barrel
//   inventory_station  intStation.tscn: the base (the team's colour) and the glowing glass column (instanced at x1.5)
//   flag_stand         flag_stand.tscn: the disc in the team's colour (a building since 2026-12-30)
//   gem_deposit        not in the source: a rock and three cut crystals (prim::faceted), docs/design/ECONOMY.md
#include <dangine/prefabs.h>
#include <dangine/registry.h>

#include <glm/vec3.hpp>

#include <string_view>

namespace dangine {
struct Scene;
}

namespace squadfare {

// The child the turning parts hang on (a source scene's Pivot node), turned by its owner.
struct BuildingPivot {};
// The building's pivot child (kNoEntity: none).
dangine::EntityId buildingPivot(const dangine::Scene& scene, dangine::EntityId building);

// Adds the kind's parts under `building` (its Transform at scale 1). False: no parts for that kind.
bool addBuildingParts(dangine::Scene& scene, dangine::EntityId building, std::string_view kind, const glm::vec3& teamColour);
// The kind's parts as a prefab look (the editor's ghost and thumbnails; no parts: none), the parts
// that take the team's colour in `teamColour`.
dangine::PrefabLook buildingPartsLook(std::string_view kind, const glm::vec3& teamColour);
// Every part's colour times `factor` (a wreck: darker; back up: 1 / that).
void shadeBuildingParts(dangine::Scene& scene, dangine::EntityId building, float factor);
// The team's colour on the parts that take it; how many took it.
int tintBuildingParts(dangine::Scene& scene, dangine::EntityId building, const glm::vec3& teamColour);

} // namespace squadfare
