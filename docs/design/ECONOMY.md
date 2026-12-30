# Team economy: gems, power, buildings (RTS-style base building)

Not in the source: a Squadfare addition (2026-12-30). The loop: kill the mobs coming at you, pick up
their drops, and grow your base while you fight. A team builds the way Command and Conquer does: an
extractor next to a gem deposit brings gems in for the **team**; a generator powers the base; with no
power most buildings stop. Each agent keeps its own **coins**; the team shares one resource, **gems**.
Teammates (AI agents, later) have their own coins and spend the team's gems through the same calls.

## Decisions (the user, 2026-12-30)

| Question | Answer |
|---|---|
| Engine or game | **Game** side (`game/squadfare/src/buildings/`); promote to an engine module only on need. |
| Power reach | **Team-wide**, and power is a **level** (Command and Conquer): generators produce it, buildings use it. When use is above production, the team is under the threshold (low power) and its powered buildings stop. |
| Deposits | **Endless**. |
| Baseline power | The **generator** (one kind, placed in the level); the Command produces none. When it goes down the inventory stations stop, and they are key. |
| War mode | Valid only with a **Command and a generator on each side**; else free play. |
| Free play | **No power**: everything works. |
| Who pays what | A bit of both (team gems and personal coins); left open for now. |
| Gem model | A faceted crystal from the engine's primitives (placeholder until a real model). |

## Steps

1. **Split the money.** Done (2026-12-30). Coins picked up are the collector's own (its `Inventory`);
   they no longer feed the team. The team pool is **gems** (`economy.h`: `teamGems`, `addGems`,
   `spendGems`; `sf_start_gems` 10). Buildings are paid in team gems. HUD: your coins and the team's gems.
   Console `sf_gems`; watches `sf_gems`, `sf_coins`.
2. **Gem deposit.** Done (2026-12-30). `gem_deposit`, a `buildings.csv` kind (0.5 m, no health: it
   cannot be destroyed, team 0, blocks mobs, footprint 1): a low rock and three cut crystals
   (`building_parts.cpp`, the engine's new `prim::faceted` on a 6-sided `prim::sphere`). In the editor's
   Buildings group, so it goes in levels; `sf_building gem_deposit x z`.
3. **Gem extractor.** Done (2026-12-30), power still to come (step 5). `gem_extractor` (the old `resource`
   kind renamed; 10 gems, 150 HP): a team plinth, a drill column, a cut gem. `buildings.csv` gained two
   generic columns, `needs_near` and `near_range`: placement wants a living building of that kind within
   that many metres (the extractor: `gem_deposit`, 2 m; "needs a gem deposit within 2 m"). While it stands it
   pays its team 5 gems every 5 s (`income`, `income_every`; `income.h`). Until the build menu (step 6),
   `sf_place <kind>` picks what placement builds.
4. **Power as a level.** `buildings.csv` `power`: a generator's is positive (it produces), a powered
   building's negative (it uses). A team's level is produced vs used; HUD shows it (`used / produced`).
   At 0 HP a generator goes **down** (a wreck, not destroyed) and produces nothing; the repair gun brings
   it back. Done (2026-12-30): `buildings/power.h` (`teamPower`: produced / used, counted from the team's
   standing buildings; console `sf_power [team]`, watches `sf_power_produced`, `sf_power_used`). Values:
   generator +100, extractor -30, turret -20, station -20, small turret -10, the rest 0. `buildings.csv`
   `wreck` (generic; the generator 1): at 0 HP it stays (`common/death.h` `Wreckable`), dead and darkened,
   its box still there and its health bar showing; the repair gun heals it, and at full health it is back
   up (`repairBuilding`). HUD: a bolt with `used / produced`, red when low. Nothing reacts to low power yet.
5. **Low power.** When used is above produced, the team is under the threshold: its powered buildings
   (power < 0) refuse menu actions (greyed, "Low power"), extractors stop paying, turrets go idle. Kinds with
   power 0 always work. Done (2026-12-30). The generator is each base's baseline power (the Command
   produces none): when it goes down, the stations stop. War is valid only when each side has a Command
   and a generator (`match.cpp`; else free play, with a `matchstate` warning naming what is missing).
   Power counts only in a match: in free play everything works and the HUD hides the level.
   `powered(scene, building)` (`buildings/power.h`, the level kept each tick by
   `powerSystem`; watch `sf_power_low`): extractors do not pay, turrets hold fire, the inventory station's
   prompt turns red "(low power)" and does not open, the quick menu's actions show "low power" and are
   refused, all but repair. Team 0 buildings are always powered. One generator kind (the user: just the one
   for now).
6. **Build menu.** Placement picks the kind from a list with costs; the ghost says why not
   ("needs a gem deposit", "not enough gems", "no power"). Done (2026-12-30): `ui/panels/build_menu/`
   (`assets/ui/panels/build_menu.rml`), a bar at the bottom centre while placing (not carrying): a button per
   kind with a cost (`buildableKinds()`), its gems; the kind being placed lit, the unaffordable greyed; a
   click picks it (and does not build), Menu up / Menu down (Z, X) cycle it, and the quick menu stays shut
   while placing. The reason shows in red over the ghost (`Placement::drawReason`). The generator is not
   in it (cost 0: one per base, placed in the level).
7. **The team's assets as one API.** Done (2026-12-30). AI teammates act through the same interface as the
   player ("as if interacting": in reach, under the same rules), and later network commands will too
   (`docs/design/INPUT.md`). `buildings/actions.h`: `buildSpot`, `whyNotBuild` / `build` (reach 6 m from the
   actor's feet, level, flat, clear, the near rule, the actor's team's gems; `free` for a carried building)
   and `menuActions` / `whyNotUse` / `use` (in reach of the building's side, power but for repair, the
   action's condition, the actor's own coins). Placement and the quick menu call them with the player.
   `buildings/team_assets.h`: `teamAssets(scene, team)`: gems, power, buildings standing and down by kind,
   the damaged ones. Console `sf_build <agent|player> <kind> <x> <z>`, `sf_use <agent|player> <building>
   <action>`, `sf_assets [team]`.
8. **Docs.** `docs/squadfare/towerd.md`, a decision row in `port/DECISIONS.md`, a Mermaid diagram in
   `docs/diagrams/`. Not started.
9. **The inventory station (the user, 2026-12-30).** Where a player buys upgrades for their character and
   swaps suits (suits not shown yet), the jetpack among them. Its translucent cyan cylinder has no collider:
   the player walks into it, and walking in buys the loadout they last had; Interact opens the loadout menu.
   Not started.
