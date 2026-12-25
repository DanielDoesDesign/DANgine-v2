#pragma once
// Everything the sandbox's systems share: the registry, the level, shared assets and the
// player. Systems take this instead of reaching for globals.
#include "biomes.h"
#include "chunk.h"
#include "components.h"

#include <dangine/areas.h>
#include <dangine/bbmodel.h>
#include <dangine/dangine.h>
#include <dangine/frustum.h>

#include <chrono>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

class ChunkStreamer;
class Hud;
class Player;

// A loaded model: shared GPU meshes (unlit, for moving instances) plus textures.
struct ModelAsset {
    dangine::ObjModel obj;
    std::vector<dangine::MeshHandle> meshes;
    std::vector<dangine::TextureHandle> textures;
};

// A loaded Blockbench rig (rigs.h): the parsed Rig (bones, CPU meshes, its clips) plus one GPU mesh
// per part (unlit, tinted per draw like moving models) and one texture per rig texture.
struct RigAsset {
    dangine::Rig rig;
    std::vector<dangine::MeshHandle> meshes;      // per rig.parts
    std::vector<dangine::TextureHandle> textures; // per rig.textures (0 if it failed)
};

struct SandboxAssets {
    dangine::TextureHandle torch = 0, stairsUp = 0, grass = 0;
    ModelAsset chest, chestOpen, slime, crypt, house, well, stall;
    bool load(dangine::Renderer& r);
    // Textures by path, loaded once (levels reload; textures stay).
    dangine::TextureHandle texture(dangine::Renderer& r, const std::string& path);
    std::map<std::string, dangine::TextureHandle> cache;
    // Models by path, loaded once and kept (ModelVisual points into the map). nullptr if it fails.
    const ModelAsset* model(dangine::Renderer& r, const std::string& path);
    std::map<std::string, ModelAsset> models;
    // Rigs and animation libraries by path (rigs.cpp loadRig / loadAnimLibrary), loaded once; an
    // empty entry remembers a path that failed. Shared pointers: copies of the assets share them.
    std::map<std::string, std::shared_ptr<RigAsset>> rigs;
    std::map<std::string, std::shared_ptr<dangine::ClipLibrary>> animLibraries;
    // Time spent reading models and textures from disk (and uploading them), all loads so far.
    double diskMs = 0.0;
    int diskLoads = 0;
};

// Phase names loadLevel marks (watches ld_ms_<phase>); a phase a level does not reach stays 0.
inline constexpr const char* kLoadPhases[] = {"read", "parse", "clear", "generate", "geometry", "terrain", "entities", "scatter",
                                              "walkgrid", "lighting", "meshes", "upload", "edges", "blocks", "player"};

// How the last level load spent its time (the debug overlay, watches ld_*): named phases in the
// order first reached; marking a phase again adds to it. Counts are taken when the load ends.
struct LoadStats {
    std::string level;
    std::vector<std::pair<std::string, double>> phases; // name, ms
    double totalMs = 0.0, assetMs = 0.0;                 // assetMs: disk loads inside the phases
    int assetLoads = 0, entities = 0, colliders = 0, statics = 0;
    std::chrono::steady_clock::time_point start, last;
    void begin(const std::string& name) {
        *this = {};
        level = name;
        start = last = std::chrono::steady_clock::now();
    }
    // Adds the time since the previous mark (or begin) to `phase`.
    void mark(const std::string& phase) {
        const auto now = std::chrono::steady_clock::now();
        const double ms = std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
        for (auto& [name, total] : phases) {
            if (name == phase) {
                total += ms;
                return;
            }
        }
        phases.emplace_back(phase, ms);
    }
    double ms(const std::string& phase) const {
        for (const auto& [name, total] : phases) {
            if (name == phase) return total;
        }
        return 0.0;
    }
};

// What the renderer draws for the level itself (besides entities).
struct LevelView {
    struct Static {
        dangine::MeshHandle mesh = 0;
        dangine::TextureHandle texture = 0;
        bool block = false; // a blockout shape (blocks.h): rebuilt on its own by the editor
        int blockIndex = -1; // which block (index into the level's "blocks"); one mesh each
        // Its shape's edges as lines (dangine::featureEdges), for the editor's edges-only wireframe;
        // 0 on statics whose edges another one carries (a dungeon's walls, floors and ceilings share one).
        dangine::MeshHandle edges = 0;
        // Streaming (docs/design/STREAMING.md): the dungeon area it belongs to (AreaGraph id; -1: drawn
        // whatever is visible), or the overworld chunk it belongs to (chunked: removed with the chunk).
        int area = -1;
        bool chunked = false;
        ChunkKey chunk{};
        // Its world box (dangine::meshBounds of its mesh): drawn only when it meets the view frustum.
        // None: always drawn.
        std::optional<dangine::AABB> bounds;
    };
    std::vector<Static> statics;
    dangine::FogSettings fog;
    std::optional<dangine::SkySettings> sky; // outdoors
    glm::vec3 clearColor{0.0f};
    float viewDistance = 120.0f;
};

struct SpawnPoint {
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
};

