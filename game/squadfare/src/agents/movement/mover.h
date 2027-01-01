#pragma once
// Squadfare's movement rules on an agent's intent (docs/squadfare/movement.md), ported from
// base_movement.gd, player_movement.gd and mob_movement.gd. They run by the name in the agent's Movement component:
// "squadfare" for the player (run, dodge, lunge, stamina, the jetpack), "squadfare_mob" for mobs
// (the 8-way snap and the state their sprite shows). The engine moves the body from the shaped intent.
#include "agents/movement/move_rules.h"

#include <dangine/agent.h>

#include <glm/vec2.hpp>

namespace squadfare {

struct Stamina;

// What a mover is doing (watch sf_state: the number).
enum class MoveState { Idle, Walking, Running, Dodge, Lunge, Knockback };
const char* moveStateName(MoveState s);

struct Mover {
    MoveRules rules;
    MoveState state = MoveState::Idle;
    glm::vec2 facing{0.0f, 1.0f}; // world x, z: the last move direction (8-way), +z at first
    glm::vec2 burst{0.0f};        // the dodge's or lunge's velocity while it lasts
    float burstLeft = 0.0f;       // seconds of it left
    float cooldown = 0.0f;        // seconds until the next dodge
    bool lungeQueued = false;     // the melee weapon swung (attack_triggered): lunge on the next tick
};

// The player's rules, one tick: snaps to 8 ways, runs on stamina, dodges and lunges as thrust, stops
// for knockback. `body` is how it moved (ground, knockback); `position` its feet (the lunge's aim).
void playerMoveTick(dangine::PlayerInput& in, const dangine::BodyState& body, const glm::vec3& position, Mover& m,
                    Stamina* st, float dt);
// A mob's rules, one tick: the 8-way snap and the state; it faces where it moves, and standing, its
// aim (from `position`). Holding melee while standing shows the attack.
void mobMoveTick(dangine::PlayerInput& in, const glm::vec3& position, Mover& m);

// Registers the movement rules "squadfare" and "squadfare_mob" (agent.h).
void registerMoverRules();

} // namespace squadfare
