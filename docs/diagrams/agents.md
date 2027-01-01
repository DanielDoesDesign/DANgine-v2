# Agents

What an agent is, how it acts each tick, and the kinds Squadfare builds. Checked against the code on
2026-12-29 (`engine/include/dangine/agent.h`, `ai/brain.h`, `game/squadfare/src/agents/`).

## 1. What an agent is

An agent is an entity with three slots every agent has (Intent, Controller, BodyState) and a body.
The engine owns the slots and the order they run in; the game decides what fills them.

```mermaid
classDiagram
    direction LR
    namespace Engine {
        class Entity {
            EntityId id
            Scene scene
        }
        class Agent {
            intent() Intent
            controller() Controller
            bodyState() BodyState
            character() PlayerBody or null
            possessed() bool
        }
        class Intent {
            move, yaw, aim
            run, jump, lift
            actions
        }
        class Controller {
            string kind
        }
        class Movement {
            string rules
        }
        class BodyState {
            velocity
            onGround
            knockedBack
        }
        class AgentBody {
            PlayerBody body
        }
        class ProbedBody {
            occupancy module
        }
        class Brain {
            string type
            string state
            Blackboard board
        }
        class Visual {
            string id
        }
    }
    Entity <|-- Agent : is a
    Agent *-- Intent : always
    Agent *-- Controller : always
    Agent *-- BodyState : always
    Agent o-- Movement : optional
    Agent o-- AgentBody : player and AI agents
    Agent o-- ProbedBody : mobs
    Agent o-- Brain : when controller is brain
    Agent o-- Visual : optional
```

- **Intent** is what it wants this tick. Everything else either writes it (controller, brain,
  movement rules) or reads it (body, visuals, weapons).
- **Two kinds of body.** `AgentBody` is the engine's Jolt character (the player and the AI agents).
  `ProbedBody` is the occupancy module's cheap body with no physics shape (mobs, by the hundred). Both
  write `BodyState`, so nothing downstream cares which one moved it.

**Seeing it in the editor:** select any agent (player, AI agent, mob) and Properties lists its
**Agent slots** first, one section each, empty slots greyed, then every other component, the game's
included. The slots show their live values (read only). The **AI** helper (`dbg_ai`: Quick Edit's
View panel, the studio's Debug layer, F2 > Settings > Helpers) puts a badge over each agent:
Squadfare's two state squares (left the movement, right the brain), then the brain and its state,
then the move.

## 2. One tick of an agent

```mermaid
flowchart LR
    subgraph Engine["Engine: agentSystem (agent.cpp)"]
        C["Controller<br/>writes the Intent"] --> M["Movement rules<br/>shape the Intent"]
        M --> B["Character body<br/>moves (Jolt)"]
    end
    subgraph Squadfare["Squadfare: LevelState::update"]
        PB["probedBodySystem<br/>moves the mobs"]
        W["meleeAttackSystem<br/>GunController (combat)"]
        V["agentVisualSystem<br/>8-way sprite, action"]
        S["staminaSystem<br/>respawnSystem"]
    end
    K["squadfare_player<br/>the keys"] -.-> C
    BR["brain: ai, melee_enemy,<br/>wander, showcase"] -.-> C
    M --> PB
    B --> BS[("BodyState")]
    PB --> BS
    BS --> V
    M --> W
```

1. **Controller** writes the Intent: `squadfare_player` (the keys, `input/player_intent`) for the
   player, or `brain` for everyone else, which runs the agent's registered brain type.
2. **Movement rules** shape it: `squadfare` (run, dodge, lunge, stamina, jetpack) or `squadfare_mob`
   (8-way snap, the state the sprite shows), in `movement/mover.cpp`.
3. **Body** moves by it. The character bodies move inside `agentSystem`, the probed bodies later in
   `probedBodySystem`.
4. **Readers** act on it: melee swings and guns fire from its actions, the visual picks the facing
   and action from the body's motion and the movement state.

Asleep agents (far from the player, `sleepSystem`) skip steps 1 and 2; `StayAwake` keeps one going.

## 3. The four kinds the factory builds

`agents/agent_factory.cpp` puts a different set of components on each kind.

```mermaid
flowchart TB
    F["agent_factory"] --> P["wirePlayer<br/><b>the player</b>"]
    F --> A["spawnAiAgent<br/><b>AI agent</b><br/>ALLIED_AI_n / ENEMY_AI_n"]
    F --> MB["spawnMob<br/><b>mob</b><br/>mob archetype"]
    F --> WD["spawnWanderer<br/><b>benchmark mob</b>"]

    P --- P1["controller squadfare_player<br/>rules squadfare<br/>AgentBody, possessed<br/>Mover, Stamina, Jetpack<br/>MeleeAttack, GunController<br/>Health, Hurtbox, Team 1<br/>Respawn, PartVisual"]
    A --- A1["controller brain: ai<br/>rules squadfare<br/>AgentBody<br/>Mover, Stamina, Jetpack<br/>MeleeAttack, GunController, Inventory<br/>Health, Hurtbox, Team n<br/>Respawn, PartVisual, StayAwake"]
    MB --- M1["controller brain: archetype's<br/>rules squadfare_mob<br/>ProbedBody, Navigation<br/>Mover, MeleeEnemyTuning<br/>MeleeAttack<br/>Health, HealthBar, Hurtbox, Team 2<br/>LootDrop, Visual or ProtoMesh, PickBox"]
    WD --- W1["controller brain: wander<br/>rules squadfare_mob<br/>ProbedBody<br/>no sprite, no weapon"]
```

- The player and the AI agents are built the same way apart from who drives them: the player has the
  keys and is possessed (the engine's Player drives its body and the camera follows it).
- Mobs have no Respawn: they are removed when they die (`common/death.cpp`) and drop their loot.
- The showcase level's mobs are ordinary mobs with the `showcase` brain, no MeleeAttack, and the
  team of their marker (`gameplay_elements/showcase_mob.cpp`).

## 4. The brains

A brain only decides: it reads the scene and writes the Intent. Each is a registered type with its own
states (`Brain::state`).

**melee_enemy** (the wave mob, `brain/melee_enemy_brain.cpp`):

```mermaid
stateDiagram-v2
    [*] --> flow
    flow --> aggro : player within aggro radius
    aggro --> attack : within attack range
    attack --> aggro : out of range
    aggro --> flow : far beyond aggro radius
    flow : follow the flow field to the Command
    aggro : close in, strafe side flips
    attack : stand, face, hold melee
```

**ai** (the AI agents, `brain/ai_brain.cpp`):

```mermaid
stateDiagram-v2
    [*] --> wander
    wander --> task : a task is queued
    task --> wander : task done
    wander --> agro : enemy agent within 20 m
    task --> agro : enemy agent within 20 m
    agro --> wander : target gone or dead
    wander : a random direction every second
    task : wander, move to, attack, retreat
    agro : hold 5 m, aim, hold the trigger
```

Tasks come from the console (`sf_task`) for now; GOAP will push them later (`docs/design/AI.md`).

## 5. Death and respawn

For agents with a `Respawn` (the player and the AI agents; `respawn/respawn.cpp`):

```mermaid
stateDiagram-v2
    [*] --> alive
    alive --> dead : Health reaches 0
    dead --> hidden : after 2 s
    hidden --> alive : AI, 5 s, lives left
    hidden --> waiting : player, 5 s, lives left
    waiting --> alive : left click (manual respawn)
    hidden --> gone : no lives left
    dead : no control, no hits, death action plays
    alive : full health at a spawn point
```

Each respawn costs a life (3 to start).
