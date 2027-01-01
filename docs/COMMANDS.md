# DANgine: commands and settings

Generated from the running game: run `doc_commands docs/COMMANDS.md` in the console (from the repo
root, or give a full path) after adding or changing a command. Do not edit it by hand. The engine's
commands and settings come first, then the game's; a command belongs to whoever registered it.

## Opening the console
Press the backquote key (`` ` ``, under Esc) to drop the console down; press it again or **Esc**
to close it; the game pauses while it is open (`con_pause`). Type a command and press Enter. **Tab**
completes command, alias and setting names (and longer lines from the history), **Up/Down** walk
through what you typed before (kept between runs), **Ctrl+R** searches it. The list on the right
holds every command: click one to put it on the input line, hover it for its help. The level combo
and the filter above the lines narrow them; `log ...` sets what each output shows, `autoexec.cfg`
beside the game runs at start (docs/engine/log.md).

Commands also run over MCP (`console_exec`) and in test scripts (`{"exec": "..."}`).

# Engine

## Keys
| Key | Does |
|---|---|
| WASD, mouse | move, look (click the window to capture the mouse) |
| Space / Shift | jump / run |
| N | no clip (fly through walls; Space up, C down, Shift faster) |
| Tab | Quick Edit over the live level (in the studio: play); F5 in edit mode flies out of the body and back |
| F4 | the studio (the game stops or pauses under it) |
| `` ` `` | console |
| F1 | developer overlay (streaming, load times, watches); in edit mode, the editor's help |
| F11 or Alt+Enter | fullscreen |
| F2 | engine menu (debug builds); while an MCP client holds control, takes it back first |

The engine's own keys (F1, Tab, F4, F2: `bind_overlay`, `bind_edit`, `bind_studio`, `bind_engine_menu`) are
rebindable in F2 > Settings > Bindings (kept in engine_settings.json); the others are `bind_*` settings too.

## Commands
| Command | What it does |
|---|---|
| `alias` | alias <name> <command line>: a new name for a command line (the words typed after it are appended) |
| `aliases` | list the aliases |
| `area_stream` | area_stream load\|unload [area]: run the area streaming hooks (area_entities.h) on an area, the player's by default |
| `brain_node` | brain_node <type> <on\|off\|up\|down\|reset> <path...> \| brain_node save \| brain_node revert: switch a branch of a decision tree off or on, move it among its siblings, put it back; save bakes the edits into brain_nodes.csv |
| `brain_trace` | brain_trace [n] [walk] [fields]: the tracked agent's last n think records (5): time, state, the path its tree took; walk: every node's result; fields: what it knew |
| `brain_track` | brain_track [<entity>\|none]: track an agent's brain (the studio's Brain tab and Quick Edit's Brain panel show it); shows the tracked one |
| `brain_tree` | brain_tree [type]: a brain type's decision tree with its node edits (off, order); no type: the types with a tree |
| `cam_look` | cam_look yaw pitch (degrees; yaw 0 = north/-Z, 90 = west/-X): the active camera at once (a game's own rule may snap it: Squadfare's 8 directions), the body faces the yaw |
| `cb_drop` | cb_drop <projectile> x y z: put a defined projectile at a point, at rest (a grenade to wait out its fuse) |
| `cb_explode` | cb_explode <explosion> x y z: set off a defined explosion at a point |
| `cb_fire` | cb_fire <projectile> x y z dx dy dz: launch a defined projectile from a point along a direction |
| `cb_hit` | cb_hit <entity\|player> <damage> [type] [team]: deal a hit (teams and friendly fire apply) |
| `cb_list` | cb_list: the defined projectiles and explosions |
| `clear` | clear the console window |
| `commands` | list every command's name |
| `cutscene` | cutscene <name> \| stop: play assets/cutscenes/<name>.json, or end the one playing |
| `cvar_list` | list all cvars |
| `dbg_clear` | remove every dbg_mark marker |
| `dbg_mark` | dbg_mark x y z [label]: pin a debug marker in the world (until dbg_clear) |
| `dev_sleep` | dev_sleep <ms>: stall this frame (forces a hitch, at most 2000 ms) |
| `doc_commands` | doc_commands [file]: write every command and setting to a Markdown file |
| `echo` | print the arguments |
| `ed_asset` | ed_asset [name] [clip\|sheet] [action=<a>] [all\|one] [play\|pause] [loop\|once] [speed=<x>] [wire\|solid] [spin] [probe] [--json]: pick an asset in the studio's Assets tab (2D, 3D and sheet animations), and describe the view |
| `ed_asset_folder` | ed_asset_folder [add <path> \| remove <path or number>]: the Assets tab's watched folders (their images and sheets listed first, again when they change); lists them |
| `ed_audio` | ed_audio [file]: pick a file in the editor's audio player (the studio's Assets tab, Quick Edit's Audio player), and its state |
| `ed_components` | ed_components [name]: every component in the code by who adds it (the Entity tab's list); with a name, picks it in the tab and lists the files that use it |
| `ed_cursor` | ed_cursor: the 3D view's cursor ray (origin, direction), what it hits, the editor's state and its ghost |
| `ed_effect` | ed_effect [<name>] [standing\|circling\|flying] [side\|top\|iso] [probe]: open an effect in the studio's Effects tab (without a name: the one open plays on), and set its preview (probe: read it back next frame, the pixels covered) |
| `ed_effects` | ed_effects: the studio's Effects tab: the effect open, its emitters, the preview |
| `ed_entity` | ed_entity [prefab]: the studio's Entity tab: builds a prefab on its bench, then lists its entities and their components (editable, read only, or name only: not reflected) |
| `ed_entity_component` | ed_entity_component <add\|remove> <full name>: adds a component with its starting values to the entity picked on the studio's Entity tab bench, or takes it off (that copy only); no name: lists every one there is |
| `ed_entity_files` | ed_entity_files <prefab>: the source files its right-click menu opens in the studio's Entity tab, and the line of each (0: not found) |
| `ed_env` | ed_env: the open level's environment (the Lighting panel): its own or the game's, and what the scene shows |
| `ed_levels` | ed_levels: the level files the studio's Open level dialog lists (name, title, kind, size) |
| `ed_mockup` | ed_mockup [new \| open <name> \| save [name] \| list \| add <box\|sphere\|capsule\|cylinder\|cone\|prism> \| select <i> \| delete \| dup \| iso 0\|1 \| pixels 0\|1 \| grid <cells> \| kind <kind> \| notes <text> \| ref <prefab\|look> <name> [folder] \| refclear]: the studio's Mockup tab (designs from primitives); describes it |
| `ed_new_level` | ed_new_level <name> [title] [w h]: File > New level: write a level of the game's format and open it (w h: its size fields, as the world size; an existing file is kept) |
| `ed_pick` | ed_pick [<field> <path\|none>]: the resource picker: what is open (its field, kinds, selection, assets listed); with a field, pick for it as a click would (taken the next time it draws) |
| `ed_place` | ed_place <prefab>: pick a prefab as a click in a Place panel does (the ghost follows the cursor; a click places it) |
| `ed_quick` | ed_quick [<id> 0\|1]: Quick Edit's panels (the bar's Panels), * shown; or show / hide one |
| `ed_select` | ed_select <entity>: select an entity as a click in the view would (a level one as its entry, a spawned one in the scene tree) |
| `ed_tab` | ed_tab [level\|ui\|effects\|design\|tables\|agents\|weapons\|ai\|assets\|playground\|entity]: show or switch the studio's tab (audio: the Assets tab, where the player is; brain and mockup: the old names of ai and design) |
| `ed_tables` | ed_tables [open\|close\|<table>]: the Data tables window (a table: its tab brought forward); lists the tables (rows, tweaked cells) |
| `ed_tools` | the editor's tools for this level (keys, * current) and the selection's actions |
| `ed_ui` | ed_ui [panel]: the panel the studio's UI tab shows (lists them) |
| `ed_weapons` | ed_weapons: the studio's Weapons tab: the gun open, its points and links, the bench |
| `ed_workspace` | ed_workspace [<name>\|save <name>\|delete <name>]: the studio's workspaces (* current); switch to one, save the layout as one, or delete one |
| `edit` | edit [on\|off\|tool <name>\|select <i>\|nudge <dx> <dz>\|parent [<i>]\|rotate <deg>\|delete\|dup\|place <prefab> <x> <z> [yaw]\|paint wall\|floor <col> <row>\|sculpt <x> <z> <h>\|block <x> <y> <z> [yaw]\|selblock <i>\|raise <dy>\|grow <n> [n\|s\|e\|w]\|storey [n\|add [height]]\|bounds\|undo\|redo\|save [name]\|aim]: the level editor |
| `engine_menu` | engine_menu [open\|close\|toggle\|settings]: the engine menu (F2; debug builds), or its settings window; lists its menus |
| `ent` | ent <entity> [Component]: the entity as JSON: kind, parent, children, world position, every reflected component's fields (others by name); or one component |
| `ent_find` | ent_find [text] [max=40] [--json]: entities whose kind contains the text (all without one): id, kind, world position, parent |
| `ent_set` | ent_set <entity> <Component.field> <value>: change a reflected field live (value as JSON: 2.5, true, [1,0.5,0], "text"); not kept: a reload undoes it (use tweak to keep one) |
| `env_hour` | env_hour [h]: show or set the day/night cycle's hour now (this run; the level's start: the Lighting panel) |
| `erase_history` | forget the console's command history (and its saved file) |
| `errand` | errand <kind> <what> \| stop: let the bot do it (built in: visit <npc>, enter <level>; the game adds its own) |
| `exec` | exec <file>: run a console script (one command per line, # comments), from the game's folder |
| `ff_demo` | ff_demo [size]: a demo terrain (size x size tiles, default 24) into the flow fields, the field 'demo' toward its far corner and a mover walking there (ff_mover_* watches) |
| `ff_list` | lists the flow fields: name, reached tiles, highest effort |
| `ff_probe` | ff_probe x z [name]: the flow field's smoothed heading and effort at world (x, z) (ff_probe_* watches) |
| `ff_rebuild` | rebuilds every flow field (after editing modifier fields) |
| `ff_remove` | ff_remove name: drops a flow field |
| `ff_target` | ff_target name x z [climb_limit]: a flow field toward world (x, z), built on a worker |
| `flag` | flag [name]: list world flags, or set one (e.g. cleared:crypt) |
| `flash` | flash [entity\|player] [seconds=0.15]: draw an entity's sprite white for a while (the hit flash) |
| `fullscreen` | toggle fullscreen (r_fullscreen) |
| `help` | help [command]: list commands, or show one command's help |
| `hitch_reset` | restart hitch measurement (watches frame_ms_max, hitches, frame_ms_p99) |
| `input_actions` | input_actions: the local player's actions held now and the last tick's commands; the input mode |
| `level` | level [name] [spawn]: show or change the level (overworld, test_room) |
| `log` | log [n]: the last n lines (10). log about <entity> [n]: the lines about an entity; log focus <entity>\|off: the console window shows only those; log break <text>\|off: pause after the tick that writes a matching line. log toggle_output <console\|stdout\|file\|hud>; log filter <output> level <debug\|info\|warning\|error>; log filter <output> category <name> <enable\|disable>; log show_filters <output>; log reset_filters <output>; log category <name> <level> (every output); log categories; log set_file_path <path>; log clear_file; log set_hud_lines <n>; log clear_hud; log write <level> <category> <text>. --json: lines, about, categories and show_filters answer in JSON |
| `look` | what the crosshair is on (the game says: an exhibit's label, a use prompt) |
| `lt_drop` | lt_drop <table> [x y z]: roll a loot table and drop it at a point (default: the player's feet) |
| `lt_roll` | lt_roll <table> [times=1]: roll a loot table and print the results (drops nothing) |
| `lt_seed` | lt_seed <n>: reseed the loot generator (the same seed, the same drops) |
| `noclip` | toggle flying through walls (N) |
| `occ_at` | occ_at x z: who holds the occupancy cell at (x, z), and the nearest free cell |
| `pause` | toggle pause (or 'pause 0\|1') |
| `pc_peak_reset` | pixel camera: reset pc_texel_err_peak |
| `pc_probe` | pixel camera: read the next presented frame back and count its colours (pc_probe_colours, pc_probe_hash) |
| `pc_project` | pc_project x y z: the world point pc_proj_x / pc_proj_y project onto the screen canvas |
| `prof_dump` | prof_dump [frames]: each zone's average and longest ms over the last frames (300) |
| `prof_reset` | prof_reset: forget the profiler's kept frames |
| `pt_burst` | pt_burst <name> x y z [floor]: throw a defined particle burst from a point (floor: the height they stop at) |
| `pt_clear` | pt_clear: remove every live particle and stop every effect |
| `pt_effect_list` | pt_effect_list: the effects in assets/effects |
| `pt_list` | pt_list: the defined particle bursts |
| `pt_play` | pt_play <effect> x y z [yaw]: start an effect (assets/effects/<effect>.json) at a point; prints its id |
| `pt_stop` | pt_stop <id\|all>: stop a playing effect (its particles live out) |
| `quests` | show the quest journal |
| `quit` | exit the engine |
| `r_layers` | r_layers: the viewport (B), the debug target (C) and the editor target (D) as last drawn: B's size and hash, C's and D's drawn pixels (they are shown over B, never drawn into it) |
| `r_stages` | list the frame's stages, bottom to top: A sub-viewport and B viewport (the game, open), C debug and D editor (development, fixed) |
| `r_window_size` | r_window_size <w> <h>: size the window in pixels (leaves fullscreen) |
| `reflect_types` | reflect_types [type]: the reflected types (components marked *), or one type's fields |
| `release` | take control back from Claude (same as F2) |
| `respawn` | restart the current level: player to its start, items and monsters back |
| `rig_play` | rig_play <clip> [once\|loop\|hold] [speed]: play a clip on the nearest rig ('stop' stops it) |
| `rig_spawn` | rig_spawn <model.bbmodel> [clip]: an animated model 3 m in front of the player (clip loops) |
| `say` | say <text>: print a line in the HUD message log |
| `scene_entity` | scene_entity <entity> [Component]: one entity as the scene tree's inspector sees it: kind, parent, children, world position, components; or one reflected component's fields (reflect.h) |
| `scene_go` | scene_go <state>: ask the scene state machine for a transition |
| `scene_graph` | scene_graph: the entities as a tree (children under their parent): id, kind, category, local position |
| `scene_hide` | scene_hide <entity> 0\|1: the scene tree's eye: hide an entity (and its children) in the view, gameplay unchanged |
| `scene_layer` | scene_layer <layer> 0\|1: hide or show a stage of the frame (sky, world, sprites, pixel_2d, picture, smooth_sprites, hud, a game's own; debug = C, editor = D). A view setting, not saved |
| `scene_tree` | scene_tree: the frame's layers (-name: hidden), then the entities by parent: id, kind, [level n] or [spawned], panel=, hidden, eye-off |
| `scenes` | scenes: the scene state machine's running states (bottom first) and any request |
| `services` | services: the engine's services (services.h): each one's backend, the backends it has, its state |
| `set` | set <cvar> <value> |
| `snd_backends` | snd_backends: the audio backends there are (* the one in use) |
| `snd_event` | snd_event <id> [x y z]: play a sound event (2D, or 3D at x y z); prints its voice |
| `snd_events` | snd_events [filter]: the sound events (assets/data/sounds.csv) |
| `snd_list` | snd_list [filter]: the sound and music files under assets (name, length, format) |
| `snd_music` | snd_music <track> [fade] \| stop [fade] \| pause \| resume \| seek <s>: the music |
| `snd_play` | snd_play <sound> [bus] [volume] [pitch] [loop]: play a sound (2D); prints its voice |
| `snd_stop` | snd_stop [voice\|all]: stop a sound, or every one |
| `snd_voices` | snd_voices: the audio service's state (buses, music, voices) |
| `sp8_action` | sp8_action <name> [entity]: play a sprite action (idle, walk, run, death) on the player or an entity |
| `sp8_face` | sp8_face <degrees> [entity]: turn a sprite's facing in the world (0 north/-Z, 90 west/-X) |
| `spawn` | spawn <prefab> [distance=2]: create a prefab in front of the player |
| `status` | status [section]: where things stand (engine, scene, log, the game's sections) as JSON; the MCP tool status |
| `step` | advance N game frames while paused |
| `table_pin` | table_pin [<table> <id> [0\|1]]: pin a row for Quick Edit's Quick tables (lists the pins) |
| `table_revert` | table_revert <table\|all>: read the table(s) from disk again, dropping edits |
| `table_row` | table_row add\|dup\|del <table> <id> [new id]: add, duplicate or delete a row (unsaved) |
| `table_save` | table_save <table\|all>: write the table(s) (source tree and next to the game) |
| `table_set` | table_set <table> <id> <column> <value>: edit a cell as the Data tables window does (live, unsaved) |
| `table_undo` | table_undo <table>: undo the table's last edit in the Data tables window |
| `tile_at` | tile_at <x> <z>: the tile there (level, preset, rotation, material) and its surface height |
| `tweak` | tweak kind\|entity <entity> <Component.field> <value>: a tweak of that field for the entity's whole kind, or for this placed entity only (value as JSON: 2.5, true, [1,0.5,0], "text"); applied live and kept |
| `tweak_revert` | tweak_revert <index>: forget one tweak (see tweaks); its old value goes back on the entities |
| `tweaks` | tweaks: the tweaks not baked yet (index, where, Component.field = value, was) and their file |
| `tweaks_bake` | tweaks_bake <index\|all>: bake a tweak (see tweaks) into its home: a table cell's row into its CSV (that row only), an entity's into its level file (kind tweaks: tweaks_bake_list) |
| `tweaks_bake_list` | tweaks_bake_list: the kind tweaks, C++ defaults the editor cannot bake: each with where its default lives, for the LLM |
| `tweaks_clear` | tweaks_clear: forget every tweak (their old values go back on the entities) |
| `tweaks_reload` | tweaks_reload: read the tweaks file again and apply it to the live entities |
| `ui_click` | ui_click <id>: clicks the element with that id in the open UI panels (top first), as the player would: its sounds, its mediator |
| `ui_panels` | ui_panels: each open UI panel, its focused element and its elements with an id (text, box in canvas pixels) |
| `ui_reload` | ui_reload: reads the open UI panels' .rml / .rcss files again |
| `ui_themes` | ui_themes: the UI themes offered (ui_theme picks one) |
| `unalias` | unalias <name>: remove an alias |
| `veh_dismount` | veh_dismount: the player gets off its vehicle |
| `veh_mount` | veh_mount <vehicle id>: the player gets on that vehicle |
| `vsync` | vsync [0\|1]: show or set vertical sync (r_vsync) |
| `wireframe` | toggle drawing the world as lines (F2 > View > Wireframe) |

## Settings (cvars)
Change with `set <name> <value>`, read with `get <name>`.

| Name | Default | What it does |
|---|---|---|
| `bind_back` | `S` | key: Move back |
| `bind_back_pad` | `Pad LS Down` | controller button: Move back |
| `bind_down` | `C` | key (editor): Fly down (noclip, the fly camera) |
| `bind_edit` | `Tab` | key (engine): Quick Edit |
| `bind_engine_menu` | `F2` | key (engine): Engine menu |
| `bind_fly` | `F5` | key (editor): Editor 3D view: fly, and back to its home camera (the game's view or iso) |
| `bind_fly_up` | `Space` | key (editor): Fly up (noclip, the fly camera) |
| `bind_forward` | `W` | key: Move forward |
| `bind_forward_pad` | `Pad LS Up` | controller button: Move forward |
| `bind_gizmo_move` | `T` | key (editor): Gizmo: move |
| `bind_gizmo_rotate` | `Y` | key (editor): Gizmo: rotate |
| `bind_gizmo_scale` | `U` | key (editor): Gizmo: scale |
| `bind_jump` | `Space` | key: Jump |
| `bind_jump_pad` | `Pad South` | controller button: Jump |
| `bind_left` | `A` | key: Strafe left |
| `bind_left_pad` | `Pad LS Left` | controller button: Strafe left |
| `bind_noclip` | `N` | key (editor): Noclip: the player flies through walls |
| `bind_nudge` | `Left Alt` | key (editor): Hold to nudge the selection (WASD, Space / C) |
| `bind_overlay` | `F1` | key (engine): Debug overlay |
| `bind_right` | `D` | key: Strafe right |
| `bind_right_pad` | `Pad LS Right` | controller button: Strafe right |
| `bind_rotate_left` | `R` | key (editor): Rotate left: what is being placed (the ghost, the tile brush), else the selection |
| `bind_run` | `Left Shift` | key: Run |
| `bind_run_pad` | `Pad L3` | controller button: Run |
| `bind_studio` | `F4` | key (engine): Open the studio: the game stops, the level opens as from its file |
| `cb_friendly_fire` | `2` | combat: hits between allies (same team, or team 0): 0 none, 1 knockback only, 2 full damage |
| `con_font_size` | `20` | console text size in pixels |
| `con_height` | `0.9` | the console's height, a share of the window |
| `con_opacity` | `0.9` | the console's background opacity |
| `con_pause` | `1` | the game pauses while the console is open (LimboConsole's pause_when_open) |
| `dbg_ai` | `1` | screen helper: over each agent, its brain and state as small text, after the game's coloured state squares |
| `dbg_bounds` | `1` | screen helper: boxes round solids, character bodies and sprite quads |
| `dbg_cameras` | `1` | screen helper: camera entities, an iso camera's focus and a line to it |
| `dbg_names` | `1` | screen helper: each entity's name above it |
| `dbg_origins` | `1` | screen helper: a cross at each entity's position, a tick the way it faces |
| `dbg_parents` | `1` | screen helper: a line from each child entity to its parent |
| `dbg_pick` | `0` | screen helper: the box the editor's picker tests for each entity (the hovered one brighter) |
| `dev_font` | `Inter` | the engine's ImGui tooling: font (fonts/ next to the executable, or an installed Windows UI font) |
| `dev_font_size` | `16` | the engine's ImGui tooling: text size in pixels (10..32) |
| `dev_overlay` | `0` | show the developer overlay (F1); for this run only, never saved |
| `dev_theme` | `Retro` | the engine's ImGui tooling (F2 menu, console, overlay): theme preset (Retro, Dark, Light, Classic, Slate) |
| `ed_areas` | `0` | editor: outline the dungeon's areas (a colour each) and portals in the 3D and ortho views |
| `ed_gizmo_size` | `0.14` | editor: gizmo handle length as a part of the view height |
| `ed_level` | `` | editor: the level the studio opens at start (+ed_level <name>); empty: the studio boots to its shell, a level picker in the view |
| `ed_pixel_view` | `0` | editor: the 3D view's iso camera drawn the game's pixel way (Editor settings > Display) |
| `ed_place_step` | `90` | editor: degrees Rotate left (bind_rotate_left) turns the Place ghost and the selection (a game's grid placing: always 90) |
| `ed_right_click` | `0` | editor in game: right click 0 toggles the cursor (free / captured), 1 hold to look (the cursor is free otherwise) |
| `ed_studio_return` | `0` | editor: F4 from the game opens the studio with the game 0 paused (Tab resumes it), 1 stopped |
| `ed_wire` | `0` | editor: white full-resolution wireframe over the level geometry |
| `ed_wire_alpha` | `0.2` | editor: wireframe overlay opacity |
| `ed_wire_mode` | `0` | editor: wireframe overlay lines: 0 every triangle, 1 edges only |
| `ff_debug` | `0` | flow field debug view: 0 off, 1 arrows (green near the target, red far), targets and closed tiles, 2 also the effort as text |
| `ff_debug_field` | `` | flow field the debug view shows (empty: the first built) |
| `ff_debug_radius` | `12` | flow field debug view: tiles drawn around the player |
| `ff_demo_speed` | `3` | the ff_demo mover's speed, m/s |
| `hitch_ms` | `50` | frames longer than this (ms) count as hitches (watch hitches) |
| `in_invert_y` | `0` | mouse look: 1 = mouse up looks down |
| `in_mouse_sens` | `0.0025` | mouse look: radians per mouse pixel |
| `intro` | `1` | the engine's intro splash before the game: 0 straight in, 1 on (hidden runs and the studio skip it), 2 even in hidden runs (tests); kept between runs (F2 > Settings > Display: Skip intro) |
| `ld_budget_ms` | `3` | main-thread time per frame for background-load commits (uploads, spawns) |
| `log_hud_lines` | `5` | lines the HUD log shows (log.h) |
| `mcp_control_timeout` | `30` | seconds without MCP activity before control returns to you (0 = never) |
| `mcp_enable` | `1` | run the MCP dev server (takes effect on restart) |
| `mcp_port` | `7777` | MCP dev server port on 127.0.0.1 (takes effect on restart) |
| `occ_draw` | `0` | 1: outline the occupancy grid's held cells (dangine_occupancy) |
| `pc_res_scale` | `1` | pixel camera pixel density: the internal resolution x this, the view the same (0.25..2; below 1 chunkier texels) |
| `pc_shift` | `1` | pixel camera: with pc_snap, shift the blit by the snap's remainder (1: the world glides; 0: it steps a texel at a time and what the camera follows stands still) |
| `pc_snap` | `1` | pixel camera: snap to whole texels and hide the snap with a sub-pixel blit shift |
| `pc_ui_height` | `360` | pixel camera screen layer (HUD after the upscale): canvas height in UI pixels |
| `pc_upscale` | `1` | pixel camera upscale: 0 nearest, 1 smooth pixel (hard texels, antialiased edges) |
| `pc_zoom` | `0` | pixel camera zoom level: the view is 270 x 2^zoom lines high (more show more world; past the resolution cap the texels grow) |
| `pc_zoom_speed` | `18` | pixel camera zoom: how fast it closes on pc_zoom (1/s; 18: most of the way in 0.1 s; 0: at once) |
| `pc_zoom_step` | `0.1` | pixel camera zoom: levels per wheel notch (0.1: ten notches to double the view) |
| `perf_interval` | `60` | seconds between low-frame-rate reports, at least |
| `perf_min_fps` | `30` | report when a second of play runs slower than this (0 = off) |
| `pl_max_slope` | `45` | player: steepest wall, ramp or block slope walked on, degrees (steeper is a wall) |
| `pl_max_slope_terrain` | `90` | player: steepest terrain slope walked on, degrees (90: any) |
| `prof_on` | `0` | profiler: time the frame's zones (DANGINE_ZONE); the Profiler window (prof_window) turns it on |
| `prof_refresh` | `0.5` | the Profiler window: seconds between its numbers' updates (it measures every frame) |
| `prof_window` | `0` | the Profiler window (frame times, zones), in play too; showing it turns the profiler on (prof_on) |
| `r_aniso` | `1` | anisotropic filtering samples (1 = off; blurs everything on some drivers) |
| `r_brightness` | `1.0` | brightness of the 3D scene (gamma; 1 = as made, higher lifts the shadows) |
| `r_contrast` | `1.0` | contrast of the shown picture (world and smooth sprites, not the UI): 1 = as made, higher pushes colours from mid-grey |
| `r_cull` | `1` | skip level meshes (terrain chunks, dungeon parts, blocks) outside the view; 0 draws them all |
| `r_debug_draw` | `1` | debug drawing (lines, boxes, arrows, floating text) over the frame; 0 hides it |
| `r_fit` | `1` | internal width follows the window aspect so the image fills the screen |
| `r_fov` | `75` | vertical field of view in degrees |
| `r_fps` | `1` | the frame rate as a number at the bottom right of the frame |
| `r_fullscreen` | `0` | borderless fullscreen on the current display (F11 / Alt+Enter) |
| `r_haze` | `1` | 0 = no height haze or light scattering (distance fog stays) |
| `r_height` | `400` | internal render height in lines (textures stay chunky at any value) |
| `r_integer_scale` | `0` | upscale by whole numbers only (crisp pixels, may leave borders) |
| `r_light_bands` | `8` | light and fog bands (0 = smooth) |
| `r_lod_bias` | `-1` | mipmap bias: negative keeps distant textures crisp (0 = smoothest) |
| `r_mipmaps` | `1` | texture filtering: 1 = mipmaps (calm at a distance), 0 = raw pixels (shimmer) |
| `r_show_collision` | `0` | debug: draw the collision shapes near the camera as lines (orange solids, green terrain) |
| `r_smooth_probe` | `0` | debug: the smooth sprites stage counts the player's pixels and reads the world's depth under it (r_player_pixels, r_probe_*); costs a GPU stall per frame |
| `r_standin_debug` | `0` | 1: a tag over each smooth model: green SHEET (its baked sheet), orange LIVE (rendered live); white just after it switched |
| `r_standin_tilt` | `10` | smooth models (ModelVisual::smooth): degrees of pitch or roll past which the baked sheet gives way to the live picture |
| `r_vsync` | `1` | wait for vertical sync |
| `r_width` | `320` | internal (low-res) render width (ignored while r_fit is 1) |
| `r_wireframe` | `0` | draw the world as lines (debug) |
| `snd_backend` | `miniaudio` | audio: the backend making the sound (snd_backends: miniaudio, simulated, null); hidden and scripted runs use simulated |
| `snd_master` | `1` | audio: the master volume (0..1) |
| `snd_music` | `1` | audio: the music bus's volume (0..1) |
| `snd_sfx` | `1` | audio: the sound effects bus's volume (0..1) |
| `snd_ui` | `1` | audio: the UI bus's volume (0..1) |
| `tl_chunks` | `0` | tile map: the chunks' borders on the level (every 16 tiles), part of the world |
| `tl_grid` | `0` | tile map: the tile grid and its crease lines on the level, part of the world (under what stands on it) |
| `ui_high_res` | `1` | 0: high-resolution panels (PanelManager::setHighResolution) draw at the canvas's pixels like the rest |
| `ui_scale` | `0` | 2D overlay pixel size (0 = auto: about 400 UI lines, never below 1 pixel) |
| `ui_theme` | `` | the game's UI theme by name (assets/ui/themes/<name>.rcss; ui_themes); empty: the first |
| `veh_ram` | `1` | vehicles: 1 a moving vehicle runs agents over (VehicleRam: damage and knockback), 0 off |

# Squadfare

## Commands
| Command | What it does |
|---|---|
| `ed_agent_new` | ed_agent_new <from> <id>: a new mob archetype copied from <from> as assets/agents/<id>.json (the Agents tab's New from picked) |
| `ed_agents` | ed_agents [agent]: the studio's Agents tab: pick an agent (player, or a mob archetype), then what its bench holds and the preview |
| `sf_assets` | sf_assets [team=1]: a team's gems, power and buildings (standing, down, damaged) |
| `sf_bmenu_press` | sf_bmenu_press <i>: presses button i of the open building menu, as Interact on it |
| `sf_bot` | sf_bot <agent>: what that bot knows (itself, its base, its team, its teammates' claims; docs/design/AI.md) |
| `sf_build` | sf_build <agent\|player> <kind> <x> <z>: the agent builds there as it would by hand (its reach, its team's gems) |
| `sf_building` | sf_building <kind> <x> <z> [team] [health]: a building on the ground (command, spawner, turret, small_turret, generator, gem_deposit, ...: buildings.csv) |
| `sf_carry` | sf_carry: pick up the carryable under the cursor at once (as holding E) |
| `sf_ctf` | sf_ctf [score <team> <n>]: the CTF score, or set a team's |
| `sf_data_dump` | sf_data_dump [file]: every data table's rows as the game holds them, field by field (to the file, else here) |
| `sf_ed_brush` | sf_ed_brush <tileset\|texture\|colour\|height> [size or radius] [preset or material or delta] [rotation] [level]: the tile editor's brush |
| `sf_ed_paint` | sf_ed_paint <x> <z>: one dab of the tile editor's brush at that tile (its mode, size, preset...) |
| `sf_ed_pick` | sf_ed_pick <ox> <oy> <oz> <dx> <dy> <dz>: the tile a ray meets, as the editor's mouse picks it (sf_ed_tile_x / _z) |
| `sf_ed_tiles_save` | sf_ed_tiles_save: write the level's tile sidecar (next to the executable and in the source tree) |
| `sf_ed_tiles_undo` | sf_ed_tiles_undo: undo the tile editor's last stroke |
| `sf_fire` | sf_fire [projectile] [x z]: launch a projectile (projectiles.csv) from the player, towards (x, z) or along the view |
| `sf_gems` | sf_gems <amount> [team=1]: set a team's gems |
| `sf_give` | sf_give <item> <n>: add to the player's inventory (coin, bullets, grenades, discs) |
| `sf_hp` | sf_hp <percent>: set the player's health (to try the experimental low-health texels) |
| `sf_interact` | sf_interact: use the interactable in focus, as the interact key (E) |
| `sf_knockback` | sf_knockback fx fy fz [damp=5]: shove the player (m/s at mass 1, divided by its mass) |
| `sf_mass` | sf_mass [m]: show or set the player's mass (1 normal; gravity x m, knockback / m) |
| `sf_match` | sf_match [new\|start\|go\|restart]: the match: a new one if both Commands stand, start the countdown, run it now, or play the level again |
| `sf_mob` | sf_mob x z [awake]: spawn one wandering benchmark mob at (x, z) (awake: never sleeps) |
| `sf_mobs` | sf_mobs <n> [awake] \| clear: spawn n wandering benchmark mobs on random free cells (awake: never sleep), or remove them |
| `sf_mobs_near` | sf_mobs_near x z r: the mobs within r of (x, z): position, brain state, target, flow vector |
| `sf_move_reload` | reload the movement table (assets/agents/agent.json) and apply it to the player |
| `sf_pitch` | sf_pitch [0..6\|auto]: hold the possessed agent's arm at a pitch level (3 flat, 6 the highest: +30 degrees), or follow its aim again (auto, the default) |
| `sf_place` | sf_place [kind]: toggle building placement (sf_key_place); with a kind (buildings.csv: small_turret, gem_extractor...), place that kind from now on |
| `sf_place_at` | sf_place_at <x> <z>: build the kind being placed (sf_place; a small turret at first) at that tile for the player's team, as a click would |
| `sf_power` | sf_power [team=1]: a team's power level (used / produced; low when used is above produced) |
| `sf_reload_data` | sf_reload_data: reads every data table's CSV again (the game's copies follow at once) |
| `sf_screen` | sf_screen <menu\|levels\|pause\|none>: the menu state's title screen or level select, the paused state, or the level (from the menu: sf_start_level) |
| `sf_spawn` | sf_spawn <archetype> x z [n]: n mobs of an archetype (assets/agents, a mob archetype) around (x, z) |
| `sf_stamina` | sf_stamina [value]: show or set the player's stamina |
| `sf_subject` | sf_subject <player \| archetype \| nothing>: what stands in a tool level (game type none); swaps it in the running one |
| `sf_target` | sf_target <x> <z> [health=100] [team=2] [loot=basic_enemy]: a training target on the floor (loot '-' for none) |
| `sf_task` | sf_task <agent> wander [seconds] \| move <x> <z> \| attack <entity\|player> \| retreat <entity\|player> [safe m] \| repair \| upgrade_self \| upgrade_building \| gather  [priority=]: push a brain task (ai_brain.gd push_task) |
| `sf_team_spawn` | sf_team_spawn: spawn both teams now (team_game.gd _spawn_teams), unfrozen |
| `sf_use` | sf_use <agent\|player> <building> <action>: the agent uses a building's quick-menu action (upgrade, repair) as it would by hand |
| `sf_visual_set` | sf_visual_set <id\|none>: the player's look now (none: its archetype's visual; else a one-piece characters.json id or random) |
| `sf_wave` | sf_wave [archetype n]: every working spawner queues a wave now (or n mobs of an archetype) |
| `sf_weapon` | sf_weapon [slot\|id]: the possessed agent's gun in hand (1..8, or a guns.csv id) |
| `sf_zombies` | sf_zombies [clear]: how many mobs, or remove them all |

## Settings (cvars)
Change with `set <name> <value>`, read with `get <name>`.

| Name | Default | What it does |
|---|---|---|
| `sf_aim_arc_frames` | `3` | Squadfare aim: while the shot keeps changing, the projectile arc is run again at most every this many frames (it also refreshes every 6 for moving hurtboxes) |
| `sf_aim_debug` | `1` | Squadfare aim: draw the aim gizmo, the iso compensation (the aim plane's circle and directions, the aim line, the target) |
| `sf_aim_max_height` | `12` | Squadfare aim: above the aimed point by more than this (metres), a lobbing gun aims by the formula (no simulated flights) and its arc is not drawn; 0: never |
| `sf_aim_predict` | `1` | Squadfare aim: draw the projectile arc, where the gun in hand's shot would go (bounces, hits, its end) |
| `sf_aim_solve_ticks` | `6` | Squadfare aim: while the shot keeps changing, a lobbing gun's launch angle is solved again at most every this many ticks (6: 10 a second) |
| `sf_aim_tilt` | `0.3` | Squadfare aim: with a controller, the aim plane's tilt toward the camera, a fraction of the camera's angle from straight down (the source's 0.3; the mouse aims on the flat) |
| `sf_auto_zoom` | `0` | Squadfare camera: the zoom pulls back with the possessed agent's speed and keeps its aim spot in frame (TexelatedCamera's auto zoom; the source's default off) |
| `sf_building_menu_sharp` | `0` | Squadfare: the building quick menus' text at the window's resolution (0: at world texels) |
| `sf_building_preload_delay` | `5` | seconds after a building spawns before its damaged-state models load |
| `sf_building_preload_gap` | `0.5` | seconds between two damaged-state model loads, over all buildings |
| `sf_cam_follow` | `2` | Squadfare: the camera's follow rate toward the player, 1/s (the source's 2: eased; 0: locked on the player) |
| `sf_ctf_captures` | `3` | Squadfare CTF: captures to win |
| `sf_ctf_return` | `15` | Squadfare CTF: seconds a dropped flag lies before it goes home |
| `sf_game_type` | `war` | the game type the level select picked last (a level's modes entry: free, war, ctf, deathmatch) |
| `sf_key_camera_rotate` | `Q` | key: Hold to turn the camera (then left / right) |
| `sf_key_camera_rotate_pad` | `Pad R3` | controller button: Hold to turn the camera (then left / right) |
| `sf_key_dodge` | `Mouse 5` | key: Dodge |
| `sf_key_dodge_pad` | `Pad East` | controller button: Dodge |
| `sf_key_fire` | `Mouse 1` | key: Fire |
| `sf_key_fire_pad` | `Pad RT` | controller button: Fire |
| `sf_key_interact` | `E` | key: Interact |
| `sf_key_interact_pad` | `Pad North` | controller button: Interact |
| `sf_key_jet` | `Mouse 2` | key: Jetpack (held) |
| `sf_key_jet_pad` | `Pad LT` | controller button: Jetpack (held) |
| `sf_key_melee` | `F` | key: Melee lunge |
| `sf_key_melee_pad` | `Pad West` | controller button: Melee lunge |
| `sf_key_menu_down` | `X` | key: Building menu: down |
| `sf_key_menu_down_pad` | `Pad Down` | controller button: Building menu: down |
| `sf_key_menu_up` | `Z` | key: Building menu: up |
| `sf_key_menu_up_pad` | `Pad Up` | controller button: Building menu: up |
| `sf_key_next_gun` | `=` | key: Next gun |
| `sf_key_next_gun_pad` | `Pad RB` | controller button: Next gun |
| `sf_key_place` | `Mouse 4` | key: Placement mode |
| `sf_key_place_pad` | `Pad Back` | controller button: Placement mode |
| `sf_key_prev_gun` | `-` | key: Previous gun |
| `sf_key_prev_gun_pad` | `Pad LB` | controller button: Previous gun |
| `sf_key_res_down` | `H` | key: Finer texels (held) |
| `sf_key_res_down_pad` | `` | controller button: Finer texels (held) |
| `sf_key_res_up` | `Y` | key: Chunkier texels (held) |
| `sf_key_res_up_pad` | `` | controller button: Chunkier texels (held) |
| `sf_key_slot_1` | `1` | key: Gun slot 1 |
| `sf_key_slot_1_pad` | `` | controller button: Gun slot 1 |
| `sf_key_slot_2` | `2` | key: Gun slot 2 |
| `sf_key_slot_2_pad` | `` | controller button: Gun slot 2 |
| `sf_key_slot_3` | `3` | key: Gun slot 3 |
| `sf_key_slot_3_pad` | `` | controller button: Gun slot 3 |
| `sf_key_store` | `G` | key: Store the carried item |
| `sf_key_store_pad` | `Pad Left` | controller button: Store the carried item |
| `sf_key_zoom_in` | `T` | key: Zoom in (held) |
| `sf_key_zoom_in_pad` | `Pad Up` | controller button: Zoom in (held) |
| `sf_key_zoom_out` | `G` | key: Zoom out (held) |
| `sf_key_zoom_out_pad` | `Pad Down` | controller button: Zoom out (held) |
| `sf_lowhp_contrast` | `4` | Squadfare (experimental): the contrast (r_contrast) at 0% health, on the same curve as the lines |
| `sf_lowhp_lines` | `20` | Squadfare (experimental): the world's shown lines at 0% health |
| `sf_lowhp_start` | `0.6` | Squadfare (experimental): the health fraction the low-health texels start at |
| `sf_lowhp_texels` | `1` | Squadfare (experimental): below sf_lowhp_start health the world's lines fall, on a curve, to sf_lowhp_lines at 0% |
| `sf_match_length` | `900` | Squadfare: a match's length in seconds (15 min); at zero the Command with more health wins, equal is a draw |
| `sf_menu` | `0` | start in the menu state (the title screen); 0 starts straight in the level (sf_start_level): the studio, the scenarios |
| `sf_music_random` | `1` | a level's music starts on a random track of its playlist and goes on at random (the settings panel's RANDOM MUSIC; 0: in order from the first) |
| `sf_overlay_zoom` | `1` | Squadfare: the world's overlays (health bars, prompts, damage numbers, the tracker) scale with the camera's zoom, text too; 0 keeps their zoom-0 size |
| `sf_res_cap` | `540` | game setting: the pixel camera's resolution cap (lines; the source's max_internal_resolution): past it the view grows, its texels with it |
| `sf_smooth_sprites` | `1` | Squadfare: every agent (and its shadow) on the engine's smooth sprites stage (B2): its own pass at window resolution, smooth while moving, on the texels at rest; 0 in the world frame's sprites (A3), snapped to its texels |
| `sf_start_gems` | `10` | Squadfare: gems each team starts a level with |
| `sf_start_level` | `riverlands` | the level Squadfare opens at start, and the one the level select picked last (assets/maps/<name>.SFlevel) |
| `sf_subject` | `player` | Squadfare: what stands in a tool level (game type none, the studio's Playground): player, a mob archetype (no brain), or nothing |
| `sf_team` | `1` | the team the level select picked last (1 blue, 2 red); the player stays on team 1 for now |
| `sf_tracker` | `1` | Squadfare: the test picture over the player's head on the screen layer (H is the source's t_down: no key) |
| `sf_visual` | `` | the player's look: empty for its own three-piece look (torso and legs), or a one-piece id from assets/data/characters.json to compare (Male, Female, MaleNoGun, ... or random) |
| `sf_wake_radius` | `60` | metres from the player beyond which mobs sleep (sleep.h) |
| `sf_zoom_default` | `0` | game setting: the zoom a level starts at (pixel camera levels) |
| `sf_zoom_max` | `1` | game setting: the play camera's farthest zoom (pixel camera levels) |
| `sf_zoom_min` | `-2` | game setting: the play camera's closest zoom (pixel camera levels: 270 x 2^zoom lines) |
