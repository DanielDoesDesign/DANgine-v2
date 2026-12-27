#pragma once
// Player archetypes (archetypes_player/player_database.tres: light_player.tres): one row of
// assets/data/players.csv each, for the agents a game type creates (the player, its allies and the
// enemy team, BaseGameType.create_agent). The first row is the database's entries[0], the default.
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

struct PlayerArchetype {
    std::string id;
    int maxHealth = 100;     // AgentStatConfig.max_health
    std::string visualType;  // AgentVisualConfig: the ProtoMesh look (hidden in the source's visual)
    std::string visualId;
};

const std::vector<PlayerArchetype>& playerArchetypes();
// The archetype `id`, else the first (null when the table is empty).
const PlayerArchetype* findPlayerArchetype(std::string_view id);
void reloadPlayerArchetypes(const std::string& path);

} // namespace squadfare
