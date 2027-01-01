#pragma once
// The scene: what a running game holds besides its own rules. A World is one loaded level (its grid
// or terrain, collision, lighting, the meshes drawn for it, its areas and spawn points); the Scene is
// the session around it (the entity registry, the active World, the asset caches, the renderer, world flags, a pending
// level change, editor marks). Games keep their own state next to a Scene and pass it to systems.
// docs/design/ENGINE_SPLIT.md describes the move of these types out of the sandbox game.
#include <dangine/areas.h>
#include <dangine/assets.h>
#include <dangine/biomes.h>
#include <dangine/chunk.h>
#include <dangine/errands.h>
#include <dangine/collision.h>
#include <dangine/grid_map.h>
#include <dangine/environment.h>
#include <dangine/heightfield.h>
#include <dangine/prefabs.h>
#include <dangine/camera.h>
#include <dangine/registry.h>
#include <dangine/renderer.h>

#include <nlohmann/json_fwd.hpp>

#include <chrono>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dangine {

// What the renderer draws for the level itself (besides entities).
struct LevelView {
    struct Static {
        MeshHandle mesh = 0;
        TextureHandle texture = 0;
        bool block = false;  // a blockout shape: rebuilt on its own by the editor
        int blockIndex = -1; // which block (index into the level's "blocks"); one mesh each
        // Its shape's edges as lines (featureEdges), for the editor's edges-only wireframe; 0 on statics
        // whose edges another one carries (a dungeon's walls, floors and ceilings share one).
        MeshHandle edges = 0;
        // Streaming (docs/engine/streaming.md): the dungeon area it belongs to (AreaGraph id; -1: drawn
        // whatever is visible), or the terrain chunk it belongs to (chunked: removed with the chunk).
        int area = -1;
        bool chunked = false;
        ChunkKey chunk{};
        // Its world box (meshBounds of its mesh): drawn only when it meets the view frustum. None: always drawn.
        std::optional<AABB> bounds;
    };
    std::vector<Static> statics;
    FogSettings fog;
    WorldLight light;               // on lit meshes (MeshData::lit): the level's environment (environment.h)
    // The level kind leaves its light to the environment (the tile levels): the entities' light (the
    // sun, the map's ambient) comes from it too, and is worked out again when it changes.
    bool environmentLit = false;
    int shownLights = 0; // point and spot lights given to the renderer last frame (drawLevel)
    std::optional<SkySettings> sky; // outdoors; an environment's backdrop
    glm::vec3 clearColor{0.0f};
    float viewDistance = 120.0f;
};

// A named arrival point in a level.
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
    // "" when the level has none (not a grid level).
    const std::string& floor(glm::ivec2 tile) const { return pick(floors, square(tile)); }
    const std::string& wall(glm::ivec2 openTile) const { return pick(walls, square(openTile) + 1); }
    const std::string& ceiling(glm::ivec2 tile) const { return pick(ceilings, square(tile)); }
    static const std::string& pick(const std::vector<std::string>& list, std::size_t i) {
        static const std::string none;
        return list.empty() ? none : list[i % list.size()];
    }
};

// Outdoors: what colours the terrain mesh (built on load and again after sculpting).
struct TerrainLook {
    std::vector<std::vector<glm::vec2>> paths; // flattened tracks, drawn in pathColor
    glm::vec3 pathColor{0.62f, 0.5f, 0.36f}, grassTint{1.0f};
    float snowLine = 1e9f, uvScale = 4.0f;
};

