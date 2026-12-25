#pragma once
// Out-of-range entities sleep (docs/design/STREAMING.md): far from the player, the things that
// cost per frame (a Brain, a Body, an Animator) get the Asleep tag and their systems skip them.
//
// Sleepers: entities with a Brain, Body or Animator. LightSources are not: their light is baked
// once per level load, so they cost nothing per frame. Never asleep: the player, and anything
// fighting it (a Brain chasing or attacking, or something hurt in the last moment). Always asleep:
// anything with an EdgeHold, whatever the distance.
//
// Hysteresis: asleep beyond wakeRadius + margin, awake again inside wakeRadius; in between an
// entity keeps its state, so nothing flickers at the edge.
//
// Dungeons (ctx.scene.world.areas built): portal hops count as well as the radius. A sleeper more than
// wakeHops + 1 hops from the player's area (or in an area it cannot reach) sleeps; it wakes once
// within wakeHops hops and within wakeRadius. Areas come from InArea (area_entities.h); where the
// player or the sleeper is in no area, the radius alone decides. The area of anything fighting and
// its neighbouring areas count as within wakeHops, so a chase crossing a portal finds the next
// area awake and the pack beside the chaser joins in.
//
// Drawing: asleep entities are still drawn. The wake radius is meant to stay inside the view
// distance (dangine::LevelView::viewDistance, 120 m by default); if it ever goes beyond, everything asleep
// is also past the fog and renderSystem may skip it too.
#include "game_context.h"

#include <cstddef>

// Kept asleep until removed: a monster stopped at the edge of the loaded overworld chunks, waiting
// for chunk `into` to load (chunk_entities.h chunkEdgeSystem adds and removes it).
struct EdgeHold {
    dangine::ChunkKey into;
};

// Portal hops when areas do not apply (outdoors, or the player or the sleeper is in no area).
inline constexpr int kNoHops = -2;

// The rule for one sleeper that is not fighting: whether it is asleep after this frame, from whether
// it is asleep now, its distance to the player and its portal hops from the player's area (-1:
// unreachable; kNoHops: the radius alone decides).
bool sleepsAfter(bool asleep, float dist, int hops, float wakeRadius, float margin, int wakeHops);

struct SleepCounts {
    std::size_t awake = 0;
    std::size_t asleep = 0;
};

// Marks sleepers beyond wakeRadius + margin (or, in dungeons, wakeHops + 1 portal hops) Asleep, and
// wakes those within wakeRadius (metres, 3D distance to the player's Transform) and wakeHops. Without
// a player entity everything wakes.
void sleepSystem(GameContext& ctx, float wakeRadius, float margin = 8.0f, int wakeHops = 2);

// Sleepers (Brain, Body or Animator) awake and asleep right now, for watches and the overlay.
SleepCounts sleepCounts(const GameContext& ctx);
