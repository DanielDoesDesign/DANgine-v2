# Parked questions (while the user is away, 2026-12-27)

Things decided provisionally so the work could go on, or waiting on an answer. Each says what was
done and what to confirm.

1. **Mouse side buttons (engine input).** The source binds dodge to mouse X2 and place mode to
   mouse X1. The engine's `Key` has only Mouse 1–3. Add "Mouse 4" / "Mouse 5" to the engine input?
   Until then dodge stays on Space and placement on B.
2. **SelfHit and grenade health went into the engine combat module** (`damage.h` `SelfHit`,
   `ProjectileSpec::health` / `impactDamage`). They mirror the source's agent.gd and grenade.gd,
   and `applyHit` had no hook for the game to veto a self-hit. Confirm the engine side, or move them.
4. **Mobs had no knockback at all.** Hits only moved the player and physics bodies, not the probed
   bodies mobs use. Added knockback to the engine's `ProbedBody` (occupancy module), the source's
   probed_body_system and base_movement.gd: mass divides it, damp eases it, the launch is vertical.
   Confirm the engine side. Mob separation (`separation_strength`/`radius`) is in mobs.csv but not
   wired yet: the brain has no neighbour query.
3. **Knockback halved** in projectiles.csv, explosions.csv and guns.csv (source values x 0.5).
   Tune further with `sf_reload_data`.
5. **Screens' widgets are game side for now** (`game/squadfare/src/ui/screens/widgets.*`: button,
   "< value >" selector, text wrap, the pointer on the pixel camera's screen canvas). The plan puts
   "engine UI layout widgets" in the engine (step 16). Move them into the engine (a module, or
   `draw.h`) now, or keep them in the game until the screens settle?
6. **Team pick on the level select.** The source picks only game type and map; you said the game is
   team based, so the level select also picks BLUE / RED. It is stored (`sf_team`) but the player
   stays on team 1: which team you play changes Commands, spawners and gold, so it waits for you.
7. **Main menu backdrop.** The source shows `Assets/images/bg3.jpg`; ours dims the loaded level
   behind (`sf_start_level`). Copy bg3.jpg across instead? OPTIONS does nothing, as in the source.
8. **`Hidden` went into the engine core** (`components.h`; drawing skips it and its children). The
   source hides a dead agent's body; the engine had no way to hide an entity. Confirm the engine side.
9. **AI agents have no ammo in the source.** AdvancedAIAgent's Inventory has no starting_ammo and its
   GunController equips the Disc Launcher (discs), so in the source the AI teammates and enemies never
   fire. Ported exactly: they hold range but their trigger does nothing. Give them the player's
   starting ammo (one line in `agent_factory.cpp`)?
10. **Teams respawn where they fell.** TeamGame has no get_spawn_point override, so in War mode
   respawning agents stand up in place (BaseGameType warns and returns null). Ported exactly; use
   `spawn_team1` / `spawn_team2`?
11. **Engine: `r_window_size <w> <h>`.** The settings menu's RESOLUTION sizes the window
   (DisplayServer.window_set_size), so the engine gained a console command for it (engine.cpp, next to
   `pause`). Engine side, as made; or should the game call SDL itself?
12. **Overlay manager: game side for now.** Health bars live in `ui/overlays/health_bars` (game), using
   the engine's anchor. DECISIONS left "a per-thing overlay manager (health bars, agent overlays,
   visibility rules)" open between engine and game; move it into `dangine_pixelcam` if other games want it?
13. **The AI agents hop on their jetpacks.** ai_brain.gd jets whenever its ForwardRay collides, and the
   ray is a bare RayCast3D: Godot's default points 1 m straight down, so it hits the ground almost
   always. Ported as written (the allies and enemies bob up and down on their jets). Was the ray meant to
   point forward (an obstacle ahead, as its name says)? If so, how far?
14. **Brain tasks: game side.** The task queue (brain/tasks/) went into `agents/brain/ai_brain` with a
   console command (`sf_task`), as nothing in the source pushes tasks. The engine has `dangine/ai/brain.h`
   (registerBrain, Blackboard); should a priority task queue live there for other games (and GOAP)?
15. **Tile editing: the mechanism in the engine, the tools in the game.** `dangine_tiles` gained
   editableTileMap / rebuildTileChunks / currentTileSidecar (any tile game can edit its map); the brush,
   the paint modes and the source's height patterns are Squadfare's editor layer (`editor/tile_editor`),
   as the plan said. Or should the tools become an opt-in engine editor module (edmod) for other games?
    **Answered (2026-12-27):** the ray points forward, the way the torso faces, not down. Done in ai_brain.cpp.

## Answers (2026-12-27)

- 1: yes, Mouse 4 / 5 in the engine; also bindable keys, in the Quick Edit menu for now (not in game).
- 2: keep in the engine. 3: keep (physics and impulses are engine driven, other games may use them).
- 4 (old 5, widgets): leave the UI as it is; proper UI libraries to be researched later. Advice in
  `docs/design/UI.md`. The current buttons barely register.
- 5 (old 8, Hidden): "the time till it gets cleaned up has to do with the agent/dead body in its dead
  state: game, unless you are talking about entity removal." The timing already is game side
  (respawn.cpp hides after 2 s); the engine part is only "do not draw" (the draw loop must skip it),
  nothing is removed. Left as it is until confirmed; the alternative is the game stripping and
  restoring the body's visual components.
- 6 (old 11, r_window_size): keep. 7 (old 12, overlays): game.
- Still open: 9, 10 (AI ammo, respawn place), knockback halved, 6 (team pick), 7 (menu pictures),
  and the side of the interaction system and of items / pickups.
