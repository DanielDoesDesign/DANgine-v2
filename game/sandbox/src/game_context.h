#pragma once
// Everything the sandbox's systems share: the registry, the level, shared assets and the
// player. Systems take this instead of reaching for globals.
#include "biomes.h"
#include "components.h"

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

namespace dangine { class ChunkStreamer; }
class Hud;
class Player;

// The sandbox's own fixed assets, loaded at start (the shared caches are the Scene's AssetCache).
struct SandboxAssets {
    dangine::TextureHandle torch = 0, stairsUp = 0, grass = 0;
    dangine::ModelAsset chest, chestOpen, slime, crypt, house, well, stall;
    bool load(dangine::Renderer& r, dangine::AssetCache& cache);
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
    GameContext(); // registers the game's prefab recipes and sleep rules in the scene (game_context.cpp)
    GameContext(const GameContext&) = delete; // scene.prefabs refers back to this context
    GameContext& operator=(const GameContext&) = delete;

    dangine::Scene scene;
    SandboxAssets assets;
    Hud* hud = nullptr;
    Player* player = nullptr;
    dangine::ChunkStreamer* chunks = nullptr; // the overworld's terrain chunks (chunk_stream.h), owned by the game
    int galleryLeftOut = 0; // prefabs the gallery leaves out on purpose (its skip lists), for sb_exhibits_missing
    dangine::Entity openShop = dangine::kNoEntity; // the merchant being talked to
    std::vector<int> biomeDanger; // outdoors: each of scene.world.biomes' danger (biomes.h)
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
