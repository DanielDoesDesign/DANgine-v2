# Entities and agents {#agents}

Everything with a presence in the world is an **Entity** (`entity.h`). An **Agent** (`agent.h`) is an
entity that acts: a recipe adds the components below to it, and systems run over them. There is nothing
else to an agent. (The Godot game's agent was a shell with slots, each holding a scene wired by signals;
here a component takes the place of a slot, and nothing is wired.)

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

| For | Component | What |
|---|---|---|
| Controller | `Controller { kind }` | who drives it: a registered function writes the intent each tick. The engine has `"player"` (the movement binds relative to the view) and `"none"`; games register their own (`registerController`) |
| Intent | `Intent` (a `PlayerInput`) | what it wants this tick: move, yaw, run, jump, thrust, aim, named actions |
| Movement | `Movement { rules }` | optional rules that shape the intent: a game's run, dodge, jetpack (`registerMovementRules`) |
| Visual | `Visual { id }` | optional: what it looks like, an id the game resolves (Squadfare: `characters.json`) |
| Body | `AgentBody` (a `PlayerBody`: Jolt character, goals, teleport), or a body another system moves | moves by the intent |
| Body state | `BodyState { velocity, onGround, knockedBack }` | how the body moved last tick, written by whichever body it is; rules and visuals read this |
| Brain | `Brain` (`ai/brain.h`, docs/engine/ai.md) | optional: with the controller `"brain"`, a registered brain type decides the intent |
| Navigation | `Navigation { target }` (`ai/navigation.h`) | optional: which way to a named target, asked of the navigator the game wired |

`makeAgent(scene, entity, spec)` gives an entity these components; `spawnAgent(scene, feet, spec)` makes a new
one. `agentSystem(scene, dt)` runs every fixed tick: controllers, then movement rules (asleep agents
skip both), then the character bodies and their Transforms.

### Two kinds of body

- **Character** (`AgentSpec::characterBody = true`, the default): the engine's `PlayerBody`, a Jolt
  `CharacterVirtual`. For the player and allies: full collision, slopes, steps, knockback.
- **Another system's** (`characterBody = false`): the agent gets no `AgentBody`; the game adds one a
  module moves. The occupancy module's `ProbedBody` (`occupancy/probed_agent.h`) takes its velocity
  from the agent's intent at its `walkSpeed` and writes `BodyState` after moving: cheap, no physics
  shape, for mobs in numbers (Squadfare's waves, as the source's `SimpleBodySystem`).
  `Agent::character()` is null for these, and they cannot be possessed.

## Possession and the view

The local player controls one agent: `possess(scene, agent)` makes it `scene.playerEntity` and the
engine `Player` drives its body (`Player::possess`). The player tools (`player_goto`,
`player_teleport`, `player_state`) and the `pl_` watches then follow that agent. A level load ends
possession and makes no player: `scene.playerEntity` is none until the game makes one
(`makePlayerEntity`, from its `levelLoaded` hook for now; docs/design/LEVEL_START.md moves it to the
game modes). While the editor is open the
possession is suspended (`Player::suspendPossession`): the Player flies its own body as the editor's
camera, a `possess` is held until it resumes, and the agent stays where it stands.

The view is separate: a camera entity following the agent (Squadfare's iso rig, cameras.md), or the Player's own
first-person eye (the sandbox, which keeps using the Player's own body until it moves onto agents).

## Squadfare

The game wires its agents at runtime in `src/agents/agent_factory.cpp`:
- **The player:** the `squadfare_player` controller (the keys, the dodge, melee and jet actions, the
  cursor's ground point as the aim), the `squadfare` movement rules (`docs/squadfare/movement.md`) on a
  character body, made and possessed in the `levelLoaded` hook.
- **Mobs** (`docs/squadfare/mobs.md`): the controller `brain` with the `melee_enemy` brain, the
  `squadfare_mob` rules, a probed body, Navigation towards the flow field `player`, a melee weapon,
  health, the enemy team.

## Picking a look in the editor

A prefab param of kind `ParamKind::Choice` names a list (`ParamSpec::list`); the game fills the list
(`registerParamChoices(name, fn)`, `prefabs.h`) and the editor's Properties shows it as a dropdown.
Squadfare declares `visual` on `player_start` with the list `characters` (every id in
`assets/data/characters.json`, then `random`): picking one puts that one-piece sheet on the player at
once (its `VisualConfig`), and it is saved with the level. A data table column can pick from such a
list too (`setTableColumnChoices`, `data_tables.h`): Squadfare's visuals table does, for the Agents
tab's Look. A column that holds a file's path instead opens the editor's resource picker
(`setTableColumnAsset(table, column, "sheet")`, `editor/asset_picker.h`): the visuals table's
`legs_sheet` and `torso_sheet` (sheets), `proto_mesh` and `head_mesh` (models). From the console: `sf_visual_set <id>` (now) or `set sf_visual <id>` (the
default when the level names none).
