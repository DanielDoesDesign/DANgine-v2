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
// Drawing: asleep entities are still drawn. The wake radius is meant to stay inside the view
// distance (LevelView::viewDistance, 120 m by default); if it ever goes beyond, everything asleep
// is also past the fog and renderSystem may skip it too.
#include "game_context.h"

#include <cstddef>

// Kept asleep until removed: a monster stopped at the edge of the loaded overworld chunks, waiting
// for chunk `into` to load (chunk_entities.h chunkEdgeSystem adds and removes it).
struct EdgeHold {
    ChunkKey into;
};

struct SleepCounts {
    std::size_t awake = 0;
    std::size_t asleep = 0;
};

// Marks sleepers beyond wakeRadius + margin Asleep, and wakes those within wakeRadius (metres, 3D
// distance to the player's Transform). Without a player entity everything wakes.
void sleepSystem(GameContext& ctx, float wakeRadius, float margin = 8.0f);

// Sleepers (Brain, Body or Animator) awake and asleep right now, for watches and the overlay.
SleepCounts sleepCounts(const GameContext& ctx);
