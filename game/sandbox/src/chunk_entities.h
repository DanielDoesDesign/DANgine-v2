#pragma once
// Overworld entities by chunk (docs/design/STREAMING.md, stage 2): an outdoor level's placed
// entities ("entities") spawn and despawn with the chunks the streamer loads, and come back as
// they were left.
//
// Ownership: an entity belongs to the chunk holding its origin (chunkOf). Its bounds (a building's
// model and colliders, and whatever its prefab brings along, such as a crypt's torches) may reach
// into neighbouring chunks: it spawns when the first chunk its bounds touch loads and despawns when
// the last one unloads, so it never pops in half-built and is never spawned twice.
//
// State: what the player changed is kept in ctx.scene.flags, so it outlives an unload. A chest's
// "opened:<level>:<index>" (loot.h) is restored on spawn; a placed entity that is gone when its
// chunk unloads (a monster killed, an item picked up) gets "gone:<level>:<index>" and is not
// spawned again. `respawn` clears the flags with the rest of the world.
//
// The "player_start" entity (the arrival point) is loadLevel's alone: never despawned or respawned.
//
// Moving things: a Body about to walk out of the loaded chunks (or standing outside them) stops
// and sleeps at the edge (EdgeHold, sleep.h) until that chunk loads.
//
// The bookkeeping lives in the registry (one entity holding it), so a level load clears it too.
#include "game_context.h"

#include <nlohmann/json_fwd.hpp>

#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// The chunks a placed entity loads with: its owner and the rectangle of chunks its bounds touch
// (lo..hi inclusive, owner inside).
struct ChunkPlacement {
    dangine::ChunkKey owner, lo, hi;
    bool touches(dangine::ChunkKey k) const { return k.cx >= lo.cx && k.cx <= hi.cx && k.cz >= lo.cz && k.cz <= hi.cz; }
};

// Where an entity at `origin` (x, z) whose bounds span boundsMin..boundsMax (x, z) loads. Bounds that
// only meet a chunk's border do not touch it.
ChunkPlacement placeInChunks(glm::vec2 origin, glm::vec2 boundsMin, glm::vec2 boundsMax, float cellSize);

// Which placed entities (by index) should be spawned for the chunks loaded so far. No registry:
// spawnChunkEntities / despawnChunkEntities act on what it answers.
class ChunkEntityIndex {
public:
    ChunkEntityIndex() = default;
    explicit ChunkEntityIndex(std::vector<ChunkPlacement> placements);
    // `key` loaded: the entities to spawn now (touching it and not spawned yet). A chunk already
    // loaded gives nothing.
    std::vector<int> load(dangine::ChunkKey key);
    // `key` unloaded: the entities to despawn now (touching it and no other loaded chunk).
    std::vector<int> unload(dangine::ChunkKey key);
    bool loaded(dangine::ChunkKey key) const { return loaded_.contains(key); }
    bool spawned(int index) const { return spawned_[static_cast<std::size_t>(index)]; }
    std::size_t loadedCount() const { return loaded_.size(); }
    const std::vector<ChunkPlacement>& placements() const { return placements_; }

private:
    std::vector<ChunkPlacement> placements_;
    std::map<dangine::ChunkKey, std::vector<int>> touching_; // per chunk: the entities whose bounds touch it
    std::set<dangine::ChunkKey> loaded_;
    std::vector<bool> spawned_;
};

// The world flag of a placed entity that is gone for good: "gone:<level>:<index>".
std::string goneFlag(std::string_view level, int index);

// The streamer's onChunkLoaded: `level` is the outdoor level's JSON (its "entities" are read on the
// first call after a level load). Spawns the entities `key` brings into range, leaving out the gone
// ones and showing opened chests open; lights them with the level's current lighting.
void spawnChunkEntities(GameContext& ctx, const nlohmann::json& level, dangine::ChunkKey key);
// The streamer's onChunkUnloaded: despawns the entities no loaded chunk holds any more (their
// colliders and baked meshes too), first noting the gone ones.
void despawnChunkEntities(GameContext& ctx, dangine::ChunkKey key);
// The instant path: the level's placed entities are already spawned (loadLevel); take them (and
// what they brought along) over and count every chunk of the terrain loaded. Entries with no
// entity left are noted gone. Does nothing if chunks are already tracked.
void adoptChunkEntities(GameContext& ctx, const nlohmann::json& level);

// Before the brains and bodies run: holds (EdgeHold + Asleep) every Body heading out of the loaded
// chunks, and lets go of those whose chunk has loaded. Does nothing until chunks are tracked.
void chunkEdgeSystem(GameContext& ctx);

struct ChunkEntityCounts {
    std::size_t chunks = 0;   // loaded, as far as the entities know
    std::size_t spawned = 0;  // placed entities standing in the world
    std::size_t held = 0;     // Bodies waiting at the edge
};
ChunkEntityCounts chunkEntityCounts(GameContext& ctx);

// Console chunk_load / chunk_unload / chunk_reload <cx> <cz> (entities only: the terrain stays) and
// watches ce_chunks, ce_spawned, ce_held.
void registerChunkEntityCommands(GameContext& ctx);
