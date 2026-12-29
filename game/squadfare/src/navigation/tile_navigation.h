#pragma once
// Squadfare's navigation wiring (subsystems/navigation: navigation_flowfield.gd, G_FlowFieldManager.gd):
// the tile map feeds the flow fields and the occupancy grid, and the engine's Navigation slot
// (ai/navigation.h) asks the flow fields. As in the source, a field belongs to a flow target, not to
// the player: the allied Command's FlowTarget gives the field "command" (to a ring round it; spawners
// send their waves along it, or along the field they pick). Mobs walk a field tile by tile
// (FlowFields::stepAt: tile centre to tile centre, kept on the tiles), each with its own TileStep.
// Buildings close their tiles; when one falls or is built, every field rebuilds.
//
//   TileNavigation nav;
//   nav.attach(scene, flow, occ); // init, before the first level loads
//   nav.tick(scene, dt);          // the fixed tick
#include <dangine/flowfield/flow_fields.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <glm/vec3.hpp>

namespace squadfare {

inline constexpr const char* kBuildingsField = "buildings"; // a blocking modifier field: the buildings' tiles

// The flow fields the level has now (the spawner panel's field picker); empty before attach.
std::vector<std::string> flowFieldNames();
// The entity a field leads to (its flow target: the allied Command for "command"); kNoEntity if none.
// A mob on the field goes for it once within its aggro radius of it (melee_enemy_brain.gd's _tick_flow).
dangine::EntityId flowFieldTarget(const dangine::Scene& scene, const std::string& field);

class TileNavigation {
public:
    void attach(dangine::Scene& scene, dangine::flowfield::FlowFields& flow, dangine::Occupancy& occ);
    void tick(dangine::Scene& scene, float dt);
    // The fields now if the level's buildings have not been learnt yet (the editor: the game does not tick there).
    void ensureField(dangine::Scene& scene);

private:
    void learnBuildings(dangine::Scene& scene); // their tiles closed (a blocking modifier field), the Command's field

    dangine::flowfield::FlowFields* flow_ = nullptr;
    bool tiles_ = false; // the level is a tile level (it has a terrain)
    int buildings_ = -1; // buildings standing when the fields last learnt them (closed tiles, the Command's ring)
};

} // namespace squadfare
