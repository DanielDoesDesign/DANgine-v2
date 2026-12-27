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
8. **Gun models are built but not shown.** `assets/models/guns/` holds all eight (from the source
   scenes, `tools/weapons/`). The source hangs the active gun on the agent's hand marker; our player
   is an 8-direction sprite with the gun drawn in. Show the 3D gun at a hand point over the sprite,
   or keep them for pickups and the HUD? The machine gun's colour is a guess (its `.material` is binary).
