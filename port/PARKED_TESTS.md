# Parked Squadfare tests

Parked on 2026-12-27. Squadfare's scenarios are off by default (CMake option
`DANGINE_SQUADFARE_SCENARIOS`, off). The user: testing locks in regression backstops, but too much will
still change before there is a playable slice and the engine's file formats are settled. Rebuild these
once something is playable, on a test level designed for regression tests (the user will design it).

## Why they broke

Every scenario started in `sf_test`, a 12 x 8 walled room invented during the port (step 2, in the
sandbox's dungeon format). Levels became Squadfare's own format (`.SFlevel`, tile levels only), and the
five maps invented during the port were deleted: `sf_test`, `occupancy_awake`, `occupancy_field`,
`tiles_test`, `tiles_test_flat`. Only the nine maps from the Godot game remain. On another start level
(`small_test_arena`, flat), the 22 scenarios below failed: they assert absolute positions from the old
room's player start (3, 3), its walls (the east wall, a building blocking the player), its size, or
counts that the start level changes (a second flow field, 40 000 occupancy cells for 6 400). Four
scenarios that only checked the deleted maps were removed.

A crash also turned up in `camrig_cursor`: its last step, the `probe` tool, indexed empty texture lists
on a tile level. Fixed on 2026-12-27 (`29a609a`): probe asks the level's collision when there is no
dungeon grid.

## Failed (files kept in game/squadfare/tests/scenarios/)

| Scenario | What it checked |
|---|---|
| `boot` | the game boots into its start level and the player walks to the east wall |
| `buildings` | an enemy Command stands with its health and blocks the player; shots hurt it; a building that dies goes, its box with it |
| `camrig_cursor` | the free cursor's ray meets the floor where the picture shows it (rig facing north, pixel camera 432 x 270, 64 texels per metre at zoom 0) |
| `camrig_follow` | the camera rig follows the walking player (eased), WASD walks relative to its direction, a teleport snaps it |
| `camrig_tools` | player_goto, player_look, player_state and player_teleport work under the camera rig |
| `combat_disc` | a disc hits a target for its 8 direct damage, then its explosion's splash lands a tick later |
| `combat_knockback` | an explosion knocks the player back through the movement controller, away from the blast, until it dies away |
| `combat_loot` | a kill drops its loot (a coin), and walking over it picks it up |
| `edit_resume` | F4 edits the live level over the game's own view (the camera leaves the rig, pans free, F5 flies and comes back); F4 again plays on with the player where it stood and the edit kept |
| `editor_parents` | an entity set under another in a level file keeps its place, is rebuilt hanging under it, and moves with it |
| `flowfield_mover` | `ff_demo` lays a 24 x 24 terrain (a wall with a gap, a 1 m plateau); a mover follows the smoothed field through the gap, never entering a closed tile; the debug view draws the arrows |
| `flowfield_worker_build` | `ff_demo 512`: the cost map and field search run on the job system while the main thread keeps ticking, no long frame; the commit is a pointer swap |
| `match` | two Commands make a match: pre-game, Enter, a 5 s countdown, running; the enemy Command falls: won; R plays again |
| `mob_chase` | a scout (melee_enemy brain over a probed body) closes in, attacks within reach, and its swing hurts |
| `move_dodge` | a dodge goes 12 m/s for 0.18 s (2.16 m) and costs 25 stamina; 0.6 s cooldown; standing still it goes backwards; no stamina, refused |
| `move_knockback` | knockback slides and decays (damp 5); twice the mass goes under half as far; a vertical shove launches at once, divided by the mass |
| `move_lunge` | the melee key lunges 10 m/s for 0.14 s (1.4 m) towards the cursor's ground point and costs 20 stamina |
| `move_walk_run` | walking 1.667 m/s, running twice that; running drains stamina 10/s, which comes back at 15/s after 1 s |
| `occupancy_bench` | 200, then 500 wandering probed mobs each holding its own 0.5 m cell; tick times recorded (ran on `occupancy_field`, moved to flatland) |
| `pixelcam_upscale` | `pc_upscale` switches the blit between smooth pixel and nearest, read back from the window |
| `pixelcam_zoom` | internal height 270 x 2^zoom, width follows the window, ortho height lines / 64, target allocated once, no snapping while zooming, the look point projects to the canvas centre |
| `placement` | a turret next to the player costs 5 gold; a taken tile, too far or too little gold refuses; coins add gold |
| `turrets` | an allied turret ignores the player, picks the enemy in its 10 m, fires every 0.5 s and kills it |

## Removed (they only checked the deleted maps; in git history before this commit)

| Scenario | What it checked |
|---|---|
| `tiles_flat` | a level with no geometry loads as a flat tile floor reaching 8 tiles past its farthest entity |
| `tiles_load` | the tile test map loads as a tile level: 32 x 24 tiles in 4 chunks, each meshed on a job worker and given collision, the player on its start |
| `tiles_slope` | the player walks up two slope tiles onto a 1 m plateau on the exact tile height, and stops at a 3 m cliff |
| `occupancy_sleep` | a far mob sleeps, a far StayAwake mob keeps ticking; in a level with `"sleep": false` a far mob never sleeps |

The other 30 scenarios passed on the new start level; they are parked with the rest.
