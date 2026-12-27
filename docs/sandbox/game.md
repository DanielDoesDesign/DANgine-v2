# The sandbox game {#game}

Sandbox is the game built on DANgine: a Quake-like dungeon crawler with RPG progression. It lives in
`game/sandbox/src/` as the `sandbox_game` library and two executables: `sandbox.exe` (the game) and
`dangine-editor.exe` (the editor studio for the game's levels). It holds only what is specific to this
game: its prefabs and rules, its content, and its HUD. Everything generic lives in the engine. If
the game needs something another game could use, it moves into the engine (see
`docs/design/ENGINE_SPLIT.md`).

## When it is unparked

The sandbox is parked (off by default, `DANGINE_BUILD_SANDBOX`). Things to do when it comes back:

- **The editor's Areas toggle** (the user, 2026-12-27): it was a View menu item shown only where the
  open level has dungeon areas; since 2026-12-28 it is Editor settings > Display > Areas (always
  listed, the studio's View menu holds only the camera and layout). Check it still works on the
  sandbox's dungeons.
- **The scene state machine** (`docs/engine/scenes.md`): the sandbox runs on its own `App`, not
  `runGame`, so it still owns one scene. Move it onto scene states like Squadfare.

## Each update

`Sandbox::onUpdate` (`main.cpp`) runs the engine's systems (`dangine::`) and the game's in this
order:

```
 player.update -> playerSync -> chunkEdge -> areaTrack -> sleep            (engine)
   -> brain -> body -> errand -> armory -> projectile -> combat -> animator  (game: brain, armory, projectile, combat)
   -> pickup -> town -> door -> conversation -> dialogue                    (game: pickup, town, door)
   -> gallery -> gate -> portal -> region -> hud.observe -> travel          (game: gallery, gate, region, hud)
```

## What the game owns

| Area | Files | How it works |
|---|---|---|
| setup | `game_context.{h,cpp}` | `GameContext`: the `Scene` plus the game's state. Its constructor registers the prefabs and every hook (@ref scene) |
| prefabs | `prefabs.{h,cpp}`, `entity_params.{h,cpp}` | the recipes (slime, chest, crypt, merchant...) and each one's level-file params for the editor |
| combat | `systems.{h,cpp}` (`brainSystem`, `combatSystem`, `pickupSystem`) | `Brain` picks a goal, the engine's `Body` moves it, `Attacker` hurts the player, deaths drop `Loot` (`loot.h`) |
| weapons | `weapons.{h,cpp}` (`armorySystem`, `projectileSystem`), `assets/data/weapons.csv` | three slots, two attacks per weapon from the clip library; blows land on the clip's `hit` event (@ref animation) |
| progression | `progression.{h,cpp}` | kills and quests give XP; levels 1 to 5 raise max HP and damage |
| biomes | `biomes.{h,cpp}` | overworld regions with a danger level; monsters take their level from where they spawn |
| dungeons | `dungeons.{h,cpp}`, `dungeon_gates.{h,cpp}`, `doors.{h,cpp}` | generated dungeons (through `levelHooks.build`) with a boss whose death sets a flag; gates choose danger and size; doors |
| town | `town.{h,cpp}` | items by name (`giveItem`), the well, the merchant's `Shop`, potions |
| gallery | `gallery.{h,cpp}` | a hall that shows every prefab, laid out in code |
| errands | `game_errands.{h,cpp}` | the `hunt` errand kind (@ref story) |
| data | `game_data.{h,cpp}`, `assets/data/*.csv` | weapons, enemies and NPCs as CSV tables, hot reloaded, edited in the Data tables window (`assets/data/README.md` lists every column) |
| editor | `game_editor.{h,cpp}` | the editor hooks and settings for this game (@ref editor) |
| UI | `hud.{h,cpp}`, `game_bindings.{h,cpp}` | the HUD and journal; the game's key bindings |
| devtools | `sandbox_tools.{h,cpp}`, `main.cpp` | `player_attack`, the `sb_*` watches, the console commands |

Content: levels in `assets/maps/`, quests in `assets/quests.json`, conversations in
`assets/dialogue/`, cutscenes in `assets/cutscenes/`, models and rigs in `assets/models/`, animation
clips in `assets/anims/`.

## Progression in one paragraph

The player starts in the vale (outdoors). Elder Maren offers a quest, and accepting it sets
`quest:crypt:accepted`, which unseals the crypt entrance. The crypt's boss dies and sets
`cleared:crypt`, and talking to the giver completes the quest (XP, gems, items). Five dungeons of
rising danger take the player to level 5. `tests/scenarios/playthrough.json` plays all of it with
the errand bot.

## Where to start reading

`components.h` (the game's vocabulary), `prefabs.cpp` (what a slime is), `game_context.cpp`,
`systems.cpp`, then `main.cpp`. Add a feature the composition way (@ref scene).
Related: @ref levels, @ref devtools.
