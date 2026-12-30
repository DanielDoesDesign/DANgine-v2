# AI decision making {#ai_design}

**Under way (2026-12-30): steps 1–5 built and checked over MCP (away mode); step 6 next.** Squadfare's allied bots play like teammates: each one decides for
itself from what it knows about the team, builds the base, defends it, then pushes out, and says what it is
doing in the in-game console. Enemy bots use the same brain on the other team.

## Decisions

| Question | Answer |
| --- | --- |
| Where the decision mechanism lives | **Engine**, beside `dangine/ai/brain.h` (a brain type). The trees and their meaning are game side. |
| How trees are written | **C++** (a small builder), not data files. |
| A commander | **None automated.** Each bot reads team information itself; a human commander role may come later. |
| Coordination | Through shared team information: a bot sees what its teammates have claimed ("repairing the generator") and picks something else. |
| Talking | A bot announces a new decision in the in-game console (the HUD log panel), rate-limited: "Bot 3: repairing the generator". |
| Spending | Bots have their own coins and spend the team's gems, through the same actions API as the player (`actions.h`): they build buildings and use building menus. |
| Destination | **GOAP per bot** for the economy and strategy (what to build, when to push), with the decision tree handling the moment-to-moment. Fog of war and radar later feed what a bot knows. |

## Steps

Numbered, one after another, each tested in play before the next.

1. **Engine decision tree.** *Done (MCP).* `dangine/ai/decision_tree.h`: `DecisionTree<Ctx>` (branches
   with a test, tried in order, down to a leaf), `Decision { leaf, path }`; `setDecision` keeps the path on
   `Brain::decision` (the inspector's "Decision", the `dbg_ai` badge). Unit tests: `tests/test_decision_tree.cpp`.
2. **Bot knowledge.** *Done (MCP).* `agents/brain/bot_knowledge.h`: `knowBot` fills, per think, itself
   (health, coins, hit within 3 s and by whom, the nearest enemy agent or mob in 20 m), its base (Command,
   the enemy nearest a team building within 12 m, the nearest free gem deposit), `TeamAssets`, teammates'
   `BotClaim`s and the nearest hurt teammate. `Hurt` is stamped by an onHit subscriber. Console `sf_bot <id>`.
3. **The war tree.** *Done (MCP).* `agents/brain/war_tree.h`, thinking every 0.25 s:
   1. Under attack (hit by an enemy, or one in sight) → retreat home below 30% health, else fight.
   2. Orders (`sf_task`) → the queued task.
   3. Heal → its own health below 50% (then on to 90%).
   4. Defend → an enemy near a team building.
   5. Base needs → heal a hurt teammate (below 60%, then on to 90%), repair a downed generator, other wrecks,
      the most damaged building; none a teammate has claimed.
   6. Build up → an extractor on a free deposit within 50 m of the Command, then turrets (up to 2) on rings
      toward the enemy, when the team has the gems and the power stays up; one bot per build (claims).
   7. Save up → the base lacks its turrets and gems are coming in: stay by the base.
   8. Push → walk to 8 m of the enemy's Command.
   No generator leaf: generators cost 0 in buildings.csv, so nobody can build one.
4. **Callouts.** *Done (MCP).* `agents/brain/bot_callouts.h`: log category `callout` (on the HUD log).
   Only the player's team speaks, when its job changes, at most once every 3 s: "ALLIED_AI_1: building a
   Turret", "repairing the Command", "healing ALLIED_AI_2", "pushing to their Command".
5. **Task runners.** *Done (MCP).* There: build through `actions.h` (`whyNotBuildAt` picks the spot before
   walking); repair and heal with the repair gun (slot from guns.csv); fire on the enemy's Command when
   pushing. The repair gun now heals teammates too, and its holder when nothing else is in reach.
   The task queue's stubs (RepairBase, UpgradeBuilding, GatherResources) stay for `sf_task`.
6. **Pathing.** Bots walk flow fields (the module mobs use) instead of straight lines, so they reach the
   base and the enemy around walls.
7. **CTF branches.** Take the flag, carry it home, chase a carrier, return a dropped flag.
   The tree is watched and edited in the studio's Brain tab (`BRAIN_EDITOR.md`): branches off and
   reordered (`brain_nodes.csv`), its numbers in `bot_tuning.csv`.
8. **GOAP per bot (later).** Goals (grow the economy, hold power, destroy their Command) and actions
   (build X, repair Y, push) with costs, planning over the bot's knowledge; it chooses the tree's
   strategy leaves. Fog of war and radar come after, limiting what a bot knows.

## Healing

"Go back and heal" has two routes (user, 2026-12-30):

1. **The inventory station, first.** When the team's power is up and a station is running, the bot walks
   to it and spends its **own coins** on its own loadout, like the player (ECONOMY.md step 9: walking in
   buys the last loadout). Same actions API (`whyNotUse` / `use`), so low power or too few coins rule it out.
2. **The repair gun, the fallback.** Each base has one at a set place in the level, always there. Built:
   the gun heals agents (step 5). Not yet: the pickup at each base and agents picking guns up; today every
   agent carries all eight guns, so bots switch to it. The pickup matters once loadouts limit the guns
   (ECONOMY.md step 9).
   **What it heals** (user, 2026-12-30): it latches onto the closest thing in reach (a teammate or a team
   building), the green particles flowing to it as now; with nothing nearby it heals its holder.

## Older backlog (2026-12-25)

- GOAP for allies, NPCs and enemies alike; same machinery, different goals and actions (composition).
- Recruiting NPCs into the player's party (follow, fight alongside, simple orders).
- Planner budget on the job system (`dangine/jobs.h`); perception (sight, hearing, last-seen memory);
  orders UI for companions; behaviour scenarios as tests.
