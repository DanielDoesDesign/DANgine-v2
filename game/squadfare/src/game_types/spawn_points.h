#pragma once
// The maps' spawn points (the source's SpawnPoint nodes in groups spawn_any, spawn_team1,
// spawn_team2, spawn_freeroam; the level files carry them as "spawn_point" entities with "groups"),
// and BaseGameType.find_spawn_from_map_group: a random one of a group.
#include <dangine/scene.h>

#include <glm/vec3.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

struct SpawnPoint {
    std::vector<std::string> groups;
};

// The "spawn_point" prefab (an editor folder "Spawns"), its groups from the level entry. The
// player_start counts as one too (its groups: spawn_any, spawn_freeroam).
void registerSpawnPoints(dangine::Scene& scene);

// A random spawn point of `group` (its feet); none when the level has none.
std::optional<glm::vec3> findSpawn(dangine::Scene& scene, std::string_view group);

} // namespace squadfare
