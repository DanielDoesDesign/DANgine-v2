#pragma once
// Levels: data files in assets/maps/<name>.json. A file with "grid" is a dungeon (tile map);
// one with "terrain" is an outdoor area (heightfield, sky, scattered props); one with "scene" is a
// scene level, its geometry a Blender export ("scene": "levels/<name>.glb", scene_level.h); modules add
// their own kinds (registerLevelLoader: dangine_tiles' "tiles": "maps/<name>.tiles"). Loading clears the
// registry and rebuilds everything for the level. The game takes part through Scene::levelHooks
// (what carries across, generators, its entity params, the player); an outdoor level needs
// Scene::chunks.
#include <dangine/environment.h>
#include <dangine/scene_commands.h>
#include <dangine/scene.h>

#include <functional>
#include <nlohmann/json_fwd.hpp>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace dangine {

// A level's metadata, from its JSON: "title" (shown on the HUD; the "name" field without one, else the
// file name), "description", "modes" (the game modes it supports, the game's own names) and "format"
// (how its entities are placed, level_pos.h: 2 keeps "pos" as [x, y, z]; 1, an older file without the
// key, stands them on the floor). Every kind of level may carry them; loadLevel copies them into World
// (title, description, modes, format).
struct LevelMeta {
    std::string title;
    std::string description;
    std::vector<std::string> modes;
    int format = 1;
};
// Reads the metadata from a parsed level; `fileName` is the title of last resort. Missing or mistyped
// fields stay empty.
LevelMeta readLevelMeta(const nlohmann::json& level, const std::string& fileName);

// The loader of a level kind an engine module adds (dangine_tiles: tile maps): loadLevel builds a level whose JSON the
// kind `matches` with its `load`, instead of a grid, terrain or scene level. `load` runs after the old level
// is cleared and LevelHooks::build; it fills the World (collision, view.statics, map, spawns via a
// "player_start" entity...) and returns false (logged) on failure, as the built-in kinds do. `clear` runs
// whenever any level is cleared (drop the kind's own state; World is cleared by the engine).
struct LevelLoader {
    std::string name; // replaces a kind registered under the same name
    std::function<bool(const nlohmann::json& level)> matches;
    std::function<bool(Scene&, const nlohmann::json& level)> load;
    std::function<void(Scene&)> clear;
    bool outdoors = false; // its default haze is the terrain's (light, high) rather than a dungeon's
};
void registerLevelLoader(LevelLoader kind);
// The registered kind matching `level`, or null (a grid, terrain or scene level).
const LevelLoader* findLevelLoader(const nlohmann::json& level);

// One metadata field of a game's levels, as the studio's New level and Level info dialogs edit it:
// a string ("title"), a longer text ("description"), or a set of choices kept as an array of
// strings ("modes": "war", "free"), or a size of two whole numbers kept as [w, h] ("size").
struct LevelMetaField {
    enum class Kind { Text, Paragraph, Choices, Size };
    std::string key, label;
    Kind kind = Kind::Text;
    std::vector<std::pair<std::string, std::string>> choices; // Choices: value, label
    std::string help;
    std::pair<int, int> initialSize{1, 1}; // Size: what New level starts it at
    bool newOnly = false;                  // asked in New level only (what the level is made with), not in Level info
};

// The game's level format. Each game made with DANgine has its own (its code in game/<name>/src/levels/,
// docs/GAME_LAYOUT.md): the files' extension in assets/maps (Squadfare ".SFlevel"; ".json" by default),
// whether only the kinds it registers load (true: a level no registered kind matches fails, never
// falling back to the engine's grid, terrain or scene formats), its metadata fields, and how the
// studio's dialogs describe and create its levels. Set once, before the first level loads.
struct LevelFiles {
    std::string extension = ".json";
    bool onlyRegisteredKinds = false;
    std::vector<LevelMetaField> meta = {{"title", "Title", LevelMetaField::Kind::Text, {}, "The level's name, as players see it."},
                                        {"description", "Description", LevelMetaField::Kind::Paragraph, {}, ""}};
    // The Open level dialog's Kind and Size for a level's JSON. Empty: "level", and no size.
    std::function<std::string(const nlohmann::json& level)> kind, size;
    // A new level's document from its file name and its metadata (the fields above). Empty: the name, the
    // metadata and no entities (newLevelDocument).
    std::function<nlohmann::ordered_json(const std::string& name, const nlohmann::ordered_json& meta)> create;
    // The environment a level without its own "environment" (or a key of it) gets (environment.h).
    Environment environment;
};
void setLevelFiles(LevelFiles files);
const LevelFiles& levelFiles();
std::string levelFileName(const std::string& name); // name + the extension
// A new level of the game's format (levelFiles().create, else {"name", the metadata, "entities": []}).
nlohmann::ordered_json newLevelDocument(const std::string& name, const nlohmann::ordered_json& meta);
// The Open dialog's words for a level: levelFiles().kind / size, else "level" and "".
std::string levelKindOf(const nlohmann::json& level);
std::string levelSizeOf(const nlohmann::json& level);

