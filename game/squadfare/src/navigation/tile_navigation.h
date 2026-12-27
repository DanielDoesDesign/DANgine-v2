#pragma once
// Squadfare's navigation wiring (subsystems/navigation: navigation_flowfield.gd): the tile map feeds
// the flow fields and the occupancy grid, and the engine's Navigation slot (ai/navigation.h) asks
// the flow fields. Each tile level gets a flow field "player" towards the player, rebuilt as the
// player moves (at most twice a second, once it has moved a tile), and a field "command" towards a
// ring round the allied Command (spawner.h: the waves follow it). Buildings close their tiles; when
// one falls or is built, every field rebuilds.
//
//   TileNavigation nav;
//   nav.attach(scene, flow, occ); // init, before the first level loads
//   nav.tick(scene, dt);          // the fixed tick
#include <dangine/flowfield/flow_fields.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <glm/vec3.hpp>

namespace squadfare {

inline constexpr const char* kPlayerField = "player";       // the flow field mobs follow
inline constexpr const char* kBuildingsField = "buildings"; // a blocking modifier field: the buildings' tiles

// The flow fields the level has now (the spawner panel's field picker); empty before attach.
std::vector<std::string> flowFieldNames();

class TileNavigation {
public:
    void attach(dangine::Scene& scene, dangine::flowfield::FlowFields& flow, dangine::Occupancy& occ);
    void tick(dangine::Scene& scene, float dt);
    // The field "player" now if the level has none yet (the editor: the game does not tick there).
    void ensureField(dangine::Scene& scene);

private:
    void targetPlayer(const glm::vec3& at);
    void learnBuildings(dangine::Scene& scene); // their tiles closed (a blocking modifier field), the Command's field

    dangine::flowfield::FlowFields* flow_ = nullptr;
    bool tiles_ = false;     // the level is a tile level (it has a terrain)
    glm::vec3 lastTarget_{0.0f};
    bool hasTarget_ = false;
    int buildings_ = -1; // buildings standing when the fields last learnt them (closed tiles, the Command's ring)
    float sinceRebuild_ = 0.0f;
};

} // namespace squadfare