// A level change requested by a system, applied by the game between updates.
struct Travel {
    std::string level;
    std::string spawn;
    std::string message;
};

struct QuestBook;
struct ConversationBook;

// The bot's current job (errands.h): hunt, visit or enter.
struct Errand {
    bool active = false;
    std::string kind, what;
    dangine::Entity target = dangine::kNoEntity;
    std::string level; // where it started
    float time = 0.0f, repath = 0.0f;
    std::string result; // when finished: "done", "sealed", "completed crypt", ...
};

// Grid levels: the floor/wall/ceiling texture of each tile ("textureSquares": they change in
// squares of `size` tiles; a wall takes the square of the open tile it faces).
struct SurfaceTextures {
    int size = 1 << 20;
    std::vector<std::string> floors, walls, ceilings;
    static int floorDiv(int a, int b) { return a / b - (a % b != 0 && (a < 0) != (b < 0)); }
    glm::ivec2 squareOf(glm::ivec2 tile) const { return {floorDiv(tile.x, size), floorDiv(tile.y, size)}; }
    std::size_t square(glm::ivec2 tile) const { // tiles north/west of 0 (a grown grid) wrap round too
        const glm::ivec2 q = squareOf(tile);
        const long long n = q.x + 2LL * q.y;
        return static_cast<std::size_t>(((n % 1000003) + 1000003) % 1000003);
    }
    const std::string& floor(glm::ivec2 tile) const { return floors[square(tile) % floors.size()]; }
    const std::string& wall(glm::ivec2 openTile) const { return walls[(square(openTile) + 1) % walls.size()]; }
    const std::string& ceiling(glm::ivec2 tile) const { return ceilings[square(tile) % ceilings.size()]; }
};

// Outdoors: what colours the terrain mesh (levels.cpp builds it on load and again after sculpting).
struct TerrainLook {
    std::vector<std::vector<glm::vec2>> paths; // flattened tracks, drawn in pathColor
    glm::vec3 pathColor{0.62f, 0.5f, 0.36f}, grassTint{1.0f};
    float snowLine = 1e9f, uvScale = 4.0f;
};

struct GameContext {
    dangine::Registry registry;
    LoadStats loadStats; // the last loadLevel
    dangine::GridMap* map = nullptr;
    dangine::CollisionWorld* collision = nullptr;
    dangine::GridLighting lighting;
    SandboxAssets assets;
    dangine::Renderer* renderer = nullptr;
    Hud* hud = nullptr;
    Player* player = nullptr;
    dangine::Entity playerEntity = dangine::kNoEntity;

    std::string level;                          // current level name
    std::string levelTitle;                     // shown on the HUD
    LevelView view;
    std::optional<dangine::Heightfield> terrain; // outdoors only
    ChunkStreamer* chunks = nullptr;             // the overworld's terrain chunks (chunk_stream.h), owned by the game
    dangine::AreaGraph areas; // dungeons: the level's areas and portals (stage 3); empty outdoors
    TerrainLook terrainLook;                     // outdoors only
    std::map<std::string, SpawnPoint> spawns;   // named arrival points ("start", "crypt_door", ...)
    std::string levelOverride; // level JSON to load instead of the file, once (the editor's reload)
    std::string levelSource;   // the JSON the current level was built from (after generation)
    int galleryLeftOut = 0; // prefabs the gallery leaves out on purpose (its skip lists), for sb_exhibits_missing
    std::string levelPatch; // JSON merge patch for the next level load (dungeon gates), with "_for": level
    std::optional<Travel> travel;               // set by portalSystem
    dangine::Entity openShop = dangine::kNoEntity; // the merchant being talked to
    BiomeMap biomes; // outdoors: regions and their danger
    int danger = 1;  // underground: the level's monster level
    int region = -1; // biome the player is in (-1 = none yet)
    std::set<std::string> flags;           // world facts: "cleared:crypt", "quest:crypt:done", ...
    const QuestBook* questBook = nullptr;  // loaded once at start
    const ConversationBook* conversations = nullptr; // assets/dialogue, loaded once at start (conversation.h)
    Errand errand;
    SurfaceTextures surfaces; // grid levels
    // Editor marks, drawn by the game's own rendering (markTint): what the cursor / crosshair is
    // on is drawn brighter, the selection gold. Entities, or blocks by their index in "blocks".
    dangine::Entity highlight = dangine::kNoEntity;
    dangine::Entity selectedEntity = dangine::kNoEntity;
    int highlightBlock = -1;
    int selectedBlock = -1;
    // Debug cheats (debug menu, console: god, infammo, freeze): live views of their cvars.
    struct Cheats {
        const dangine::CVar* godVar = nullptr;
        const dangine::CVar* ammoVar = nullptr;
        const dangine::CVar* freezeVar = nullptr;
        bool god() const { return godVar && godVar->asBool(); }               // nothing hurts the player
        bool infiniteAmmo() const { return ammoVar && ammoVar->asBool(); }    // arrows are not used up
        bool freezeAI() const { return freezeVar && freezeVar->asBool(); }    // monsters stand still, never attack
    } cheats;
};
