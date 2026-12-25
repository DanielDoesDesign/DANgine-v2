#pragma once
// Prefabs: a game's named recipes that assemble components into an entity ("chest", "torch"...).
// The game fills in the registry (Scene::prefabs) once; the engine's level loading, streaming,
// cutscenes and editor spawn through it and never name a prefab themselves. Functions rather than a
// table, because a game's list can change while it runs (a data-table row can be a prefab).
#include <dangine/registry.h>

#include <glm/vec3.hpp>

#include <functional>
#include <string_view>
#include <vector>

namespace dangine {

struct PrefabRegistry {
    // Every prefab name, in the game's order (the editor's palette).
    std::function<const std::vector<std::string_view>&()> names;
    // Creates `kind` at `position` (feet) facing `yawDeg`; kNoEntity for an unknown kind.
    std::function<Entity(std::string_view kind, const glm::vec3& position, float yawDeg)> spawn;

    // spawn, or kNoEntity when no game has registered.
    Entity create(std::string_view kind, const glm::vec3& position, float yawDeg = 0.0f) const {
        return spawn ? spawn(kind, position, yawDeg) : kNoEntity;
    }
    // names, or an empty list when no game has registered.
    const std::vector<std::string_view>& list() const {
        static const std::vector<std::string_view> none;
        return names ? names() : none;
    }
};

} // namespace dangine