// One loaded level.
struct World {
    std::string name;   // the level's file name (assets/maps/<name>.json)
    std::string title;  // shown on the HUD
    std::string description;        // the level's "description" (levels.h, LevelMeta)
    std::vector<std::string> modes; // the game modes it supports ("modes")
    std::string source; // the JSON it was built from (after generation)
    GridMap map;        // dungeons: the tile map; outdoors: the walk grid
    CollisionWorld collision;
    GridLighting lighting;
    LevelView view;
    std::optional<Heightfield> terrain;       // outdoors only
    TerrainLook terrainLook;                  // outdoors only
    AreaGraph areas;                          // dungeons: areas and portals; empty outdoors
    BiomeMap biomes;                          // outdoors: regions (empty in dungeons)
    std::map<std::string, SpawnPoint> spawns; // named arrival points ("start", "crypt_door", ...)
    SurfaceTextures surfaces;                 // grid levels
    bool sleeps = true;                       // false: nothing sleeps here (the level's "sleep": false; sleep.h)
    // The level's "format" (LevelMeta, level_pos.h; 2: placed entities' "pos" y read as written), and the
    // y each entity entry spawned at (NaN: not spawned), which the editor keeps when it upgrades a file.
    int format = 1;
    std::vector<float> entryHeights;
    // Scene levels (a Blender export, levels.h): the .glb (relative to the executable), its last write
    // time when loaded (hot reload), and the textures uploaded from its images (destroyed with the level).
    std::string scene;
    std::int64_t sceneStamp = 0;
    std::vector<TextureHandle> sceneTextures;
    // The level's environment (environment.h, applyEnvironment) and its day/night clock: the hour now,
    // the game time it was last moved at (-1: not yet), and the daylight (1 day, 0 night).
    Environment environment;
    float hour = 10.0f;
    double cycleTime = -1.0;
    float daylight = 1.0f;
};

// What the sleep system (sleep.h) asks the game. Bodies and Animators always count as sleepers.
struct SleepRules {
    std::function<bool(const Registry&, EntityId)> sleeper;  // also a sleeper (e.g. an AI); may be empty
    std::function<bool(const Registry&, EntityId)> fighting; // stays awake whatever the distance; may be empty
};

struct Scene;
class ChunkStreamer;
class Player;
struct Quest;
struct QuestBook;
struct ConversationBook;

// What quests and conversations (quests.h, conversation.h) ask the game. Each may be empty.
struct StoryHooks {
    // A quest is complete (after its banner): the payout (the sandbox: gems, items, experience).
    std::function<void(Scene&, const Quest&)> reward;
    // Conversation effect `give <item> [count]`: hands it out; its label for the log ("a potion"),
    // "" when the game has no such item.
    std::function<std::string(Scene&, const std::string& item, int count)> give;
    // A big centred title (a quest offered or complete).
    std::function<void(const std::string& title, const std::string& subtitle)> banner;
    // Runs one of the game's own conversation effects (declared with addConversationEffect, the
    // sandbox's "shop"): `words` is the effect split on spaces, the verb first.
    std::function<void(Scene&, EntityId self, const std::vector<std::string>& words)> effect;
};

// What level loading (levels.h) and streaming (chunk_entities.h outdoors, area_entities.h underground)
// ask the game. Each may be empty.
struct LevelHooks {
    // After a batch of entities spawned (a chunk or an area loading, scatter): the game's fix-ups.
    std::function<void(Scene&)> afterSpawn;
    // May an unloading area take this placed entity with it (it respawns when the area loads again)?
    // Empty: anything with a Body that is not Solid.
    std::function<bool(const Registry&, EntityId)> unloadable;

    // Loading. clearing: the level is about to be cleared (the registry still holds it).
    std::function<void(Scene&)> clearing;
    // Rewrite the parsed level before it is built (a generator, say); true when it did.
    std::function<bool(Scene&, nlohmann::json& level)> build;
    // The game's params on a spawned level entity (`entry`, its `index` in the level's "entities").
    std::function<void(Scene&, EntityId, const nlohmann::json& entry, int index)> entityParams;
    // After the geometry and the entities, before the blocks.
    std::function<void(Scene&, const nlohmann::json& level)> finish;
    // The level is in, the Player (the free camera's body) at the spawn point, nobody possessed
    // (scene.playerEntity none): the game sets up its play here (makePlayerEntity, a camera rig...).
    std::function<void(Scene&)> levelLoaded;
    // The player went to a level (enterLevel): the game's greeting (a title card, say).
    std::function<void(Scene&)> entered;
    // The `respawn` command: the player starts over; drop what the game keeps on scene.playerEntity
    // (it carries nothing across). The engine then clears the world flags and enters the level again.
    std::function<void(Scene&)> respawn;
    // Scattered prefabs that keep their own spacing (chunk_scatter.h: roaming creatures).
    std::function<bool(const Registry&, EntityId)> roamer;
};

