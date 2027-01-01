# AI foundation {#ai}

The engine's part of AI: the components and registries a game's behaviours plug into. The engine holds
the mechanism; the game writes the brains and wires them onto agents at runtime. Decision systems to
come (GOAP, behaviour trees; `docs/design/AI.md`) are meant to plug in as brain types.

## Brain (`ai/brain.h`)

A brain only decides: it reads what the agent senses (its `BodyState`, its `Navigation`, the scene)
and writes the agent's `Intent`. The movement rules and the body do the rest.

| Piece | What |
|---|---|
| `Brain { type, state, stateTime, board, rng, decision }` | the component: which brain runs it, the brain's own state name and how long it has been in it, a `Blackboard` (`target`, `goal`), its own random stream, a decision tree's last path |
| `registerBrain(type, fn)` | a brain type: `fn(Agent&, Brain&, float dt)` |
| controller `"brain"` | registered by the engine: counts `stateTime`, then runs the agent's brain type. Asleep agents skip it |
| `setBrainState(brain, name)` | changes state (resets `stateTime`) |
| `brainRandom(brain)` | [0, 1) from the brain's stream, so runs repeat |

```cpp
registerBrain("wander", [](Agent& a, Brain& b, float) { ... a.intent().move = ...; });
makeAgent(scene, e, {.controller = "brain", .characterBody = false});
scene.registry.add<Brain>(e, {.type = "wander"});
```

## Decision tree (`ai/decision_tree.h`)

`DecisionTree<Ctx>`: a tree the game builds in C++ over its own context (what the agent knows).
`decide(ctx)` tries the roots in order; the first node whose test passes (no test: always) is taken
and its children tried the same way, down to a leaf. A branch whose children all fail gives way to its
next sibling. The result is a `Decision { leaf, path }` ("under attack > fight"); `none()` when no leaf
was reached.

`setDecision(brain, d)` keeps the path on `Brain::decision` and returns true when it changed (the hook
for callouts). The path shows in the inspector ("Decision") and on the `dbg_ai` badge.

```cpp
using T = DecisionTree<BotView>;
static const T tree({
    T::branch("under attack", [](const BotView& v) { return v.hurt; }, {
        T::leaf("retreat", [](const BotView& v) { return v.health < 0.3f; }),
        T::leaf("fight"),
    }),
    T::leaf("wander"),
});
const Decision d = tree.decide(view);
setDecision(brain, d);
```

A tree built with its brain type's name (`T tree("bot", {...})`) is a **named tree**: tests can say
what they check (`T::leaf("retreat", "health below 30%", fn)`), and the tree registers its shape, follows
the node edits and records its walk (below).

## Watching and editing a brain (`ai/brain_trace.h`)

The studio's Brain tab and Quick Edit's Brain panel (`docs/design/BRAIN_EDITOR.md`) sit on this.

| Piece | What |
|---|---|
| `trackBrain(e)`, `trackedBrain()` | one agent at a time is tracked (both editor faces and the console share it) |
| `ThinkRecord` | per think of the tracked agent's named tree: time, every node's `NodeResult` (taken, failed, passed, off, not reached), path and leaf, what it knew (`fields`), the blackboard; a brain without a tree records a new state instead. `brainRecords()`: the last 300 |
| `beginThink` / `endThink` | the controller "brain" opens and closes each think; `thinkRecording()` is true inside one for the tracked agent |
| `recordField(name, text)`, `recordFields(type, obj)` | what the brain knew, from the game, only while `thinkRecording()` |
| `registerBrainTree`, `brainTree(type)`, `brainNodeChildren` | a named tree's nodes in walk order (name, test text, path, parent, depth), children in the edited order |
| node edits | `brain_nodes.csv` (id `"<type>: <path>"`, `enabled`, `order`): a node off is never tried, siblings in the edited order. `setBrainNodeEdit`, `moveBrainNode`, `resetBrainNode` make cell tweaks (`tweaks.h`); `saveBrainNodeEdits` bakes them |
| `setBrainTuning(type, {table, row})` | the data table row a brain type is tuned in (the Brain tab's Tuning panel) |

Console `brain_track [<entity>|none]`, `brain_trace [n] [walk] [fields]`, `brain_tree [type]`,
`brain_node <type> <on|off|up|down|reset> <path>` / `brain_node save|revert`; watches `brain_tracked`,
`brain_records`.

```cpp
if (thinkRecording()) recordField("health", std::format("{:.0f}%", k.health * 100.0f));
const Decision d = tree.decide(view); // a named tree records its walk itself
```

## Navigation (`ai/navigation.h`)

`Navigation { target }` names where an agent wants to go; `navigate(agent)` returns the way there
(horizontal, unit length, or zero). The engine asks one navigator, which the game sets with
`setNavigator(fn)`, a `NavigatorFn(Scene&, EntityId who, const std::string& target, const glm::vec3& at)`:
the agent's id lets the navigator keep per-agent state (Squadfare keeps a `flowfield::TileStep` on
each mob and answers with `FlowFields::stepAt`, `dangine_flowfield`).

## Squadfare's brains

`melee_enemy` (flow, aggro, attack) and `wander` (the benchmark): `docs/squadfare/mobs.md`. The
bots' `ai` brain decides with a named war tree (`agents/brain/war_tree.cpp`), tuned in `bot_tuning.csv`
(`agents/brain/bot_tuning.h`).
