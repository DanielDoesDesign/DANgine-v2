#pragma once
// Everything the sandbox's systems share: the registry, the level, shared assets and the
// player. Systems take this instead of reaching for globals.
#include "biomes.h"
#include "components.h"

#include <dangine/bbmodel.h>
#include <dangine/dangine.h>
#include <dangine/frustum.h>
#include <dangine/scene.h>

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

// The sandbox's state: the engine's Scene (registry, active World, flags, travel, editor marks) plus
// what only this game has.
struct GameContext {
    dangine::Scene scene;
    SandboxAssets assets;
    Hud* hud = nullptr;
    Player* player = nullptr;
    ChunkStreamer* chunks = nullptr; // the overworld's terrain chunks (chunk_stream.h), owned by the game
    int galleryLeftOut = 0; // prefabs the gallery leaves out on purpose (its skip lists), for sb_exhibits_missing
    dangine::Entity openShop = dangine::kNoEntity; // the merchant being talked to
    BiomeMap biomes; // outdoors: regions and their danger
    int danger = 1;  // underground: the level's monster level
    int region = -1; // biome the player is in (-1 = none yet)
    const QuestBook* questBook = nullptr;  // loaded once at start
    const ConversationBook* conversations = nullptr; // assets/dialogue, loaded once at start (conversation.h)
    Errand errand;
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
