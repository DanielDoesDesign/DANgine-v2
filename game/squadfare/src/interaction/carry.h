#pragma once
// Carrying (common/carryable.gd, gameplay/agents/subsystems/interaction/carry_state_machine.gd,
// interaction_system.gd):
//
// - A Carryable building can be picked up. The only one in the source is the resource node.
// - The hovered one is the building on the tile under the aim cursor (InteractionSystem's occ-cell lookup).
// - EMPTY: holding the interact key (E) for 0.6 s over a carryable one picks it up. It leaves the world
//   and the carrier walks 1 m/s slower (the MoveSpeed modifier "carry").
//   DIRECT_TO_INVENTORY ones go straight into the inventory.
// - GHOST_PLACING: the placement ghost shows the carried kind (buildings/placement.h). sf_key_place
//   (Mouse 4) places it. G (store_item) puts it in the inventory, when the hovered carryable allows it.
//   Escape (ui_cancel) drops it back where it was picked up.
//
// The source never set the resource node's carry_scene, so its ghost had nothing to show. Here the
// ghost and the drop use the building's own kind (port/DECISIONS.md).
#include "buildings/placement.h"

#include <dangine/scene.h>

#include <glm/vec3.hpp>
#include <string>

namespace squadfare {

struct Carryable {
    bool canCarry = true;         // can_carry
    bool toInventory = false;     // interaction_mode DIRECT_TO_INVENTORY (else CARRY_TO_GHOST)
    bool canStore = false;        // can_store_in_inventory: G stores it
    bool canReposition = false;   // can_reposition (the source reads it nowhere)
};

class Carry {
public:
    // Its watches: sf_carrying (1 while carrying), sf_carry_hover (the hovered carryable, -1 none),
    // sf_carry_hold (seconds the interact key has been held over it). The command sf_carry (pick up the
    // hovered one at once).
    void init(dangine::Scene& scene, Placement& placement);
    // Once a tick, after the placement: the hovered one, the hold, G.
    void update(dangine::Scene& scene, const glm::vec3* cursor, float dt, bool allowed);
    // Escape while carrying drops it back (true: Escape is used).
    bool escape();
    bool carrying() const { return carrying_; }

private:
    void pickUp(dangine::Scene& scene);
    void store(dangine::Scene& scene);
    void end(dangine::Scene& scene);
    void setPenalty(dangine::Scene& scene, float bonus);

    dangine::Scene* scene_ = nullptr;
    Placement* placement_ = nullptr;
    dangine::EntityId hovered_ = dangine::kNoEntity;
    float hold_ = 0.0f;
    bool carrying_ = false;
    std::string kind_;   // carried_data: what it was
    glm::vec3 origin_{}; // carried_data.origin_position
    int team_ = 0;       // its team (a gem deposit's 0: neutral), kept wherever it goes back
};

} // namespace squadfare
