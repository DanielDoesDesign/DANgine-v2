#pragma once
// Entities and the dungeon area graph (docs/design/STREAMING.md stage 3): every entity knows the
// area it stands in (InArea), areas are measured apart in portal hops (sleeping uses them, sleep.h),
// and an area's placed entities spawn and despawn as the area streams in and out, coming back as
// they were left.
//
// Ownership: a placed entity (LevelRef) belongs to the area its level entry stands in (placedArea),
// wherever it has wandered since, so it loads and unloads with that area. Entries in no area (upper
// storeys) are not streamed: the level load keeps them.
//
// Persistence, in ctx.flags like the opened chests (loot.h): an owned entry missing when its area
// unloads was killed or taken, and is marked "gone:<level>:<index>"; onAreaLoaded leaves it out.
// A full level load (loadLevel) still spawns every entry.
#include "game_context.h"

#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <vector>

// Where areaTrackSystem last looked the entity up: it looks again only once the entity has moved.
struct AreaTracked {
    glm::vec3 at{0.0f};
};

// Portal hops from area `from` to every area (breadth first over the portals): 0 for `from`, -1
// where unreachable. Empty when `from` is not an area of the graph.
std::vector<int> areaHops(const dangine::AreaGraph& graph, int from);

// Keeps InArea current for every entity with a Transform: an entity seen for the first time gets
// one (spawned or loaded), and one that moved since it was last looked up is looked up again
// (areaAt). Asleep entities are skipped (they hold still). Does nothing while ctx.areas is empty
// (outdoors, or not built yet).
void areaTrackSystem(GameContext& ctx);

// Entities carrying InArea right now (watch ar_entities_tracked).
std::size_t areaTrackedCount(const GameContext& ctx);

// The area owning placed entry `index` (ctx.map->entities): the area at its position, -1 if none.
int placedArea(const GameContext& ctx, int index);

// Area streaming hook (called by the area streamer when `area` comes into range): spawns the area's
// placed entries that are neither live already nor gone, with their params from `entries` (the
// level file's "entities"). New monsters are levelled to the dungeon's danger, sprites get their
// light sample, and chests opened before show open.
void onAreaLoaded(GameContext& ctx, int area, const nlohmann::json& entries);

// Area streaming hook (called when `area` goes out of range; only for an area that was loaded):
// marks the area's missing entries gone, then despawns its live placed entities that think, move
// or can be taken (a Brain, Body or Pickup), but never a Boss or anything Solid. Props, chests,
// lights and doors stay: their colliders and baked light belong to the level.
void onAreaUnloaded(GameContext& ctx, int area);
