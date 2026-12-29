#pragma once
// Prefabs: a game's named recipes that assemble components into an entity ("chest", "torch"...).
// The game fills in the registry (Scene::prefabs) once; the engine's level loading, streaming,
// cutscenes and editor spawn through it and never name a prefab themselves. Functions rather than a
// table, because a game's list can change while it runs (a data-table row can be a prefab).
#include <dangine/registry.h>

#include <glm/vec3.hpp>

#include <algorithm>
#include <functional>
#include <string>
#include <unordered_map>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;

// What a level-file param of a prefab holds (the editor offers suggestions by kind).
enum class ParamKind {
    Level, // a level name (assets/maps/<name>.json)
    Spawn, // a spawn point name
    Flag,  // a game flag (quest:<id>:accepted, a dungeon's "clears" flag...)
    Text,  // a message shown to the player
    Choice, // one of a named list the game fills (registerParamChoices): the editor shows a dropdown
};

// One param a prefab reads from its level-file entry ({"type", "pos", "yaw", ...params}).
struct ParamSpec {
    const char* key;
    ParamKind kind;
    const char* fallback; // the value the game uses when the key is absent
    const char* help;
    const char* list = nullptr; // Choice: the list's name (paramChoices)
};

// Named lists of choices for Choice params, filled by the game (its data: characters, weapons...),
// read by the editor's Properties dropdowns. `fn` is called each time the list is shown.
inline std::unordered_map<std::string, std::function<std::vector<std::string>()>>& paramChoiceLists() {
    static std::unordered_map<std::string, std::function<std::vector<std::string>()>> lists;
    return lists;
}
inline void registerParamChoices(const std::string& list, std::function<std::vector<std::string>()> fn) {
    paramChoiceLists()[list] = std::move(fn);
}
inline std::vector<std::string> paramChoices(std::string_view list) {
    const auto it = paramChoiceLists().find(std::string(list));
    return it == paramChoiceLists().end() ? std::vector<std::string>{} : it->second();
}

struct PrefabRegistry {
    // Every prefab name, in the game's order (the editor's palette).
    std::function<const std::vector<std::string_view>&()> names;
    // Creates `kind` at `position` (feet) facing `yawDeg`; kNoEntity for an unknown kind.
    std::function<EntityId(std::string_view kind, const glm::vec3& position, float yawDeg)> spawn;
    // Optional, for the editor: the params `kind` reads from its level entry, and the outliner
    // folder it goes in ("" or unset: "Level").
    std::function<std::span<const ParamSpec>(std::string_view kind)> params;
    std::function<std::string_view(std::string_view kind)> group;
    std::vector<std::string_view> groups; // the folders in order (others follow them; "Level" last unless listed)
    // Optional, for the editor's thumbnails: a new, empty scene with the same recipes, kept alive by
    // the pointer, that prefabs are spawned into one at a time.
    std::function<std::shared_ptr<Scene>()> scratch;
    // The engine's own prefabs (lights, primitives): the editor's Place panel lists these, a game's
    // place panel the rest (Editor::placePalette).
    std::vector<std::string_view> engineOwned;

    bool isEngine(std::string_view kind) const { return std::ranges::find(engineOwned, kind) != engineOwned.end(); }
    std::span<const ParamSpec> paramsOf(std::string_view kind) const { return params ? params(kind) : std::span<const ParamSpec>(); }
    std::string_view groupOf(std::string_view kind) const {
        const std::string_view g = group ? group(kind) : std::string_view();
        return g.empty() ? std::string_view("Level") : g;
    }

    // spawn, or kNoEntity when no game has registered.
    EntityId create(std::string_view kind, const glm::vec3& position, float yawDeg = 0.0f) const {
        return spawn ? spawn(kind, position, yawDeg) : kNoEntity;
    }
    // names, or an empty list when no game has registered.
    const std::vector<std::string_view>& list() const {
        static const std::vector<std::string_view> none;
        return names ? names() : none;
    }
};

} // namespace dangine
