#pragma once
// The subject of a tool level (game type "none": a level that loads with nobody and no match, such as
// the studio's Playground): the one thing standing at the level's middle. sf_subject names it:
//   player       the player agent, possessed (play it in the panel)
//   <archetype>  a mob of assets/agents/<id>.json ("mob") with no brain: no controller, no navigation, so it
//                stands where it was put, facing the way it started
//   nothing      nobody
// The cvar is read as such a level loads; the console's sf_subject <name> sets it, and the running
// tool level swaps its subject on its next frame (updateSubject: the one there removed, the player
// unpossessed first).
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <functional>

#include <glm/vec3.hpp>

namespace squadfare {

// Makes and possesses the player agent at `feet` (the level state's).
using SpawnPlayerFn = std::function<void(dangine::Scene&, const glm::vec3& feet)>;

// The cvar and the command; once per level state.
void registerSubject(dangine::Scene& scene, dangine::Occupancy& occ, SpawnPlayerFn spawnPlayer);
// sf_subject's subject at the level's middle, the one there removed. newLevel: the level is in (game
// type none), so the last level's subject went with it (its id is not this level's).
void spawnSubject(dangine::Scene& scene, bool newLevel = false);
// Each frame of a running level: a subject asked for since (sf_subject) replaces the one there.
void updateSubject(dangine::Scene& scene);

} // namespace squadfare
