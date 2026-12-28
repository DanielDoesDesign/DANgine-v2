#pragma once
// Building placement (G_PlacementService.gd): sf_key_place (Mouse 4, place_mode) toggles it, a ghost of a turret follows the cursor,
// snapped to the tile under it, green where it may go and red where not; a left click there spends the
// gold and builds it for the player's team. It may go on a tile inside the level, on flat ground, clear
// of buildings and bodies, within reach of the player, when the team has the gold.
#include <dangine/occupancy/occupancy.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <glm/vec3.hpp>
#include <string>
#include <utility>

namespace squadfare {

class Placement {
public:
    // Console sf_place (toggle) and sf_place_at; watches sf_placing, sf_ghost_ok, sf_ghost_x, sf_ghost_z.
    void init(dangine::Scene& scene, dangine::Occupancy& occ);
    // The fixed tick: B, the ghost under `cursor` (null: none), a click builds. `feet`: the player's.
    void update(const glm::vec3* cursor, const glm::vec3& feet);
    // The ghost, dithered, after the level with its camera.
    void draw(dangine::Renderer& r) const;
    // Placing: the left click builds instead of firing.
    bool active() const { return on_; }
    // Builds at the tile holding (x, z) when it may; "" on success, else why not.
    std::string placeAt(float x, float z, const glm::vec3& feet);

    // Carrying (G_GhostPlacer.start_agent_placement): the ghost of a carried `kind`; sf_key_place
    // confirms it (confirm_agent_place) for free, for the player's team. stopCarry: the ghost goes.
    void carry(const std::string& kind);
    void stopCarry();
    // True once, the tick a carried building was placed.
    bool takePlaced() { return std::exchange(placed_, false); }
    bool carrying() const { return carrying_; }
    glm::vec3 snap(float x, float z) const; // the occupancy cell's centre, at its tile centre's height

private:
    std::string whyNot(const glm::vec3& at, const glm::vec3& feet) const; // "" when it may go there
    bool cellFree(const glm::vec2& centre) const; // no building's footprint, no occupant in that occupancy cell
    void drawPreview() const;                     // the footprint cells and their padding rings

    dangine::Scene* scene_ = nullptr;
    dangine::Occupancy* occ_ = nullptr;
    std::string kind_ = "small_turret"; // the player's carried_building
    bool on_ = false, shown_ = false, ok_ = false;
    bool carrying_ = false, placed_ = false;
    glm::vec3 at_{0.0f};
    glm::vec3 feet_{0.0f};
};

} // namespace squadfare
