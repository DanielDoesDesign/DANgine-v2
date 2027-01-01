# The source's agent (Squadfare in Godot)

How an agent is built in the original game (`C:\softdev\reference\squadfare`): the class, the slots
and what can go in each, the three layers that choose what goes in, how one is wired when it is
created, and how its parts hear about each other. This page is the reference the port follows:
sections 1–7 describe the source (with the user's notes on how to read it), section 8 compares our
C++ port with it today. Our port's own makeup is [agent_composition.md](agent_composition.md).
**Read this page before planning any agent feature.**

Checked against the source 2026-12-31: `gameplay/agents/agent.gd`, `agent.tscn`, `agent_types/*.tscn`,
`factory/*.gd`, `subsystems/**`, `Game/GameTypes/base.gd`, `gameplay/buildings/spawner/spawner.gd`.

## 1. Three layers choose what an agent is

```mermaid
classDiagram
    direction LR
    class Agent {
        <<agent.tscn + agent.gd: the shell>>
        9 empty slots
        AgentIntent, Team, Inventory
        _ready() instantiate, resolve, wire
        init(visual config)
    }
    class AgentType {
        <<agent_types/*.tscn: inherits agent.tscn>>
        a scene for each slot
        extra nodes: Respawn, LootSpawner
    }
    class AgentArchetypeConfig {
        <<archetypes_*/*.tres: data>>
        id
        visual: AgentVisualConfig
        stats: AgentStatConfig
        brain_scene
        strategy: MobStrategy
    }
    class AgentConfig {
        <<built at spawn: the contract>>
        shell_type: CONTROLLED_PLAYER, BASIC_MOB
        control_mode: LOCAL_PLAYER, AI
        team_id, agent_name, collection
        archetype
    }
    AgentType --|> Agent : scene inheritance
    AgentConfig --> AgentType : shell_type + control_mode pick one
    AgentConfig --> AgentArchetypeConfig : archetype
    AgentArchetypeConfig ..> AgentType : overrides stats and brain slots, sets the visual
```

- **The shell** (`agent.tscn`, `agent.gd`) is the same for every agent. It has empty slots
  (`BodySystemSlot`, `VisualSystemSlot`, ...) and runs the same `_ready()` and `_physics_process()`
  for all of them. It has no behaviour of its own; behaviour lives in what is put into the slots.
- **The agent type** (`PlayerAgent`, `AdvancedAIAgent`, `BasicEnemyAgent`) is an inherited scene that
  only sets which scene goes in each slot. It is how the agent works.
- **The archetype** (`light_player.tres`, `zombie_grunt.tres`, ...) is data: how this kind of agent
  looks and how strong it is, and for mobs its brain and strategy.
- **The agent config** is made on the spot by whoever spawns: which type (`shell_type` +
  `control_mode`), which team, which name, which archetype.

## 2. The slots and what can go in each

Each slot is a contract: every scene put in it has a `setup(agent)` and the same public members, so
the shell can use any of them. (`agent.gd`'s header: "Alternate scenes for the same slot MUST conform
to that slot's contract".)

```mermaid
classDiagram
    direction TB
    class Body {
        <<BodySystemSlot: position, collision, Hurtbox>>
    }
    class PhysicsBodySystem
    class ProbedBodySystem {
        signal knocked
    }
    class SimpleBodySystem
    Body <|-- PhysicsBodySystem
    Body <|-- ProbedBodySystem
    Body <|-- SimpleBodySystem

    class MovementSystem {
        <<MovementSystemSlot>>
        Movement, JetpackController
        tick(intent)
    }
    class BaseMovement {
        signal movement_state_changed
        signal knockback_ended
    }
    class PlayerMovement {
        signal dodged
        signal lunged
    }
    class MobMovement
    MovementSystem *-- BaseMovement
    BaseMovement <|-- PlayerMovement
    BaseMovement <|-- MobMovement

    class Visual {
        <<VisualSystemSlot>>
        setup(agent)
        tick(intent)
    }
    class VisualSystem {
        SpriteManager or ProtoMesh
        AttachmentRig/Hand
    }
    class ConceptVisual {
        Head, Body, Legs
        PartSpriteManager
        AttachmentRig/Hand
    }
    Visual <|-- VisualSystem
    Visual <|-- ConceptVisual

    class BrainBase {
        <<BrainSystemSlot>>
        intent
        set_agro()
        push_task()
    }
    class AIBrain
    class MeleeEnemyBrain {
        signal brain_state_changed
    }
    BrainBase <|-- AIBrain
    BrainBase <|-- MeleeEnemyBrain

    class NavigationBase {
        <<NavigationSystemSlot>>
    }
    NavigationBase <|-- NavigationNavmesh
    NavigationBase <|-- NavigationFlowField
```

The other slots in the same pattern:

| Slot | Scenes | Inside |
|---|---|---|
| `StatsSystemSlot` | `stats_player.tscn`, `stats_mob.tscn` | `Health`, `MoveSpeed`, `Mass`, `Stamina` (player only) |
| `PerceptionSystemSlot` | `player_perception.tscn`, `mob_perception.tscn` | `TileTracker`, `TerrainVision`, `DetectOthers` (aggro area), `ForwardRay` |
| `WeaponSystemSlot` | `player_weapons.tscn`, `mob_weapons.tscn` (both from `weapons_base.tscn`) | `GunController` (player), `MeleeAttack` |
| `InteractionSystemSlot` | `player_interaction_system.tscn` | `AimController` + target disc, `PickupBubble`, `CarryStateMachine` |
| (no slot, at the root) | `AgentIntent`, `Team`, `Inventory` | always there, flat under `Agent` |

## 3. The three agent types

What each inherited scene puts in the slots. A blank cell keeps `agent.tscn`'s default.

| Slot | `agent.tscn` default | `PlayerAgent` | `AdvancedAIAgent` | `BasicEnemyAgent` |
|---|---|---|---|---|
| Body | `physics_body_system` | | | `simple_body_system` |
| Movement | `movement_system` | `player_movement` | `player_movement` | `mob_movement` |
| Perception | `player_perception` | | | `mob_perception` |
| Weapon | none | `player_weapons` | `player_weapons` | `mob_weapons` |
| Interaction | none | `player_interaction_system` | none | none |
| Visual | `player_visual_system` | `concept_player_visual` | `concept_player_visual` | `mob_visual_system` |
| Brain | none | none | `brain_system` (AIBrain) | `melee_enemy_brain_system` |
| Navigation | none | none | `navigation_navmesh` | `navigation_flowfield` |
| Stats | `stats_system` | (archetype) | (archetype) | (archetype) |
| Extra nodes | | `Respawn`, ammo in `Inventory`, `self_hit_mode = IGNORE` | `Respawn` | `LootSpawner` |

`AgentFactory.SHELL_SCENES` picks the type from the config:
`[CONTROLLED_PLAYER, LOCAL_PLAYER]` → `PlayerAgent`, `[CONTROLLED_PLAYER, AI]` → `AdvancedAIAgent`,
`[BASIC_MOB, AI]` → `BasicEnemyAgent`. So the player and an AI ally are the same kit; only the brain
(and the interaction slot) differ.

## 4. Created: who calls what, in order

```mermaid
sequenceDiagram
    participant Caller as GameType.create_agent / Spawner
    participant F as AgentFactory.spawn
    participant A as Agent (shell)
    participant S as each slot's scene
    participant V as Visual slot
    Caller->>F: AgentConfig (type, team, name, archetype)
    F->>F: scene = SHELL_SCENES[shell_type, control_mode]
    F->>A: instantiate()
    F->>A: stats_system_scene, brain_system_scene = archetype's (before _ready)
    F->>A: add to the tree (SceneObjectFactory, "players" or "mobs")
    Note over A: _ready()
    A->>S: _instantiate_systems: Stats, Body, Movement, Perception, Weapon, Visual, Brain, Navigation, Interaction
    A->>S: setup(agent) on each, as it is added
    A->>A: _resolve_references: find each by its well-known path
    A->>S: _wire_systems: hand parts to each other, connect signals
    F->>A: apply_stat_config (health, speed factor, mass)
    F->>S: brain.strategy = archetype.strategy
    F->>A: team, group "team_N", is_player_controlled, name
    F->>A: init(archetype.visual)
    A->>V: init_from_config (proto mesh, or sheet by visual_type + visual_id)
    A->>V: connect_movement(movement)
    A->>S: setup_weapon_system: GunController.init(agent, Visual's Hand marker, intent)
    A->>A: setup_camera: if player, PlayerInput.possess(agent)
    A-->>Caller: emit spawned
```

- **Order matters.** Stats go in first because the visual's `setup()` asks for the agent's `Health`.
  The brain is added before navigation, so it finds navigation lazily on first use.
- **`setup(agent)`** runs as each part is added: it only finds its own children.
- **`_wire_systems()`** runs once everything is there: the shell hands parts to each other (body and
  intent into movement, perception's aggro area to the brain) and connects the signals in section 6.
- **`init()`** comes last, from the factory: the look, the gun on the visual's `Hand` marker,
  and possession for the player.

## 5. One frame: the intent in the middle

```mermaid
flowchart LR
    PI[PlayerInput<br/>autoload, possesses one agent] -->|writes| I
    BR[Brain slot<br/>AIBrain / MeleeEnemyBrain] -->|writes| I
    I[AgentIntent<br/>move_dir, face_dir, aim_angle, aim_distance,<br/>jetting, shoot, melee, dodge, pitch_index]
    I -->|movement_system.tick| MV[Movement + Jetpack]
    I -->|visual_system.tick| VS[Visual: facing]
    I -->|apply_aim| AC[AimController]
    I -->|apply_aim_intent| GC[GunController]
    I -->|melee_pressed| MA[MeleeAttack.try_attack]
    MV -. movement_state_changed .-> VS
```

`Agent._physics_process()` is the whole frame: if alive and not frozen, it ticks movement with the
intent, then the visual, then aim, gun and melee. Whoever writes the intent (the player's input, or a
brain) never knows who reads it, and the readers never know who wrote it (AGENT_SYSTEM.md: "Neither
side knows about the other"). Possessing an agent is only pointing `PlayerInput` at its intent.

## 6. How the parts hear about each other

The source finds parts three ways:

1. **Look up by path:** a part's `setup(agent)` or the shell's `_resolve_references()` gets a node
   by its well-known name (`StatsSystemSlot/StatsSystem/Health`, `VisualSystemSlot/VisualSystem/AttachmentRig/Hand`).
   `ConceptVisual` reads `agent.aim_controller` and `agent.movement` every frame this way.
2. **Handed in:** `_wire_systems()` gives a part the others it needs (`movement_system.wire(body, intent, speed, melee, tracker)`,
   `gun_controller.init(agent, hand, intent)`).
3. **Signals (listen):** a part announces something happened; whoever cares connected to it. The
   sender does not know who is listening. Who connects them:

```mermaid
flowchart LR
    MOV[Movement] -- movement_state_changed --> VIS[Visual: facing, walk/idle/fly clip]
    MOV -- knockback_ended --> TV[TerrainVision]
    MEL[MeleeAttack] -- attack_triggered --> MOV2[Movement: lunge]
    MEL -- body_hit --> AG[Agent: hit that hurtbox]
    HB[Hurtbox] -- hit_received --> AG2[Agent: self-hit and team gate,<br/>knockback, confirm_hit]
    BODY[ProbedBody] -- knocked --> TV
    TT[TileTracker] -- tile_changed --> AG3[Agent re-emits tile_changed]
    RS[Respawn] -- respawn_ready --> AG4[Agent: respawn]
    HL[Health] -- damage_taken --> HF[HitFlashSprite3D]
    HL -- died --> HBB[HealthBarBroadcaster]
    SPR[SpriteManager] -- animation_finished_oneshot --> AG5[Agent: free after death]
    CAM[CameraManager] -- active_direction_changed --> SPR2[SpriteManager / PartSpriteManager: row]
    DET[DetectOthers area] -- body_entered/exited --> BRN[Brain: set_agro / clear_agro]
```

| Connected in | Signals |
|---|---|
| `Agent._wire_systems()` | `hit_received`, `body_hit`, `tile_changed`, `respawn_ready`, `knocked`, `knockback_ended`; perception's aggro area to the brain |
| `MovementSystem.wire()` | `attack_triggered` |
| `Agent.update_visual()` | `connect_movement` (`movement_state_changed`), `animation_finished_oneshot` |
| the visual's own `setup()` | `damage_taken`, `died`, the camera's `active_direction_changed` |

Signals to the whole game go through the `SignalBus` autoload: `active_player_changed`,
`agent_despawned`, `player_died`, `player_respawned`.

**In C++** a signal is a list of callbacks: `connect` adds a function to the list, `emit` calls them
all (`std::vector<std::function<void(Args...)>>`, or a library such as sigslot). It is the observer
(publish/subscribe) pattern.

## 7. The visual slot in detail

```mermaid
classDiagram
    direction LR
    class AgentVisualConfig {
        <<the archetype's visual>>
        visual_type: PlayableCharacter, EnemyMob
        visual_id: an entry, or random
        proto_mesh_scene
    }
    class VisualSystem {
        <<visual_system.gd: mob_visual_system, player_visual_system>>
        setup(agent)
        init_from_config(config)
        tick(intent): facing from move_dir, else face_dir
        _on_movement_state_changed: facing + clip
    }
    class SpriteManager {
        <<BBSpriteRenderer>>
        8 rows by facing against the camera
        set_action_from_move_state()
        signal animation_finished_oneshot
    }
    class ProtoMesh {
        one model under AttachmentRig, turns with the agent
    }
    class ConceptVisual {
        <<concept_player_visual.gd>>
        setup(agent): self-wired, ignores the config
        Head: turns to the aim target
        Body: 8-way snap to the aim
        Legs: clip from move against facing
    }
    class PartSpriteManager {
        TorsoSprite, LegsSprite
        arm pitch from intent.pitch_index
    }
    VisualSystem *-- SpriteManager
    VisualSystem *-- ProtoMesh
    ConceptVisual *-- PartSpriteManager
    AgentVisualConfig ..> VisualSystem : read by init_from_config
```

- **`VisualSystem`** (the mobs, via `mob_visual_system.tscn`) is the simple one: either a sprite sheet
  (`SpriteManager`, picked from the `visual_type` database by `visual_id`, `random` within that
  database) or, when the archetype sets `proto_mesh_scene`, one model turned with the agent. It
  gets its facing from the intent (`tick`) and from movement's `movement_state_changed`, which also
  picks idle, walk or fly.
- **`ConceptVisual`** (the player and AI allies) is the advanced one: head, body and legs move apart
  (aim against movement), drawn as two sprite layers by `PartSpriteManager` when it has a config. It
  does not read `AgentVisualConfig`: `update_visual()` finds no `VisualSystem` and returns.
- Both put a `Hand` marker under `AttachmentRig`; the gun is mounted on it in `setup_weapon_system()`.
- Which one an agent uses is set by its agent type (section 3), not by the archetype; the archetype
  only fills it in.
- `ConceptVisual` is the player visual: the name is left over from building the three-piece system,
  not a different kind of thing. It and `VisualSystem` are two implementations of the same slot and
  may share one type.
- **The three-piece system is the one-piece system three times over**, plus logic of its own that
  works from the same information a one-piece visual is fed (facing, move state, aim, pitch) and gives
  each piece its own direction and clip (head to the aim, body snapped, legs by the move against the
  facing). The names are free (three-piece / one-piece, player / mob); what matters is the piece count.
- **The one-piece system manages exactly one thing**: one sprite sheet or one mesh, with one basic
  8-direction state against the camera. The sheet (`SpriteManager`) or the model (`ProtoMesh`, the
  development stand-in) is a drop-in nested inside it. If it has neither, nothing is drawn.

## 8. The port now, against the source

What our C++ port has today for each part of this page, so the two can be compared. Checked
2026-12-31 against `game/squadfare/src/agents/`. A drift is where the port does not do what the
source does.

**New archetypes:** the source makes them as `.tres` files in Godot's inspector; the port's Agents tab
copies a mob's file under a new id (**New from picked...**, `ed_agent_new`) and edits its look there.

**The makeup** (the Agents tab) lists the slots in the source's order and groups (nine slots, the nodes
on every agent, the nodes its type adds), the agent type, and by each slot the source scene it stands
for. Perception shows empty: the port has no perception parts of its own (`Occupant` tracks the tile,
in Body; the aggro radius is a brain number, `MeleeEnemyTuning`).

**The visual slot**

| Source | Port now | |
|---|---|---|
| `VisualSystemSlot` holds one visual scene | no slot object: `VisualConfig` on the agent (its archetype's visual), and the components `agentVisualSystem` puts on for it (`Visual`, `PartVisual`, `ProtoMesh`, `Sprite8`) (`agents/visual/agent_visual.cpp`) | same idea, ECS form |
| One-piece `VisualSystem`: a sheet (`SpriteManager`) | `Visual{id}` + `Sprite8` on the agent: one 8-direction sheet from `characters.json`, facing from its velocity (`agent_visual.cpp`) | same |
| One-piece `VisualSystem`: a model (`ProtoMesh`) | `ProtoMesh{model}`: one `ModelVisual` child turned to the sector of its velocity (`agents/visual/proto_mesh.cpp`) | same |
| Three-piece `ConceptVisual` + `PartSpriteManager` (`LegsSprite`, `TorsoSprite`) | `PartVisual` → `Torso` (`agents/visual/torso.cpp`): the legs on the agent's own `Sprite8`, the torso a child `SpriteVisual`. The torso's row comes from the legs' direction and its column from the arm pitch; the body snaps 8-way to the aim (`torsoFacingSystem`); the legs' clip from the move against the facing (`legsAction`) | same two sprite layers; each sheet set in the archetype's `visual` (`legs_sheet`, `torso_sheet`), swappable in the Agents tab. The head (a 3D model in the source, never built there) is `head_mesh`, greyed out. The torso is not a `Sprite8` of its own |
| Legs fly when `AIRBORNE` | fly when off the ground or jetting | fixed 2026-12-31 (was jetting only) |
| The agent type picks the visual | the archetype picks it (`system` in its `visual`); the factory only puts the archetype's `VisualConfig` on the agent, three-piece by default for the agent kit, one-piece for mobs (`agents/agent_factory.cpp`) | changed on purpose (2026-12-31): any agent may wear either |
| The archetype's `AgentVisualConfig` (`visual_type`, `visual_id`, `proto_mesh_scene`) | the file's `visual` object: `system`, `visual_type`, `visual_id`, `proto_mesh` (the visuals table, `agents/visual/visual_config.h`) | same, plus `system` |
| `random` picks within its `visual_type` database | `random` picks within its `visual_type` (the `types` groups in `characters.json`: `PlayableCharacter`, `EnemyMob`) (`agents/visual/characters.cpp`) | same (fixed 2026-12-31) |
| Neither sheet nor model: nothing drawn | nothing drawn, and an error in the log naming the agent | same (fixed 2026-12-31; the placeholder fallback is gone) |
| (none) | `sf_visual` / `sf_visual_set`, a player_start's `visual`: a one-piece sheet on the player, to compare | port only |