// Loads `name`; the Player (its own body: the free camera) stands at spawn point `spawn` ("start" if
// unknown). Nobody is possessed: scene.playerEntity is none until the game makes one
// (docs/design/LEVEL_START.md); levelHooks.levelLoaded runs last. False (logged) on failure: a missing or unparsable file leaves the old level; one that fails while
// building leaves it cleared.
bool loadLevel(Scene& scene, const std::string& name, const std::string& spawn = "start");
// A new scene.playerEntity where the Player stands (Name "player", a Transform): a game that has its
// player arrive with the level (the sandbox, the visitor) calls it from levelHooks.levelLoaded.
EntityId makePlayerEntity(Scene& scene);
// The player goes to a level (a door, a portal, the `level` command): loadLevel, then levelHooks.entered
// (the game's greeting). The editor's reloads call loadLevel alone.
bool enterLevel(Scene& scene, const std::string& name, const std::string& spawn = "start");
// Frees the scene's level: its background jobs dropped (their late commits ignored), its meshes and
// textures, its entities. The scene machine calls it before it frees a scene. Nothing without a renderer.
void unloadLevel(Scene& scene);

// One entry of an outdoor level's "entities" (its `index` in the list) spawned on the terrain, with its
// pose, scale, LevelRef, rig params and the game's (levelHooks.entityParams); kNoEntity (logged) for an unknown type.
// Entities a prefab brings along (a crypt's torches) are created right after it.
EntityId spawnOutdoorEntity(Scene& scene, const nlohmann::json& entry, int index);
// Spawns the loaded map's placed entity `index` (scene.world.map.entities) with its params from `entries`
// (the level file's "entities"): scale, LevelRef, rig params, the game's params, tilt. Loading does this for
// every entry; area streaming (area_entities.h) for one area's. kNoEntity for an unknown type.
EntityId spawnMapEntity(Scene& scene, std::size_t index, const nlohmann::json& entries);
// An entry's params onto its live entity again, as spawning applies them (tilt, rig params, the panel's,
// the game's levelHooks.entityParams: a building's team), without a respawn: the editor's Properties.
// Its position, yaw and scale are not touched (the editor sets those live itself).
void applyEntryParams(Scene& scene, EntityId e, const nlohmann::json& entry, int index);
// Parents in level files: an entry with "parent": <index of another entry> hangs under that entity
// (scene_node.h), its "pos" ([x, z] with "lift" as y, or [x, y, z]) and angles local to the parent.
// Loaders call it after spawning; a parent not spawned (another area) leaves the child where it is.
// Bodies do not follow a parent (physics owns their poses): parent visuals, lights, markers.
void linkLevelParents(Scene& scene, const nlohmann::json& entries);

// Adds one editor "sculpt" stroke ({pos, radius, height}) to the live outdoor terrain: its heights,
// its mesh (same colours as on load), and whatever stands on the ground moves up or down with it.
// The same as reloading the level with the stroke appended to "sculpt", in a few milliseconds.
void sculptTerrain(Scene& scene, glm::vec2 centre, float radius, float height);

// Once a frame: when the loaded scene level's .glb has changed on disk (a Blender export), reloads the
// level, keeping the player where it stands and looks; the entities are rebuilt where the level places
// them. Checks twice a second; a file that does not read yet (half written) is skipped until it changes
// again. True when it reloaded.
bool reloadChangedScene(Scene& scene);

// Phase names loadLevel marks (watches ld_ms_<phase>); a phase a level does not reach stays 0.
inline constexpr const char* kLoadPhases[] = {"read", "parse", "clear", "generate", "geometry", "terrain", "entities", "scatter",
                                              "walkgrid", "lighting", "meshes", "upload", "edges", "blocks", "player"};

// The scene's watches: the last level load (ld_ms_total, ld_ms_<phase>, ld_ms_assets, ld_asset_loads,
// ld_entities, ld_colliders, ld_statics), the level (ld_outdoors, ld_texture_squares, ld_scene,
// ld_scene_reloads), the loaded grid
// (map_w, map_h, map_origin_c, map_origin_r), sleep (sl_awake, sl_asleep), areas (ar_entities_tracked,
// ar_player_area), drawing (r_statics_drawn, r_statics_culled) and the mouse (in_captured).
void registerSceneWatches(const Scene& scene);
// The same on whatever scene `source` gives each time (0 without one).
void registerSceneWatches(SceneSource source);

} // namespace dangine
