#pragma once
// Doors: a leaf that swings 90 degrees about its hinge (the model's -x edge) when used with E.
// Shut, it blocks movement with its own collider; while it opens the collider is taken away and
// it comes back once the door is fully shut again (and nobody stands in the doorway).
//
// A door can be locked behind a world flag (like dangine::Sealed: "requires" in a level) and held shut by
// code (`hold`: e.g. until the level behind it has streamed in).
#include "game_context.h"

#include <set>
#include <string>

struct Door {
    enum class State { Closed, Opening, Open, Closing };
    State state = State::Closed;
    float amount = 0.0f; // 0 shut .. 1 open
    float speed = 1.6f;  // open amount per second
    float swing = 90.0f; // degrees at fully open (negative swings the other way)
    std::string flag;    // locked until ctx.scene.flags has it ("requires" is a C++20 keyword)
    std::string message; // said when it is locked; empty: a stock line
    bool hold = false;   // code keeps it shut (and closes it if open)
    // Runtime: the shut pose (taken from the Transform while shut) and the collider.
    glm::vec3 closedPos{0.0f};
    float closedYaw = 0.0f;
    bool posed = false;
    bool collider = false;    // its box is in the collision world
    dangine::AABB box{};      // that box
};

// What using a door did.
enum class DoorUse { Opening, Closing, Locked, Held };

// Pure state machine (unit tested). Use toggles: shut or shutting -> opening (unless locked or
// held), open or opening -> closing.
DoorUse doorUse(Door& d, const std::set<std::string>& flags);
// Advances the open amount; hold turns an opening or open door round.
void doorStep(Door& d, float dt);
// Leaf yaw offset (degrees) for the current amount, eased.
float doorAngle(const Door& d);
const char* doorStateName(Door::State s);

// The "door" prefab's components on an entity that already has a Transform and ModelVisual.
void setupDoor(GameContext& ctx, dangine::EntityId e);
// E on a door (the Interactable action "door"): returns what happened, for the script log.
std::string useDoor(GameContext& ctx, dangine::EntityId e);
// Animates every door's leaf and adds / removes its collider.
void doorSystem(GameContext& ctx, float dt);
// Doors open or opening (a watch).
int doorsOpen(GameContext& ctx);
