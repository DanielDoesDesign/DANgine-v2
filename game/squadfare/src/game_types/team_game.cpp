#include "game_types/team_game.h"

#include "agents/agent_factory.h"
#include "agents/brain/ai_brain.h"
#include "common/team.h"
#include "game_types/spawn_points.h"

#include <dangine/agent.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/log.h>
#include <dangine/player.h>

#include <format>

namespace squadfare {

using namespace dangine;

void TeamGame::init(Scene& scene, const MoveRules& rules) {
    rules_ = &rules;
    Scene* s = &scene;
    console().addCommand("sf_team_spawn", "sf_team_spawn: spawn both teams now (team_game.gd _spawn_teams), unfrozen",
                         [this, s](const Console::Args&, std::string& out) {
                             spawnTeams(*s);
                             out += std::format("allies {}, enemies {}\n", allied_.size(), enemy_.size());
                         });
    watch("sf_allies", [this, s] {
        int n = 0;
        for (EntityId e : allied_) n += s->registry.alive(e) ? 1 : 0;
        return n;
    }, "TeamGame: allied AI agents alive");
    watch("sf_enemies", [this, s] {
        int n = 0;
        for (EntityId e : enemy_) n += s->registry.alive(e) ? 1 : 0;
        return n;
    }, "TeamGame: enemy AI agents alive");
}

void TeamGame::update(Scene& scene, MatchState state) {
    if (state == last_) return;
    if (state == MatchState::PreGame) { // pre-game: no one moves until the countdown hits zero (the player; the teams spawn on READY)
        allied_.clear(); // a new level: the last one's agents are gone (their ids may be reused)
        enemy_.clear();
        setFrozen(scene, true);
    }
    if (last_ == MatchState::PreGame && state == MatchState::Countdown) { // _on_countdown_started
        spawnTeams(scene);
        setFrozen(scene, true);
    }
    if (state == MatchState::Running) setFrozen(scene, false); // _on_match_started
    last_ = state;
}

void TeamGame::spawnTeams(Scene& scene) {
    allied_.clear();
    enemy_.clear();
    const PlayerArchetype* arch = findPlayerArchetype("light_player"); // allied_ / enemy_archetype_id
    if (!arch || !rules_) {
        log::warn("squadfare: team game: no player archetype (assets/agents, a player archetype)");
        return;
    }
    // The player, on team 1 at its spawn (create_player(1, get_spawn_for_team(1)...)).
    const auto at = findSpawn(scene, "spawn_team1");
    if (controlledAgent(scene).valid()) { // already here (sf_team_spawn in free roam): moved
        if (at && scene.player) scene.player->teleport(*at);
        applyPlayerArchetype(scene, scene.playerEntity, *arch);
    } else if (spawnPlayer) {
        spawnPlayer(scene, at.value_or(scene.player ? scene.player->body().position : glm::vec3(0.0f)), *arch);
    }
    for (int i = 0; i < alliedTeamSize - 1; ++i)
        if (const auto at = findSpawn(scene, "spawn_team1"))
            allied_.push_back(spawnAiAgent(scene, *rules_, *arch, kPlayerTeam, std::format("ALLIED_AI_{}", allyCounter_++), *at));
    for (int i = 0; i < enemyTeamSize; ++i)
        if (const auto at = findSpawn(scene, "spawn_team2"))
            enemy_.push_back(spawnAiAgent(scene, *rules_, *arch, kEnemyTeam, std::format("ENEMY_AI_{}", enemyCounter_++), *at));
    log::info("squadfare: teams spawned: {} allied AI and the player, {} enemy AI", allied_.size(), enemy_.size());
}

void TeamGame::setFrozen(Scene& scene, bool frozen) {
    Registry& reg = scene.registry;
    std::vector<EntityId> all = allied_;
    all.insert(all.end(), enemy_.begin(), enemy_.end());
    all.push_back(scene.playerEntity); // allied_team holds the player too
    for (EntityId e : all) {
        if (!reg.alive(e)) continue;
        if (frozen && !reg.has<Frozen>(e)) reg.add<Frozen>(e);
        if (!frozen && reg.has<Frozen>(e)) reg.remove<Frozen>(e);
    }
}

} // namespace squadfare
