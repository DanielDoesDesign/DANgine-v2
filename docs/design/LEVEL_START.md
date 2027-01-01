# Level start: a level loads with nobody in it

Status: **under way** (2026-12-31). **Done** (2026-12-31): steps 1 to 5.

## Why

The engine grew out of the first-person sandbox, where the player is the level's visitor: every
level load made `scene.playerEntity` at the `player_start` (levels.cpp) and called the game's
`playerArrived`. The editor grew on top of that, and the Squadfare port kept it: Squadfare's hook
wires that entity as the possessed player agent and builds the camera rig on it, and War moves the
existing player to its team's spawn and freezes it through pre-game.

The source does not work that way. Free roam's `FreeRoamGameType.init` creates the player agent
(`create_player`) at a `spawn_freeroam` point. War's `TeamGame` spawns nobody at load: on READY (the
countdown) it creates the player agent and both AI teams, frozen, then points the camera at the
player (`main_camera.set_target`). Until then the camera sits where the scene put it.

The rule from here: **a level loads with nobody possessed.** The camera is free, placed somewhere
specific (a background camera) before the game and after it; the game mode decides when an agent
exists and when the local player possesses it. A controlled player is never a requirement for a
level to load (the studio's Playground loads a level with no game mode and spawns what it wants).

## Steps

1. **The engine stops making the player** (engine). `loadLevel` no longer creates
   `scene.playerEntity`; the Player (its own body: the free camera) still stands at the spawn point.
   `LevelHooks::playerArrived` becomes `levelLoaded`: the level is in, nobody possessed. For now
   Squadfare's hook makes the player entity itself and wires it as before (the parked sandbox's
   too), so play is unchanged; the steps below move it to the game modes. Engine readers of
   `playerEntity` already cope with none (a registry lookup of no entity is null).
2. **The background camera** (game). **Done:** while nobody is possessed (pre-game, post-game, a
   level with no game mode) the camera rig looks at the level's middle on its floor
   (`backgroundFocus`: the tile map's middle, else the start spawn), at the game's usual iso angle;
   it follows the possessed agent when there is one (`rigFocus`). Later, by the user's call: a
   level entity `camera_start` (position, facing, zoom) to place it.
3. **Done:** the level loads with nobody; `spawnPlayerAgent` (agent_factory) makes and possesses the
   player with the agent kit the bots share (`addAgentKit`; Combat no longer dresses a "new player
   entity"). Free roam (CTF, Deathmatch) makes it in `levelLoaded` where the level put the Player (its
   start); War on READY at `spawn_team1`; post-game calls the engine's new `unpossess` and the rig
   glides to the background focus while the rest stays paused. **Game modes spawn and possess** (game), as the source. Free roam: on start, spawn the player
   agent at a `spawn_freeroam` point and possess it. War: the pre-game panel over the background
   camera; READY spawns both teams, the player's agent possessed and followed; post-game unpossesses,
   back to the background camera. Agents are made by one kit for the player and the bots
   (AGENT_KIT.md step 1), done here.
4. **Done:** a game type `none` (a level's mode "none"; the level select lists none of them): the
   level loads with nobody and no match, and `sf_subject` (player, nothing, or a mobs.csv archetype
   with no brain) stands at its middle (game_types/subject). test_box is mode none; the Playground
   panel's pick box sets it (kept with the tab), swapped in the running level on its next frame.
   The pre-game pull-back is War's only. The studio's Play needed no change: free roam makes the
   player at load and Play takes it to the start, War plays from its pre-game. **The studio and Quick Edit** (editor). Play in the studio starts the level's game mode, not "the
   level from the player start". Quick Edit checked with nobody possessed. The Playground loads with
   no game mode and nobody in it; its panel spawns what is picked.
5. **Done:** scene.md, agents.md, cameras.md, Squadfare's game.md, movement.md and towerd.md, editor.md.

Each step is built, handed over to play, then the next.
