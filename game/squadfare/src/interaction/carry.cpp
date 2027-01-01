#include "interaction/carry.h"
#include "common/logging.h"

#include "agents/movement/move_actions.h"
#include "agents/movement/mover.h"
#include "buildings/building.h"
#include "common/team.h"
#include "items/inventory.h"

#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/log.h>
#include <dangine/player.h>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kHoldDuration = 0.6f;  // hold_duration
constexpr float kCarryPenalty = -1.0f; // carry_speed_penalty

// The carryable building on the tile under the cursor (the occ-cell lookup: its own tile or its box), or none.
EntityId hoveredAt(Scene& scene, const Placement& tiles, const glm::vec3& cursor) {
    const glm::vec2 tile = math::flat(tiles.snap(cursor.x, cursor.z));
    EntityId found = kNoEntity;
    scene.registry.each<Carryable, Building, Transform>([&](EntityId e, Carryable&, Building& b, Transform& t) {
        if (found != kNoEntity) return;
        const bool sameTile = math::flat(tiles.snap(t.position.x, t.position.z)) == tile;
        if (sameTile || footprintOf(b, t.position).contains(math::flat(cursor))) found = e;
    });
    return found;
}

// Takes a building out of the world (Carryable.extract: the parent freed), its box with it.
void extract(Scene& scene, EntityId e) {
    if (const Building* b = scene.registry.get<Building>(e); b && b->colliderTag) scene.world.collision.removeTagged(b->colliderTag);
    scene.registry.destroy(e);
}
} // namespace

void Carry::init(Scene& scene, Placement& placement) {
    scene_ = &scene;
    placement_ = &placement;
    watch("sf_carrying", [this] { return carrying_ ? 1.0 : 0.0; }, "Squadfare: 1 while the player carries something (carry_state_machine GHOST_PLACING)");
    watch("sf_carry_hover", [this] { return hovered_ == kNoEntity ? -1.0 : static_cast<double>(hovered_); },
          "Squadfare: the carryable under the cursor (-1 none)");
    watch("sf_carry_hold", [this] { return hold_; }, "Squadfare: seconds the interact key has been held over a carryable (0.6 picks it up)");
    console().addCommand("sf_carry", "sf_carry: pick up the carryable under the cursor at once (as holding E)",
                         [this](const Console::Args&, std::string& out) {
                             if (carrying_) return void(out += "already carrying\n");
                             if (hovered_ == kNoEntity) return void(out += "nothing carryable under the cursor\n");
                             pickUp(*scene_);
                             out += "carrying " + kind_ + "\n";
                         });
}

void Carry::update(Scene& scene, const glm::vec3* cursor, float dt, bool allowed) {
    hovered_ = cursor ? hoveredAt(scene, *placement_, *cursor) : kNoEntity;
    const PlayerInput* intent = localIntent(scene); // the player's commands (game_keys.h)
    if (!carrying_) { // _tick_empty
        const Carryable* c = scene.registry.get<Carryable>(hovered_);
        if (allowed && c && c->canCarry && intent && intent->holding(moveActions().interact)) {
            hold_ += dt;
            if (hold_ >= kHoldDuration) pickUp(scene);
        } else {
            hold_ = 0.0f;
        }
        return;
    }
    // _tick_ghost_placing: the placement confirms (place_mode); G stores when the hovered one allows it.
    if (placement_->takePlaced()) {
        end(scene);
        return;
    }
    const Carryable* c = scene.registry.get<Carryable>(hovered_);
    if (intent && intent->hit(moveActions().store) && c && c->canStore) store(scene);
}

bool Carry::escape() {
    if (!carrying_) return false;
    placeBuilding(*scene_, kind_, origin_, team_); // _do_drop: the carried scene again, where it was
    end(*scene_);
    return true;
}

void Carry::pickUp(Scene& scene) {
    hold_ = 0.0f;
    const Carryable c = *scene.registry.get<Carryable>(hovered_); // read before extract frees it
    kind_ = scene.registry.get<Building>(hovered_)->kind;
    origin_ = scene.registry.get<Transform>(hovered_)->position;
    const dangine::combat::Team* team = scene.registry.get<dangine::combat::Team>(hovered_);
    team_ = team ? team->id : 0;
    extract(scene, hovered_);
    hovered_ = kNoEntity;
    carrying_ = true;
    setPenalty(scene, kCarryPenalty);
    kInteractionsLog.info("carrying {}", kind_);
    if (c.toInventory) return store(scene);
    placement_->carry(kind_, team_); // GhostPlacer.start_agent_placement at the aim target
}

void Carry::store(Scene& scene) {
    if (Inventory* inv = scene.registry.get<Inventory>(scene.playerEntity)) inv->add(kind_, 1); // inventory.pickup(carried_data)
    end(scene);
}

void Carry::end(Scene& scene) { // _exit_ghost_state
    placement_->stopCarry();
    carrying_ = false;
    kind_.clear();
    setPenalty(scene, 0.0f);
}

void Carry::setPenalty(Scene& scene, float bonus) {
    Mover* m = scene.registry.get<Mover>(scene.playerEntity);
    if (!m) return;
    m->rules.speedBonus = bonus;
    if (scene.player) scene.player->playerBody().settings().walkSpeed = m->rules.walkSpeed();
}

} // namespace squadfare
