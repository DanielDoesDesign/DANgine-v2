# Gameplay systems (the sandbox game) {#gameplay}

The game lives in `game/sandbox/src/`. `Sandbox::onUpdate` (`main.cpp`) calls the systems in this
order each update:

```
 player.update -> playerSyncSystem -> brainSystem -> bodySystem -> errandSystem
   -> armorySystem -> projectileSystem -> combatSystem -> pickupSystem -> townSystem
   -> gallerySystem -> gateSystem -> portalSystem -> regionSystem -> hud.observe -> travel
```

| Area | Files | How it works |
|---|---|---|
| combat | `systems.cpp` (`brainSystem`, `bodySystem`, `combatSystem`), `weapons.h` | `Brain` picks a goal, `Body` moves with the engine's character physics, `Attacker` hurts the player, `hurtEntity` does damage and knockback, deaths drop `Loot` |
| weapons | `weapons.h` | data rows in `weaponDefs()`; the player's `Armory` lists those carried; melee tests a cone, the bow fires `Projectile`s; `drawViewModel` draws the held weapon |
| progression | `progression.h`, `components.h` (`Experience`, `Bounty`, `Level`) | kills give XP, levels 1 to 5 raise max HP and damage |
| biomes | `biomes.h` | overworld regions with a danger level; monsters take their `Level` from where they stand (`levelMonsters`) |
| dungeons | `dungeons.h`, `dungeon_gates.h` | generated levels with a boss whose death sets a world flag; gates set danger/size before entering |
| quests | `quests.h`, `assets/quests.json` | world flags (`GameContext::flags`); NPCs offer, nag, complete; `Sealed` portals open on a flag |
| town | `town.h` | items by name (`giveItem`), `Interactable` (well, merchant `Shop`), potions |
| errands | `game_errands.h` (engine: `dangine/errands.h`) | a bot (`errand hunt|visit|enter`) that plays with real rules; proves the 1-to-5 chain |
| UI | `hud.h`, `menu.h`, `settings.h`, `bindings.h` | HUD and journal, title/pause/settings menus, key bindings as `bind_*` cvars |

## Progression in one paragraph

The player starts in the vale (outdoor). Elder Maren offers a quest; accepting sets
`quest:crypt:accepted`, which unseals the crypt entrance. The dungeon is generated; its boss dies,
sets `cleared:crypt`; talking to the giver completes the quest (XP, gems, items). Five dungeons of
rising danger take the player to level 5. `tests/scenarios/playthrough.json` plays all of it.

## Where to start reading

`components.h` (the vocabulary), `prefabs.cpp` (what a slime is), `systems.cpp`, then `main.cpp`.
Add a feature the ECS way (@ref ecs). Related: @ref levels, @ref devtools.
Coming in M14: weapon slots and library attacks, dialogue, cutscenes, data tables.
