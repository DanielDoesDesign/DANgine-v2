# Entities and agents {#agents}

Everything with a presence in the world is an **Entity** (`entity.h`). An **Agent** (`agent.h`) is an
entity that acts. This follows Squadfare's Godot agent: a shell of slots driven by one intent, made the
same way for the player and for AI.

## Entity

`Entity` is a handle: the entity's id (`EntityId`, `registry.h`) and its scene. Copy it freely; its
data stays in the Registry, where systems loop over it.

| Call | What |
|---|---|
| `id()`, `scene()`, `valid()` | its identity |
| `transform()` | the Transform every entity with a presence has |
| `get<T>()`, `has<T>()`, `add<T>()`, `remove<T>()` | its components (has-a) |
| `destroy()` | removes it |

Kinds of entity that act or matter derive from it (is-a), and keep their data in components.

## Agent

| Slot | Component | What |
|---|---|---|
| Controller | `Controller { kind }` | who drives it: a registered function writes the intent each tick. The engine has `"player"` (the movement binds relative to the view) and `"none"`; games register their own (`registerController`) |
| Intent | `Intent` (a `PlayerInput`) | what it wants this tick: move, yaw, run, jump, thrust, aim, named actions |
| Movement | `Movement { rules }` | optional rules that shape the intent: a game's run, dodge, jetpack (`registerMovementRules`) |
| Body | `AgentBody` (a `PlayerBody`: Jolt character, goals, teleport) | moves by the intent |

`makeAgent(scene, entity, spec)` gives an entity the slots; `spawnAgent(scene, feet, spec)` makes a new
one. `agentSystem(scene, dt)` runs every fixed tick: controllers, then movement rules, then bodies,
then each Transform.

## Possession and the view

The local player controls one agent: `possess(scene, agent)` makes it `scene.playerEntity` and the
engine `Player` drives its body (`Player::possess`). The player tools (`player_goto`,
`player_teleport`, `player_state`) and the `pl_` watches then follow that agent. A level load ends
possession; the game possesses again in its `playerArrived` hook.

The view is separate: a `CameraRig` following the agent (Squadfare), or the Player's own
first-person eye (the sandbox, which keeps using the Player's own body until it moves onto agents).

## Squadfare

The player is an agent with the `squadfare_player` controller (the keys, the dodge and melee actions,
the cursor's ground point as the aim) and the `squadfare` movement rules (`docs/squadfare/movement.md`),
made and possessed in `playerArrived`.
