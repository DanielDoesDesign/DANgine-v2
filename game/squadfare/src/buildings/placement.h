#pragma once
// Building placement (G_PlacementService.gd): sf_key_place (Mouse 4, place_mode) toggles it, a ghost of a turret follows the cursor,
// snapped to the tile under it, green where it may go and red where not; a left click there spends the
// team gems and builds it for the player's team. It may go on a tile inside the level, on flat ground, clear
// of buildings and bodies, within reach of the player, when the team has the gems.
// The kind comes from the build menu (ui/panels/build_menu: the kinds with a cost; Menu up / Menu down
// cycle it while placing), and a red ghost says why not above it (drawReason). docs/design/ECONOMY.md.
#include <dangine/occupancy/occupancy.h>
#include <dangine/pixelcam/pixel_camera.h>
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
    // The fixed tick: B, the ghost under `cursor` (null: none), a click builds (not while `clickFree` is
    // false: the pointer is over a panel, the build menu say). Menu up / down cycle the kind. `feet`: the player's.
    void update(const glm::vec3* cursor, const glm::vec3& feet, bool clickFree = true);
    // The ghost, dithered, after the level with its camera.
    void draw(dangine::Renderer& r) const;
    // Why the ghost may not build where it is, in red over it (the overlays canvas, as the prompts).
    void drawReason(const dangine::Canvas2D& r, const dangine::pixelcam::PixelCamera& camera) const;
    // The build menu: the kind being placed, and picking one (a buildable kind; not while carrying).
    const std::string& kind() const { return kind_; }
    bool choose(const std::string& kind);
    // Placing from the build menu (not carrying a building).
    bool building() const { return on_ && !carrying_; }
    // Placing: the left click builds instead of firing.
    bool active() const { return on_; }
    // Builds at the tile holding (x, z) when it may; "" on success, else why not.
    std::string placeAt(float x, float z, const glm::vec3& feet);

    // Carrying (G_GhostPlacer.start_agent_placement): the ghost of a carried `kind`; sf_key_place
    // confirms it (confirm_agent_place) for free, for the carried building's own team. stopCarry: the ghost goes.
    void carry(const std::string& kind, int team); // `team`: the carried building's own, kept when placed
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
    int carriedTeam_ = 0;               // the carried building's team
    bool on_ = false, shown_ = false, ok_ = false;
    std::string why_; // why the ghost may not build where it is ("" when it may)
    bool carrying_ = false, placed_ = false;
    glm::vec3 at_{0.0f};
    glm::vec3 feet_{0.0f};
};

} // namespace squadfare
