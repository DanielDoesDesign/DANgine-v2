# The Brain tab: seeing what a brain thinks {#brain_editor_design}

**Under way (2026-12-30): steps 1–8 built and compiled, unit tests for the tree and the records; not
yet played or checked over MCP. Step 9 waits for GOAP (AI.md step 8).**

A studio tab where you pick an agent and watch it think: the decision tree drawn as a graph with the
path it took lit up, every test it tried and whether it failed, what it knew at that moment, and a
timeline of its past thinks you can scrub back through. Later GOAP's plans show in the same place.
The aim is to see under the hood before more decision making (GOAP, CTF branches) goes into the brain.

## Decisions

| Question | Answer |
| --- | --- |
| What the tab is | **Where brains are watched and edited** (user, 2026-12-30). The studio tab watches and edits; Quick Edit only watches. |
| What editing covers | **Numbers, plus switching branches off and reordering them** (user, 2026-12-30, option b). The trees' shape stays C++ (AI.md); the edits sit over it as cell tweaks on `brain_nodes.csv` (id `"<type>: <path>"`, columns `enabled`, `order`), baked by Save. A node switched off is never tried; siblings are tried in the edited order. Building or rewiring trees in the tab (trees as data) stays out. |
| Quick Edit's side | **A quick view, read only** (user, 2026-12-30). Select an agent, **Track its brain** (the Selection panel), and the Brain panel follows it: its path, the leaf, what it knew. No graph, timeline or editing. The game runs only in play, so the panel stays up in play ("Show in play", on at first). |
| Where it lives | Engine (user, 2026-12-30): the records, tracking and node edits (`dangine/ai/brain_trace.h`), the named tree (`decision_tree.h`). Editor: the Brain tab and Quick Edit's panel (`dangine/editor/brain_view.h`). Game: names its tree, says what each test checks, records what its bots know, its tuning table. |
| Tracking | **One agent at a time**, shared by both faces and the console (`brain_track`): track it in Quick Edit, open the studio, the Brain tab shows the same one. |
| What gets recorded | A **think record** per think of a named tree: time, every node's result (taken, failed, passed, off, not reached), the path and leaf, what it knew (`recordField`, text the game writes), the blackboard. A brain without a tree records a new state instead. The last 300 are kept. |
| Cost | Nothing but one comparison per brain tick while nobody is tracked; then records for the tracked agent only. Kept in release builds too (the editor is not, so only the console tracks there). |
| The game under the studio | The game never ticks while the editor is open. The Brain tab's **Run** lets it tick while the tab shows, and **Think >** runs until the tracked agent thinks once more; both only when the studio was opened over the game (F4 from play, the game paused under it), never on a stopped level. |
| Drawing | The graph is ImGui inside a docked panel window (editor UI, not the picture): no new render stage. Left to right: a column per depth, a row per leaf. Our own layout on the window's draw list; no graph library. |
| Tuning | Step 7 folded in (user, 2026-12-30): Squadfare's `bot_tuning.csv`, a row per brain type (`ai`); a brain type names its row with `setBrainTuning`, so the Tuning panel needs no game code. |

## What the tab looks like

```
+-- Agents ------+-- Tree ---------------------------------------+-- Knowledge ---------+
| ALLIED_AI_1 #4 | [under attack]-[retreat]                       | health     42%       |
| ai   repair    |               [fight]                          | coins      120       |
| ENEMY_AI_1 #9  | [orders]                                       | hurt       no        |
| ai   push      | [heal]                                         | gems       340       |
| zombie #12     | [defend]                                       |-- Blackboard --------|
| melee_enemy    | [base needs]-[heal teammate]                   | target  generator #31|
|                |              [repair generator]*               |-- Its brain now -----|
|                | ...                                            +-- Tuning ------------+
|                | green taken, red failed, amber passed, dark off| Retreat below  0.3   |
|                | [x] On  [^] [v] [Reset]  [Save edits (2)]      | Heal below     0.5   |
+----------------+------------------------------------------------+----------------------+
| [Run] [Think >] [<] [>] [x] Live   think 412   |...|....|..|.....|...........          |
+----------------------------------------------------------------------------------------+
```

## Steps

Numbered, one after another.

1. **Engine: the tree describes itself.** *Built.* A tree built with its brain type
   (`DecisionTree<Ctx>("ai", {...})`) registers its shape (`registerBrainTree`); a test can say what it
   checks: `T::leaf("retreat", "health below 30%", fn)`. Unit tests in `test_decision_tree.cpp`.
2. **Engine: think records.** *Built.* `dangine/ai/brain_trace.h`: `trackBrain`, `ThinkRecord`, the
   controller "brain" opens and closes each think (`beginThink` / `endThink`); a named tree records its
   walk; `recordField` for what it knew. Console `brain_track`, `brain_trace [n] [walk] [fields]`,
   `brain_tree [type]`; watches `brain_tracked`, `brain_records`. Unit tests.
3. **Game: Squadfare reports.** *Built.* The war tree is named `ai` with a line per test; `decideWar`
   records what the bot knew (health, coins, hurt, enemies, base, gems, power, turrets, claims, the
   chosen targets).
4. **Editor: the Brain tab.** *Built.* Seventh tab (`ed_tab brain`): Agents, Tree, Knowledge, Tuning,
   Timeline; Run and Think > (`GameTool::simulates`, the host lets the game update under the studio).
5. **Editor: Quick Edit's Track.** *Built.* "Track its brain" in the Selection panel (an agent
   selected) opens the Brain panel; in play it stays up while an agent is tracked.
6. **Editor: the timeline.** *Built.* A tick per think, tall and yellow where the decision changed;
   click or drag to show one, arrows step, Live follows the newest.
7. **Game: the tree's numbers in a table.** *Built.* `bot_tuning.csv` (`BotTuning`, reflected): retreat,
   heal and healed health, turrets, base range, sight, base guard, hurt teammate, hit memory, think
   interval, heal reach. The war tree, the knowledge and the brain read it; the Tuning panel and the
   Tables tab edit it as tweaks.
8. **Engine + editor: branches off and reordered.** *Built.* The tree follows `brain_nodes.csv` as it
   walks (re-read when the table moves). In the Tree panel: click a node, then On, up / down, Reset;
   Save edits / Revert edits. Console `brain_node <type> <on|off|up|down|reset> <path>`, `brain_node
   save|revert`. Squadfare ships a row per node of its `ai` tree; a node without a row gets one on its
   first edit.
9. **GOAP in the same tab (with AI.md step 8).** A plan record: the world state facts, the goal picked,
   the plan (actions and costs), the plans it rejected. The Tree panel gets a Plan view beside it.

## To try

- Play Riverlands, Tab, select an allied bot, **Track its brain**, Tab back to play: the Brain panel shows
  its path and what it knows as it plays.
- F4 (the studio over the paused game), the **Brain** tab, **Run**: the tree lights up as the bot
  thinks. **Think >** steps one think; drag along the timeline to look back.
- Click **build up**, untick **On**: the node greys out, the bot stops building (its walk shows it
  off). **Save edits** writes `brain_nodes.csv`; **Revert edits** puts it back.
- In Tuning, drag **Turrets before pushing** to 0: the bot pushes sooner.
