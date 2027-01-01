# Weapons tab: a bench and a playground per gun

Status: approved (2026-12-31); steps 1 to 5 done. The playground was replanned (below, "The live game in a tab"): its steps 1 to 4 and 6 are done, step 5 next.

Why: the port copied the source's fixed numbers (the hand marker 0.127 / 0.506 / 0.153 m, the muzzle a
fixed height and 0.3 m along the aim, every gun the same), and many were wonky. This tool takes them out
of the code into data you can see and fix, and stays a tool for future games: what is not Squadfare's
(points with a frame, the bench, the playground) is engine.

## What it is

A studio tab for one gun at a time. It looks and works like the Mockup (`docs/editor/mockup.md`): a
modelling area with the gun's model on a grid. There you place the gun's **points**:
- the **grip**, where the hand holds it;
- the **muzzle**, where projectiles spawn, with its direction and its up.

At the side, a gun list and a gun inspector, built for this tab, link the gun to the rest:
- its projectile and how that looks;
- the particles from the gun (muzzle) and from the projectile (trail);
- the explosion and its particles;
- the timing.

Numbers like damage and radius are a numbers game; this tab is for what they look like.

The tab also shows the **real game** running in a small level: the player holding the picked gun,
aiming around on example inputs, and a **Playtest** to play it yourself inside the tab's panel. See
"The live game in a tab" below.

## Decisions (the user, 2026-12-31)

