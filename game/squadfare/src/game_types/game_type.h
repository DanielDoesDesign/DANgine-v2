#pragma once
// The game types (Game/GameTypes/, picked in gameplay_scene.gd by the level select's mode):
//   War       TowerDGame: TeamGame (both teams spawned through the agent factory on READY, frozen
//             through the countdown) over CompGameType (pre-game, countdown, running, post-game;
//             match/match.h), won or lost when a Command falls.
//   FreeRoam  FreeRoamGameType: the player alone at a spawn_freeroam point, no match.
// CTF and Deathmatch have no game type in the source yet: they play as FreeRoam, its default.
// The mode comes from sf_game_type (the level select sets it; a level started directly is FreeRoam,
// LevelMeta.default_mode's default, as SceneRouter.go_to_game does).
namespace squadfare {

enum class GameTypeId { FreeRoam, War, Ctf, Deathmatch }; // LevelMeta.GameTypeID

GameTypeId currentGameType();

} // namespace squadfare
