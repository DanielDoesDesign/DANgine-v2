# DANgine: commands and settings

Generated from the running game: run `doc_commands docs/COMMANDS.md` in the console (from the repo
root, or give a full path) after adding or changing a command. Do not edit it by hand. The engine's
commands and settings come first, then the game's; a command belongs to whoever registered it.

## Opening the console
Press the backquote key (`` ` ``, under Esc) to drop the console down; press it again or **Esc**
to close it. Type a command and press Enter. **Tab** completes command and setting names, **Up/Down**
walk through what you typed before. The list on the right holds every command: click one to put it
on the input line, hover it for its help.

Commands also run over MCP (`console_exec`) and in test scripts (`{"exec": "..."}`).

# Engine

## Keys
| Key | Does |
|---|---|
| WASD, mouse | move, look (click the window to capture the mouse) |
| Space / Shift | jump / run |
| N | no clip (fly through walls; Space up, C down, Shift faster) |
| F4 | level editor (edit mode); F5 in edit mode flies out of the body and back |
| `` ` `` | console |
| F1 | developer overlay (streaming, load times, watches); in edit mode, the editor's help |
| F11 or Alt+Enter | fullscreen |
| F12 | engine menu (debug builds) |
| F2 | take control back from an MCP client |

Every key is a `bind_*` setting, rebindable in Settings > Controls.

## Commands
| Command | What it does |
|---|---|
| `area_stream` | area_stream load\|unload [area]: run the area streaming hooks (area_entities.h) on an area, the player's by default |
| `areas` | areas [id]: the level's dungeon areas (tiles, bounds, portals each) and the player's, or one area's details |
| `cam_look` | cam_look yaw pitch (degrees; yaw 0 = north/-Z, 90 = west/-X) |
| `chunk_load` | chunk_load <cx> <cz>: spawn an overworld chunk's entities again, as they were left |
| `chunk_reload` | chunk_reload <cx> <cz>: despawn and respawn an overworld chunk's entities (what was changed stays changed) |
| `chunk_unload` | chunk_unload <cx> <cz>: despawn an overworld chunk's entities, as the streamer does (the terrain stays) |
| `convo` | convo [start <id> [who] \| pick <n> \| next \| end \| list]: run a conversation (assets/dialogue); who: player, an NPC id or kind (default: the NPC named by the id's file) |
| `cutscene` | cutscene <name> \| stop: play assets/cutscenes/<name>.json, or end the one playing |
| `cvar_list` | list all cvars |
| `dbg_clear` | remove every dbg_mark marker |
| `dbg_mark` | dbg_mark x y z [label]: pin a debug marker in the world (until dbg_clear) |
| `dev_sleep` | dev_sleep <ms>: stall this frame (forces a hitch, at most 2000 ms) |
| `doc_commands` | doc_commands [file]: write every command and setting to a Markdown file |
| `echo` | print the arguments |
| `ed_tables` | ed_tables [open\|close]: the Data tables window; lists the tables (rows, unsaved edits) |
| `ed_tools` | the editor's tools for this level (keys, * current) and the selection's actions |
| `edit` | edit [on\|off\|tool <name>\|select <i>\|nudge <dx> <dz>\|rotate <deg>\|delete\|dup\|place <prefab> <x> <z> [yaw]\|paint wall\|floor <col> <row>\|sculpt <x> <z> <h>\|block <x> <y> <z> [yaw]\|selblock <i>\|raise <dy>\|grow <n> [n\|s\|e\|w]\|storey [n\|add [height]]\|bounds\|undo\|redo\|save [name]\|aim]: the level editor |
| `engine_menu` | engine_menu [open\|close\|toggle]: the engine menu (F12; debug builds); lists its menus |
| `errand` | errand <kind> <what> \| stop: let the bot do it (built in: visit <npc>, enter <level>; the game adds its own) |
| `flag` | flag [name]: list world flags, or set one (e.g. cleared:crypt) |
| `help` | list commands |
| `hitch_reset` | restart hitch measurement (watches frame_ms_max, hitches, frame_ms_p99) |
| `level` | level [name] [spawn]: show or change the level (overworld, test_room) |
| `look` | what the crosshair is on (the game says: an exhibit's label, a use prompt) |
| `noclip` | toggle flying through walls (N) |
| `pause` | toggle pause (or 'pause 0\|1') |
| `quests` | show the quest journal |
| `quit` | exit the engine |
| `r_window_size` | r_window_size <w> <h>: size the window in pixels (leaves fullscreen) |
| `release` | take control back from Claude (same as F2) |
| `respawn` | restart the current level: player to its start, items and monsters back |
| `rig_play` | rig_play <clip> [once\|loop\|hold] [speed]: play a clip on the nearest rig ('stop' stops it) |
| `rig_spawn` | rig_spawn <model.bbmodel> [clip]: an animated model 3 m in front of the player (clip loops) |
| `say` | say <text>: print a line in the HUD message log |
| `set` | set <cvar> <value> |
| `spawn` | spawn <prefab> [distance=2]: create a prefab in front of the player |
| `speak` | speak <who> [text]: a speech bubble over player / entity number / nearest npc id or prefab kind (no text: stop; no args: list speakers); '\|' separates lines |
| `speak_next` | speak_next [who]: finish the line being typed, or go to the next (like E) |
| `step` | advance N game frames while paused |
| `table_revert` | table_revert <table\|all>: read the table(s) from disk again, dropping edits |
| `table_row` | table_row add\|dup\|del <table> <id> [new id]: add, duplicate or delete a row (unsaved) |
| `table_save` | table_save <table\|all>: write the table(s) (source tree and next to the game) |
| `table_set` | table_set <table> <id> <column> <value>: edit a cell as the Data tables window does (live, unsaved) |
| `table_undo` | table_undo <table>: undo the table's last edit in the Data tables window |
| `thumbs_test` | thumbs_test [path=thumbs.png]: build every prefab thumbnail and write a contact sheet |
| `wireframe` | toggle drawing the world as lines (F12 > View > Wireframe) |

## Settings (cvars)
Change with `set <name> <value>`, read with `get <name>`.

| Name | Default | What it does |
|---|---|---|
| `ar_hops` | `2` | dungeons: areas within this many portal hops of the player's are loaded (unloaded beyond it + 2) |
| `ar_stream` | `1` | dungeons: 1 = areas load and unload around the player, 0 = every area at once (next level load) |
| `bind_back` | `S` | key: Move back |
| `bind_down` | `C` | key: Fly down (noclip) |
| `bind_edit` | `F4` | key: Edit mode |
| `bind_fly` | `F5` | key (editor): In game: fly out of body (back to it after) |
| `bind_forward` | `W` | key: Move forward |
| `bind_gizmo_full` | `Left Ctrl` | key (editor): Hold for the full gizmo (up / down, pitch and roll rings) |
| `bind_gizmo_move` | `T` | key (editor): Gizmo: move |
| `bind_gizmo_rotate` | `Y` | key (editor): Gizmo: rotate |
| `bind_gizmo_scale` | `U` | key (editor): Gizmo: scale |
| `bind_jump` | `Space` | key: Jump / fly up |
| `bind_left` | `A` | key: Strafe left |
| `bind_noclip` | `N` | key: Noclip |
| `bind_nudge` | `Left Alt` | key (editor): Hold to nudge the selection (WASD, Space / C) |
| `bind_right` | `D` | key: Strafe right |
| `bind_run` | `Left Shift` | key: Run |
| `ch_distance` | `0` | overworld: chunk load distance in metres (0: the level's view distance) |
| `ch_stream` | `1` | overworld: stream terrain chunks around the player (0: load them all at once); next level load |
| `con_font_size` | `20` | console text size in pixels |
| `dev_overlay` | `0` | show the developer overlay (F1); for this run only, never saved |
| `ed_animate` | `1` | editor: animations (item spin, flames, flicker, sky) |
| `ed_areas` | `0` | editor: outline the dungeon's areas (a colour each) and portals in the 3D and ortho views |
| `ed_freeze_ai` | `1` | editor: Freeze monsters while editing |
| `ed_freeze_world` | `1` | editor: the world holds still while editing |
| `ed_gizmo_size` | `0.14` | editor: gizmo handle length as a part of the view height |
| `ed_god` | `1` | editor: God mode while editing |
| `ed_level` | `test_room` | dangine-editor: the level it opens |
| `ed_right_click` | `0` | editor in game: right click 0 toggles the cursor (free / captured), 1 hold to look (the cursor is free otherwise) |
| `ed_theme` | `0` | editor: UI colours: 0 dark, 1 light |
| `ed_wire` | `0` | editor: white full-resolution wireframe over the level geometry |
| `ed_wire_alpha` | `0.2` | editor: wireframe overlay opacity |
| `ed_wire_mode` | `0` | editor: wireframe overlay lines: 0 every triangle, 1 edges only |
| `hitch_ms` | `50` | frames longer than this (ms) count as hitches (watch hitches) |
| `in_invert_y` | `0` | mouse look: 1 = mouse up looks down |
| `in_mouse_sens` | `0.0025` | mouse look: radians per mouse pixel |
| `ld_budget_ms` | `3` | main-thread time per frame for background-load commits (uploads, spawns) |
| `mcp_control_timeout` | `30` | seconds without MCP activity before control returns to you (0 = never) |
| `mcp_enable` | `1` | run the MCP dev server (takes effect on restart) |
| `mcp_port` | `7777` | MCP dev server port on 127.0.0.1 (takes effect on restart) |
| `perf_interval` | `60` | seconds between low-frame-rate reports, at least |
| `perf_min_fps` | `30` | report when a second of play runs slower than this (0 = off) |
| `pl_max_slope` | `45` | player: steepest wall, ramp or block slope walked on, degrees (steeper is a wall) |
| `pl_max_slope_terrain` | `90` | player: steepest terrain slope walked on, degrees (90: any) |
| `r_aniso` | `1` | anisotropic filtering samples (1 = off; blurs everything on some drivers) |
| `r_brightness` | `1.0` | brightness of the 3D scene (gamma; 1 = as made, higher lifts the shadows) |
| `r_cull` | `1` | skip level meshes (terrain chunks, dungeon parts, blocks) outside the view; 0 draws them all |
| `r_debug_draw` | `1` | debug drawing (lines, boxes, arrows, floating text) over the frame; 0 hides it |
| `r_fit` | `1` | internal width follows the window aspect so the image fills the screen |
| `r_fps` | `1` | the frame rate as a number at the bottom right of the frame |
| `r_fov` | `75` | vertical field of view in degrees |
| `r_fullscreen` | `0` | borderless fullscreen on the current display (F11 / Alt+Enter) |
| `r_haze` | `1` | 0 = no height haze or light scattering (distance fog stays) |
| `r_height` | `400` | internal render height in lines (textures stay chunky at any value) |
| `r_integer_scale` | `0` | upscale by whole numbers only (crisp pixels, may leave borders) |
| `r_light_bands` | `8` | light and fog bands (0 = smooth) |
| `r_lod_bias` | `-1` | mipmap bias: negative keeps distant textures crisp (0 = smoothest) |
| `r_mipmaps` | `1` | texture filtering: 1 = mipmaps (calm at a distance), 0 = raw pixels (shimmer) |
| `r_portals` | `1` | portal culling in dungeons (draw only the areas the camera can see; 0 = draw all) |
| `r_show_areas` | `0` | debug: draw the dungeon's areas (floor outlines, one colour each) and portals (white) over the game |
| `r_show_chunks` | `0` | debug: outline the overworld's chunks on the ground (green / yellow / orange / red: detail 1 / 2 / 4 / 8; blue loading; grey queued) |
| `r_show_collision` | `0` | debug: draw the collision shapes near the camera as lines (orange solids, green terrain) |
| `r_vsync` | `1` | wait for vertical sync |
| `r_width` | `320` | internal (low-res) render width (ignored while r_fit is 1) |
| `r_wireframe` | `0` | draw the world as lines (debug) |
| `ui_scale` | `0` | 2D overlay pixel size (0 = auto: about 400 UI lines, never below 1 pixel) |

# Sandbox game

## Keys
| Key | Does |
|---|---|
| Left mouse | attack with the held weapon |
| Right mouse | second attack |
| 1-9, mouse wheel | choose a weapon (number keys buy instead while a shop is open) |
| E | use / talk / leave a shop |
| Q | drink a potion |
| Esc | menu (pauses the game) |
| F3 | debug screen (wireframe, god mode, no clip, infinite ammo, ...) |

## Debug
The debug screen (Esc > Debug, or F3) and these commands: `god`, `infammo`, `freeze`,
`wireframe`, `giveall`, `heal`, `maxlevel`, `killall`. Settings: `set <name> <value>`, e.g.
`set r_fov 90`; the Settings screen saves its own to `settings.json`.

## Commands
| Command | What it does |
|---|---|
| `buy` | buy <n>: buy offer n (1-based) from the open shop |
| `data_get` | data_get <table> <id> [column]: a row of a data table, or one cell |
| `data_reload` | data_reload [table]: read the data tables from disk again (all, or one) |
| `data_save` | data_save <table>: write a data table to the source tree and next to the game |
| `data_set` | data_set <table> <id> <column> <value>: change a cell in memory (live; data_save writes it) |
| `data_tables` | list the data tables (assets/data/*.csv): rows, columns, file |
| `drink` | drink a healing potion (Q) |
| `freeze` | toggle frozen monsters (they stand still and do not attack) |
| `give` | give <item> [count]: gem, arrows, potion, shells, spikes, rockets or weapon:<id> (dagger sword axe bow hammer shotgun rocket_launcher...) |
| `giveall` | every weapon (past the 3 slots: a cheat), 99 arrows, 50 shells, 200 spikes, 30 rockets, 5 potions and 50 gems |
| `god` | toggle god mode: nothing hurts you |
| `heal` | back to full health |
| `hurt` | hurt <hp>: take damage (testing the well and potions) |
| `infammo` | toggle infinite arrows |
| `killall` | every monster in the level dies (bounties and drops as usual) |
| `maxlevel` | jump to the level cap (5) |
| `menu` | menu [open\|close\|settings\|debug\|choose <item>]: the title/pause menu |
| `use` | use the thing in front of the player (E): well, merchant |
| `weapon` | weapon <slot\|id>: ready a carried weapon (slot 1 = fists) |
| `xp` | xp <n>: grant experience (levels up at 100, 260, 480, 760) |

## Settings (cvars)
Change with `set <name> <value>`, read with `get <name>`.

| Name | Default | What it does |
|---|---|---|
| `bind_attack` | `Mouse 1` | key: Attack |
| `bind_attack_alt` | `Mouse 2` | key: Second attack |
| `bind_potion` | `Q` | key: Drink potion |
| `bind_use` | `E` | key: Use / talk |
| `sb_charge` | `1` | sandbox: hold the attack button to build power with weapons that charge (weapons.csv charge); 0 strikes at once |
| `sb_fps` | `1` | sandbox: the frame rate in the HUD, bottom right |
| `sb_freeze_ai` | `0` | debug: monsters stand still and do not attack |
| `sb_god` | `0` | debug: nothing hurts the player |
| `sb_hud` | `1` | sandbox: draw the HUD and message log |
| `sb_infinite_ammo` | `0` | debug: arrows are not used up |
| `sb_intro` | `1` | sandbox: play the intro cutscene on New game |
| `sb_test_pattern` | `0` | sandbox: show the diagnostic pattern instead of the level |
