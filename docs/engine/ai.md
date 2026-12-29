# AI foundation {#ai}

The engine's part of AI: the slots and registries a game's behaviours plug into. The engine holds
the mechanism; the game writes the brains and wires them onto agents at runtime. Decision systems to
come (GOAP, behaviour trees; `docs/design/AI.md`) are meant to plug in as brain types.

## Brain (`ai/brain.h`)

A brain only decides: it reads what the agent senses (its `BodyState`, its `Navigation`, the scene)
and writes the agent's `Intent`. The movement rules and the body do the rest.

| Piece | What |
|---|---|
| `Brain { type, state, stateTime, board, rng }` | the slot: which brain runs it, the brain's own state name and how long it has been in it, a `Blackboard` (`target`, `goal`), its own random stream |
| `registerBrain(type, fn)` | a brain type: `fn(Agent&, Brain&, float dt)` |
| controller `"brain"` | registered by the engine: counts `stateTime`, then runs the agent's brain type. Asleep agents skip it |
| `setBrainState(brain, name)` | changes state (resets `stateTime`) |
| `brainRandom(brain)` | [0, 1) from the brain's stream, so runs repeat |

```cpp
registerBrain("wander", [](Agent& a, Brain& b, float) { ... a.intent().move = ...; });
makeAgent(scene, e, {.controller = "brain", .characterBody = false});
scene.registry.add<Brain>(e, {.type = "wander"});
```

## Navigation (`ai/navigation.h`)

`Navigation { target }` names where an agent wants to go; `navigate(agent)` returns the way there
(horizontal, unit length, or zero). The engine asks one navigator, which the game sets with
`setNavigator(fn)`, a `NavigatorFn(Scene&, EntityId who, const std::string& target, const glm::vec3& at)`:
the agent's id lets the navigator keep per-agent state (Squadfare keeps a `flowfield::TileStep` on
each mob and answers with `FlowFields::stepAt`, `dangine_flowfield`).

## Squadfare's brains

`melee_enemy` (flow, aggro, attack) and `wander` (the benchmark): `docs/squadfare/mobs.md`.