// The session around the active World.
struct Scene {
    Registry registry;
    World world;
    AssetCache assets;      // textures, models, rigs and animation libraries, loaded once
    PrefabRegistry prefabs; // the game's recipes, by name
    SleepRules sleepRules;  // the game's additions to the sleep system
    LevelHooks levelHooks;  // the game's part in loading levels and streaming their entities
    Player* player = nullptr;        // placed by loadLevel (player.h)
    // The camera entity the scene draws through (camera/camera_lens.h; an iso rig's camera, a flying
    // one), set by the game; kNoEntity: the player's first-person camera. Read it through
    // activeCamera / activeViewCamera (camera/active_camera.h). A level load clears it.
    EntityId activeCamera = kNoEntity;
    // The camera the last frame was drawn through (set by the game host; a game with its own camera,
    // say a pixel camera, replaces it in Game::render). The editor's Tab mode picks with it.
    Camera drawnCamera;
    std::function<void(const std::string&)> say;                  // a line for the player (the game's HUD)
    std::function<bool(const Registry&, EntityId)> flashRed;        // drawn red this frame (the sandbox: just hurt)
    // Where a sprite or blob shadow at a world point is drawn (renderSystem): a pixel-art game moves it
    // onto its camera's texel grid, so moving sprites step a whole texel in line with the background.
    std::function<glm::vec3(const glm::vec3&)> drawSnap;
    std::function<void()> takeControl;            // a command drives the game now (level, cutscene): close the game's menu
    std::function<std::string(Scene&)> lookText;  // what the crosshair is on (the `look` command); empty: nothing
    const QuestBook* quests = nullptr;               // quests.h, loaded once by the game
    const ConversationBook* conversations = nullptr; // conversation.h, loaded once by the game
    StoryHooks story;                                // the game's part in quests and conversations
    Errand errand;                                   // the bot's current job (errands.h)
    std::map<std::string, ErrandKind> errandKinds;   // built in: visit, enter; the game adds its own
    ChunkStreamer* chunks = nullptr; // the overworld's terrain chunks (chunk_stream.h); outdoor levels need one
    Renderer* renderer = nullptr;
    EntityId playerEntity = kNoEntity;
    LoadStats loadStats;       // the last level load
    // A level load's progress as it runs, for a loading screen: the phase being built ("meshes",
    // "entities", "lighting", "done") and how far into it, 0..1. Empty: nobody watches. Report through
    // reportLoadProgress (a loader's long loops call it often; the listener throttles).
    std::function<void(std::string_view phase, float within)> loadProgress;
    int staticsDrawn = 0, staticsCulled = 0; // level meshes the last drawLevel drew, and skipped outside the view
    std::string levelOverride; // level JSON to load instead of the file, once (the editor's reload)
    std::string levelPatch;    // JSON merge patch for the next level load, with "_for": level
    std::optional<Travel> travel;
    std::set<std::string> flags; // world facts: "cleared:crypt", "quest:crypt:done", ...
    // Editor marks, drawn by the game's rendering: what the cursor / crosshair is on is drawn
    // brighter, the selection gold. Entities, or blocks by their index in the level's "blocks".
    EntityId highlight = kNoEntity;
    EntityId selectedEntity = kNoEntity;
    int highlightBlock = -1;
    int selectedBlock = -1;
};

inline void reportLoadProgress(Scene& scene, std::string_view phase, float within) {
    if (scene.loadProgress) scene.loadProgress(phase, within);
}

} // namespace dangine
