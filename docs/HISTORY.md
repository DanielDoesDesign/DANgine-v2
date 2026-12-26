# History {#history}

What each milestone added, how it was proven, and the decisions from it that still shape the code.
File names are as they were then; many files have since moved into the engine (M15). The commit
history has the full detail.

## M1: walking skeleton
The engine library, the `App` loop on SDL3 and OpenGL, a console with cvars, and the MCP server
(`engine_status`, `console_exec`, `capture_frame`), so that Claude can drive and inspect the engine
from the start.

## M2: camera and level rendering
A textured room loaded from a JSON grid map (`#` wall, `.` floor, `S` spawn), drawn into a low-res
target with baked side shading, quantised light bands and distance fog, and flown through with a
noclip camera. The camera can also be driven from the console (`cam_pos`, `cam_look`).
**Decision:** OpenGL 4.6 only, using modern GL (direct state access, `#version 460`, 0..1 depth).
The SDL_GPU backend and the GL fallbacks were removed. There are no fallbacks until a target machine
needs one.

## M3: movement and collision
Quake-style walking: ground and air acceleration, friction, jump, 120 Hz substeps. It runs against
a static world of boxes swept one axis at a time, so fast movers cannot tunnel. `input_inject` was
added, synchronised with `engine_pause` / `engine_step`. Proven by unit tests (slide, tunnelling,
jump apex) and live: walking into a wall stopped exactly half a body width from it.

## M4: retro 2D overlay
`drawRect` / `drawText` on a low-res UI canvas that pixelates with the game. The text is
stb_easy_font. A HUD and a BBS-style message log that types out and fades. `ui_text` returns the
strings drawn on screen, so tests read the HUD without captures.

## M5: sprites and map entities
Doom-style billboards, batched by texture and lit and fogged like the world. Map entities
(`{"type", "tile"|"pos", "yaw"}`) are placed by the engine and given meaning by the game: torches,
barrels and gems. `entity_list` and the first scenario: `pickup_gem`.

## M6: torchlight and Blockbench models
The dungeon look: dark ambient light with warm torch pools, baked per vertex with falloff, facing
and grid line of sight. Lit faces are subdivided for smooth pools. Textures are nearest up close and
mipmapped far away. An OBJ+MTL loader for props exported from Blockbench, at 16 px per metre.

## M7: composition
**The rule that still holds:** entities are ids, data is plain-struct components, behaviour is
systems, recipes are prefabs (`registry.h`), and a feature is added as a component plus a system,
never a subclass. The first monster, a slime, wanders, chases on line of sight, bites, flashes red
when hit and drops a gem. Proven by `test_registry` and `scenario.fight_slime`.

## M8: the overworld
An outdoor level (a noise heightfield with flattened plots, a procedural sky and a sun) holds a
crypt whose portal leads into the dungeon and back. Levels became data files of either kind
(dungeon grid or outdoor terrain). Proven by `scenario.enter_crypt` (since folded into `playthrough`).

## M9: weapons and a town
Weapons as data rows (fists, dagger, sword, axe, hammer, bow with arrows), held as a view-model that
bobs and swings. A town with cottages, a healing well and a merchant (`Interactable`, `Shop`).
Every item goes through one `giveItem`. Mouse buttons became keys. A darker, overcast vale. Proven
by `town_services` and `weapons`.

## M10: biomes and danger
The vale became a bounded square with five regions, in bands of rising danger (meadows, pine wood,
mire, barrows, ruins). Each region has its own terrain shape, ground colour, fog and monsters. A
monster's level is the danger where it spawns, and leashing keeps monsters in their region.
Scatter rules per biome. Fixed along the way: a 38 s load freeze (a JSON copy inside a loop), and
tests now run `--hidden`.

## M11: experience and levels
XP from monster bounties and quests, player levels 1 to 5, and a level-up banner with HP and damage
growth. Proven by `scenario.progression`.

## M12: dungeons, people and quests
A seeded dungeon generator (`dungeon_gen.h`): rooms, corridors and a boss in the far room, whose
death sets a world flag. Five dungeons of rising danger. Four NPCs give a quest chain from
`quests.json`, and each dungeon entrance stays sealed until its quest is taken. The **errand bot**
(`errand hunt|visit|enter`) plays with the real rules, and `scenario.playthrough` plays level 1 to
5 with it.
**Decision (later):** levels are hand-made in the editor. The generator stays as a tool for roughing
out a layout, not the norm.

## M13: level editor, bindings, graphics options
The level editor in two faces: in-game edit mode (F4) and the `dangine-editor` studio, with dockable
ImGui windows, a 3D view, Top/Front/Side ortho views drawn with Blend2D, gizmos, undo, and tools to
place, paint, grow, sculpt and block out. The level JSON is the document, and saves keep key order
so diffs stay small. Settings got Game / Graphics / Controls pages, with rebindable `bind_*` cvars.
**Performance lesson:** on GL-over-D3D12, rewriting a uniform buffer per draw cost about 55 µs. The
model matrix and tint became plain uniforms, which took the editor from 42 ms to under 16.7 ms a
frame. Proven by `menu`, `editor`, `editor_grow`, `blocks`, `editor_fly` and `editor_gizmo`.

## M14: animation, cutscenes, verticality, weapons, data tables
The biggest milestone, built by paired agents in separate worktrees and merged by the lead:
- Animation clips on named bones, read from Blockbench `.bbmodel` files, with rigs and an attack
  library (see @ref animation).
- Convex brush collision with Quake-style slope sliding, and ramps.
- Grid verticality: floor/ceiling heights, slopes, chamfers and storeys.
- Speech bubbles and conversation files.
- CSV data tables (weapons, enemies, NPCs), hot reloaded and editable in the editor's Data tables
  window.
- Three weapon slots, 17 weapons with two attacks each, whose blows land on the clip's `hit` event.
- The cutscene sequencer and the game's intro.
- A contextual tool panel, context menus and F1 help in the editor.
- The Doxygen site.

Then streaming (see @ref streaming): load-time measurements, overworld chunk streaming, and dungeon
areas with portal culling. The suite reached 303 tests.

## M15: the engine split and Blender levels (in progress)
The editor and every generic system move from the game into the engine, the engine runs on its own
as `dangine.exe` with the F12 engine menu, and cave levels come from Blender on Jolt physics.
Progress is tracked in `docs/design/ENGINE_SPLIT.md` and `docs/design/BLENDER.md`. A full entry is
written here when M15 is done.
