#pragma once
// Properties of a level file's entity entry ({"type", "pos"/"tile", "yaw", ...params}): the ImGui
// widgets that edit the params a prefab reads (the game's ParamSpecs, prefabs.h), with suggestions
// for levels, spawns and flags. "type", "pos", "yaw", "scale" and the context's ownKeys belong to
// the caller and are skipped here.
#include <dangine/prefabs.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// Level names (file stems of *.json in `mapsDir`), sorted.
std::vector<std::string> levelNames(const std::filesystem::path& mapsDir);
// Flags the levels in `mapsDir` use: entity "requires" and level "clears", sorted, unique.
std::vector<std::string> listFlags(const std::filesystem::path& mapsDir);

struct EditContext {
    std::function<std::span<const ParamSpec>(std::string_view type)> specs; // the params of a type (PrefabRegistry::paramsOf)
    std::vector<std::string> ownKeys;     // keys another panel edits (the sandbox: a chest's "loot")
    std::vector<std::string> levels;      // suggestions for Level params (levelNames)
    std::vector<std::string> flags;       // suggestions for Flag params (listFlags)
    std::filesystem::path mapsDir;        // reads a "to" level's exit spawn to suggest a "door"; may be empty
    std::function<void()> onBeforeChange; // called once before the first change of an edit gesture (undo)
};

// The spec of `key` for entities of `type`, or null.
const ParamSpec* findParam(const EditContext& ctx, std::string_view type, std::string_view key);

// Draws the entry's params (known ones with their widgets, unknown keys as raw JSON), an
// "Add parameter" combo and remove buttons. Returns true when the entry changed this frame.
bool editEntityProperties(nlohmann::ordered_json& entry, const EditContext& ctx);

// For other property panels (undo grouping): a one-shot change (a combo pick, a button), and a
// widget that changes every frame it is dragged (one onBeforeChange per gesture). Returns `changed`.
void propsOneShot(const EditContext& ctx);
bool propsContinuous(const EditContext& ctx, bool changed);

} // namespace dangine
