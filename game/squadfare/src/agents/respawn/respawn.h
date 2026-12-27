#pragma once
// Death and respawn of the agents that have a Respawn (subsystems/respawn/respawn_component.gd, and
// agent.gd's die / _on_respawn_ready / respawn_me): the player and the AdvancedAIAgents. Mobs have
// none: they are removed when they die (common/death.h).
//   die: dead (no control, no hits), hidden after 2 s (body.visible = false), the 5 s timer starts.
//   timer out, lives left: an AI agent respawns at once; the player is offered it (the observer's
//   left click, manual_respawn). Each respawn costs a life (lives_left 3); at 0 it stays dead.
//   respawn_me: the game type's spawn point (FreeRoam: spawn_freeroam, else spawn_any; TeamGame has
//   none, so it stands up where it fell), full health, shown again.
// The death action plays while dead (agent_visual.cpp), where the sheet has one (the character
// sheets do; the player's legs and torso do not).
#include <dangine/registry.h>
#include <dangine/scene.h>

namespace squadfare {

struct Respawn {
    float respawnTime = 5.0f; // @export respawn_time
    float timer = 0.0f;       // left on the running timer
    bool timerActive = false;
};

struct AgentLife {
    bool dead = false;
    float deadTime = 0.0f;        // seconds since it died
    int livesLeft = 3;            // agent.gd lives_left
    bool respawnAvailable = false; // the player's: the timer ran out, a click brings it back
};

// The death hook (before common/death.h's removal) and the watch sf_player_dead.
void registerRespawn(dangine::Scene& scene);
// Gives `e` a Respawn and its life (the player, each AI agent).
void addRespawn(dangine::Scene& scene, dangine::EntityId e);
// The fixed tick: hiding, timers, the AI's respawns.
void respawnSystem(dangine::Scene& scene, float dt);
// manual_respawn: brings the player back when its timer has run out. False otherwise.
bool manualRespawn(dangine::Scene& scene);
bool isDead(const dangine::Scene& scene, dangine::EntityId e);

} // namespace squadfare
