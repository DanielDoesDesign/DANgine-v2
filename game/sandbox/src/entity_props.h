#pragma once
// Properties of a level file's entity entry ({"type", "pos"/"tile", "yaw", ...params}): a schema
// of the per-entity params the game reads (a table, derived from applyEntityParams in
// dungeons.cpp) and the ImGui widgets that edit them. "type", "pos", "tile" and "yaw" belong to
// the caller and are skipped here.
#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

enum class ParamKind {
    Level, // a level name (assets/maps/<name>.json)
    Spawn, // a spawn point name
    Flag,  // a game flag (quest:<id>:accepted, a dungeon's "clears" flag...)
    Text,  // a message shown to the player
};

struct ParamSpec {
    const char* key;
    ParamKind kind;
    const char* fallback; // the value the game uses when the key is absent
    const char* help;
};

// The params entities of `type` understand; types without any get the common set.
std::span<const ParamSpec> entityParamSpecs(std::string_view type);
const ParamSpec* findEntityParam(std::string_view type, std::string_view key);

// Level names (file stems of *.json in `mapsDir`), sorted.
std::vector<std::string> levelNames(const std::filesystem::path& mapsDir);
// Flags the levels in `mapsDir` use: entity "requires" and level "clears", sorted, unique.
std::vector<std::string> listFlags(const std::filesystem::path& mapsDir);

struct EditContext {
    std::vector<std::string> levels;      // suggestions for Level params (levelNames)
    std::vector<std::string> flags;       // suggestions for Flag params (listFlags)
    std::filesystem::path mapsDir;        // reads a "to" level's exit spawn to suggest a "door"; may be empty
    std::function<void()> onBeforeChange; // called once before the first change of an edit gesture (undo)
};

// Draws the entry's params (known ones with their widgets, unknown keys as raw JSON), an
// "Add parameter" combo and remove buttons. Returns true when the entry changed this frame.
bool editEntityProperties(nlohmann::ordered_json& entry, const EditContext& ctx);
// A chest's loot table ("loot": rows of item, count, chance; loot.h): one row per item with a
// remove button, "Add item", and "Use the default" to drop the chest's own table. True when it changed.
bool editLootTable(nlohmann::ordered_json& entry, const EditContext& ctx);