- **Sides:**
  - Engine editor: the sandbox. That is the bench view (the Mockup's, reused), points with a frame,
    the playground room, targets, damage numbers, Run / Stop.
  - Game (yellow panels, through hooks): the gun list, the gun inspector, spawning its agent with the
    gun, firing, its systems in the playground.
- **One file per gun:** `assets/guns/<id>.json` holds the gun's look and links. The tables keep only the
  numbers: `guns.csv` (interval, ammo, cost...), `projectiles.csv` (speed, damage...), `explosions.csv`
  (radius, damage...).
  Revised (2026-12-31): per-thing data is edited in the tabs' inspectors, not tables, so a gun's
  recoil moved into its gun file (`"aim"`, the `gun_aim` table) and a projectile's look into
  `assets/projectiles/<id>.json` (`bindTableToFiles`, `docs/editor/editor.md`). `guns.csv`,
  `projectiles.csv` and `explosions.csv` stay shared tables.
- **A projectile's up is the muzzle's up.** A projectile is drawn as designed, and leaves the gun in the
  muzzle point's frame: its forward along the muzzle's direction, its Y up the muzzle's up. In flight it
  turns and tilts with its velocity and keeps that roll. So a disc modelled flat flies upright when the
  muzzle's up is turned onto its side. The `roll` column added to the projectile's file (`projectile_visuals` table) goes.
- **Particles already have their common place:** `assets/effects/<name>.json`, written by the Effects
  tab. The inspector picks from it.

## The Agents tab after it (the user, 2026-12-31)

An **Agents / Actors** tab works the same way, for previewing mobs and the player. An agent is a rigged
system that joins its parts: sprite layers, hit and hurt boxes, colliders, hand points, its aim
controller, what is attached to it. Its tab gives the same rotating bench showing all of those, and
the same black-box room behind Run. So the generic parts are built once and shared:

- **The bench** (engine editor): a view with its own Scene, camera, grid; **points** with a frame in a
  subject's space, picked, dragged and turned; **overlays** a tab draws (colliders, boxes, aim lines).
- **The playground** (engine editor): the room, Run / Stop, targets, damage numbers. The tab's game
  hooks put its subject in (a gun in an agent's hand; a mob standing or walking).
- Its side panels have dropdowns to wire up and test things: which brain drives it (a brain tree to
  try), and which state to show (idle, walking, aiming, hit, dead...), so each can be seen on demand.
- The hand point is the agent's (its rig), not drawn on a sprite sheet: the gun's grip goes on it.
  Until the Agents tab owns it, it stays the fixed marker in gun_visual.cpp.

## Steps

Numbered, one after another, each tried before the next.

1. **Gun files (game).** `assets/guns/<id>.json` (`guns/gun_file.h`):
   - the model and its scale;
   - the projectile it fires;
   - the grip and the muzzle (position, pitch / yaw / roll in the model's space, before its scale);
   - the muzzle effect.

   Read into `gunSpecs()` with each guns.csv row; `reloadGunFiles()` after a save. guns.csv's `model`,
   `scale` and `projectile` columns were moved into the files (the disc launcher's 1.2 scale tweak baked
   in) and dropped. The Mockup's Apply to game writes the file's scale. Migrated points: the grip at the
   model's origin (where the hand holds it today), the muzzle at the model's front tip, centred.
   Status: done (builds; not yet tried in game).

   Found on the way: projectile looks and explosions are shared with things that are not guns (a
   turret fires `turret_bullet`). So a projectile's look stays with the projectile
   (the projectile's file (`projectile_visuals` table)) and an explosion's effect with the explosion. The gun inspector edits them
   where they live, rather than copying them into each gun file.
2. **The muzzle in play (game + combat).**
   - The held gun's grip goes on the hand marker (`heldGunMatrix`, gun_visual.h), at the gun's scale.
   - Shots leave from its muzzle point, along the muzzle's +z (`muzzleFrame`): the player's and the AI's
     (`shotFrom`), so the aim arc starts there too. The user chose this over keeping the shot at the
     agent's middle: the aim tracks the ground under the cursor, and it is more realistic.
   - A projectile leaves with the muzzle's up: its roll (projectile_launcher.cpp), which the combat
     module keeps while yaw and pitch follow its velocity.
   - The `roll` column is gone. The disc launcher's muzzle has roll 90, so the flat disc design flies on
     its edge.
   - A gun with no model (no file) still shoots from the agent's middle; so does `sf_fire`.

   Status: done (builds; not yet tried in game). To watch: the muzzle now moves with the arm's pitch,
   and the launch solver solves from the muzzle; if the pitch flickers between levels, that is why.
3. **The bench (engine editor).** The Mockup's view made reusable: its sub-viewport, camera (perspective
   / iso, 45 degree steps), grid, own Scene, picking. Plus **points**: a named position with a frame (a
   forward arrow and an up arrow), dragged on the grid and turned in the inspector. Points are a list,
   not a fixed pair: turret heads will come with several firing points (the user, 2026-12-31), so the
   gun file's grip and muzzle become named points then.

   Status: done (builds; not yet tried). `dangine/editor/bench.h`, `docs/editor/bench.md`: the view,
   camera, grid, own Scene and Game pixels moved out of the Mockup into `Bench`, with points and hooks
   (beforeDraw, drawOver, pick, movable, picked, changed, toolbar, keys). The Mockup is its first user,
   with the same panels and keys. The Mockup itself
   behaves as now. Status: proposed.
4. **The Effects tab on the bench (engine module).** The user's ask (2026-12-31): its preview runs on
   the in-game camera (Match game, Game pixels), so an effect shows as it will look in play. The
   particles and the dummy are the bench's overlays; the old side / top / iso canvas and its zoom go.
   Status: done (builds; not yet tried).
5. **The Weapons tab (engine tab, game panels).**
   - The engine: a Weapons tab on the studio's bar, filled through `setStudioWorkspace("Weapons", ...)`.
     The Effects tab's own slot became this generic one (`StudioWorkspace`, by tab name). `ed_tab
     weapons`, `ed_weapons`. `pickModelFile` moved from the Mockup into `editor/asset_pickers.h`.
   - The game (`editor/weapons_tab.cpp`): the gun list, the gun's model on a bench with its grip and
     muzzle as points, the inspector (model file, scale, projectile, muzzle effect, the points' fields),
     Save to the gun file and `reloadGunFiles()`.

   Status: done (builds; not yet tried). `docs/editor/weapons.md`.
6. ~~The playground in the bench~~ and 7. ~~its game hooks~~: replaced (the user, 2026-12-31) by "The
   live game in a tab" below. The game runs for real in a small level, not as a second world in the bench.
8. **The new links in play (game).** The muzzle effect on each shot, at the muzzle in its frame. The
   explosion's effect where it goes off. Status: proposed.
9. **Docs.** `docs/editor/weapons.md`, the gun file in `docs/squadfare/`, the studio's tab table.
   Status: proposed.

## The live game in a tab (the user, 2026-12-31)

The bench draws the game's way (the renderer, the entities, the pixel camera), but nothing simulates in
it. Rather than copy the game's systems into it, a tab runs **the game itself**: the studio is the shell
that boots the engine, and loading a level is booting the game. So:

- **One game at a time, owned by the tab that shows it.** Switching tabs shuts the running game down
  fully, then the new tab starts its own. Nothing runs side by side (`LevelState` assumes it is the
  only game).
- **The studio boots to the shell only.** The view area shows a level picker; clicking a level starts
  the game in that panel. File > Open level still works. `+ed_level <name>` still boots straight in
  (MCP runs, habit).
- **Straight in, no loading screen,** for small levels: the loading screen is only a scene state around
  `loadLevel`, so a start argument has the level state load the level itself. The menu keeps it.
- **The way back is an option of the API:** reload from file, from the studio's document (unsaved edits
  kept), or nothing (the picker again).
- **The bench stays the edit view** (points, models). Beside it, the tab's game: in the Weapons tab a
  tiny range level, the player holding the picked gun, driven by a **demo controller** (example inputs:
  the aim sweeping around) while not playing. **Playtest** plays it in the panel, in and out as Tab.
- The Agents tab later uses the same mechanism, with its brain and state dropdowns as the arrival setup.

Steps, one after another, each tried before the next:

1. **The engine keys' defaults** are the user's: Tab Quick Edit (in the studio: play), F4 the studio, F2
   the engine menu, F1 the overlay; every doc, comment and scenario swept (the scenario `studio_f10`
   is now `studio_open`). F2 takes control back from an MCP client first, when one holds it. Status:
   done (builds, engine tests pass).
2. **Engine: the studio boots to the shell,** a level picker in the view, the game started and stopped on
   demand (File > Close level), the straight-in start (`Game::prepareLevel(level, direct)`). The way-back
   options move to step 4, where tabs need them. Status: done (builds, engine tests pass; not yet tried).
3. **Engine: the game renders at its panel's size,** and not at all while hidden. Found: the size part
   already held. The frame follows the area the studio shows it in (`frameSize(sceneArea())`), the pixel
   camera keeps its texels per metre and takes the area's shape, and the HUD lays out on its screen
   canvas, which follows the frame. What was missing: only the Level tab could show the game. Now any
   tab can (`studioGameView(w, h)` in `studio_workspace.h`, `Editor::gameFrame`), and the game renders
   only while a tab showed its frame last frame (`viewportShown`), no longer "while the Level tab is
   open". Status: done (builds, engine tests pass; not yet tried).
4. **Engine: tabs own the game.** A tab declares `StudioWorkspace::game = {start, back}`: switching to it
   stops the running game and starts its level (one game at a time). The Level tab's document is set
   aside (`Editor::stashDocument`), and back on the Level tab its level returns by `TabReturn`: Document
   (its unsaved edits, undo and camera, loaded from the edits through `GameStart::json`), File, or the
   Picker. Other tabs leave the running game as it is. Squadfare's `prepareLevel` now picks a game type
   the level lists (the one wanted when listed). **The proof:** Squadfare's **Playground** tab, the game
   in `test_box` (one flat tile, the player standing on it, dim light, no sky), straight in.
   Status: done (builds, engine tests pass; not yet tried).
5. **Game: the Weapons range,** a tiny level, the player holding the picked gun, the demo controller.
   Status: proposed.
6. **Playtest in the panel** (done before step 5, the user's ask). `studioGameView` has a **Play / Stop**
   bar: Play runs the game in that panel with its own view (`GameTool::playsInView`: the host updates
   it, draws GameView::Play with its camera and HUD, gives it the free cursor) and the player its agent
   again. A click in the game gives it the keys (a green outline), a click outside gives them back; over
   it the game has the mouse (ImGui told to let go: `SetNextFrameWantCapture*`). Esc or another tab
   stops it, the game frozen where it is; Tab is still full-window play. Proved in the Playground.
   Status: done (builds, engine tests pass; not yet tried).
7. **Target dummies and damage numbers (game):** placeable, hit through the normal combat path, never
   die, stay put. Status: proposed.
