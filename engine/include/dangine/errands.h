#pragma once
// Errands: a small autopilot so scripts (and demos) can play the game for real, using the
// player's own movement and path-finding, no teleports. One errand at a time, in Scene::errand
// (the sandbox shows it in the sb_errand watch). Built in:
//   visit <npc id>   walk up to a person (Npc) and talk to them (quests.h talkTo)
//   enter <level>    walk into the door (Portal) that leads to that level
// The game adds its own kinds with addErrandKind (the sandbox: hunt).
#include <dangine/math.h>
#include <dangine/registry.h>

#include <glm/glm.hpp>

#include <functional>
#include <string>

namespace dangine {

struct Scene;

// The bot's current job.
struct Errand {
    bool active = false;
    std::string kind, what;
    EntityId target = kNoEntity;
    std::string level; // where it started
    float time = 0.0f, repath = 0.0f;
    std::string result; // when finished: "done", "sealed", "completed crypt", ...
};

// One kind of errand.
struct ErrandKind {
    // Finds the errand's target and gets ready; false, with a reason in `error`, if there is nothing to do.
    std::function<bool(Scene&, Errand&, std::string& error)> start;
    // Each update while active (after the timeout and level checks); finishes with stopErrand.
    std::function<void(Scene&, Errand&, float dt)> update;
};

// Registers (or replaces) an errand kind in the scene.
void addErrandKind(Scene& scene, const std::string& name, ErrandKind kind);
// Starts an errand; returns false (with a reason in `error`) if there is nothing to do it on.
bool startErrand(Scene& scene, const std::string& kind, const std::string& what, std::string& error);
// Cancels the current errand, recording `why` as its result.
void stopErrand(Scene& scene, const std::string& why);
// Each update: steers the player toward the errand's goal and finishes or fails it.
void errandSystem(Scene& scene, float dt);

// For errand kinds: distance on the ground plane (math.h), and a walk to `goal` (a failed path goes in the result).
using math::flatDistance;
void errandWalkTo(Scene& scene, Errand& errand, const glm::vec3& goal);

} // namespace dangine
