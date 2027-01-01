#pragma once
// TeamGame (Game/GameTypes/team_game.gd), under TowerD: on READY (the countdown starts) it spawns both
// teams through the agent factory, the player and allied_team_size - 1 AI on team 1 at spawn_team1
// points, enemy_team_size AI on team 2 at spawn_team2, all of the player archetype (light_player),
// and freezes them until the match starts. The player agent is made there, as the source's
// create_player (a level loads with nobody: docs/design/LEVEL_START.md); one already possessed (the
// console's sf_team_spawn in free roam) is moved to its team's spawn instead.
#include "agents/movement/move_rules.h"
#include "agents/player_archetypes.h"
#include "match/match.h"

#include <dangine/registry.h>
#include <dangine/scene.h>

#include <functional>
#include <vector>

namespace squadfare {

class TeamGame {
public:
    int alliedTeamSize = 3, enemyTeamSize = 3; // @export allied_team_size, enemy_team_size
    // Makes and possesses the player agent at `feet` (the level state's: its look, its tracker).
    std::function<void(dangine::Scene&, const glm::vec3& feet, const PlayerArchetype&)> spawnPlayer;
    // The console's sf_team_spawn (spawn both teams now) and watches sf_allies / sf_enemies.
    void init(dangine::Scene& scene, const MoveRules& rules);
    // Each tick after the match: pre-game freezes the player, READY spawns the teams frozen, the match's
    // start (the countdown at zero) frees them all.
    void update(dangine::Scene& scene, MatchState state);

private:
    void spawnTeams(dangine::Scene& scene);
    void setFrozen(dangine::Scene& scene, bool frozen);

    const MoveRules* rules_ = nullptr;
    MatchState last_ = MatchState::Free;
    std::vector<dangine::EntityId> allied_, enemy_;
    int allyCounter_ = 1, enemyCounter_ = 1; // ai_ally_counter, ai_enemy_counter
};

} // namespace squadfare
