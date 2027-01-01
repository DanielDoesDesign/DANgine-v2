# Agent composition

What an agent is made of: the entity tree (the agent and its child entities) and the components on
each, for the player and for a mob, as the game's factory builds them. Then the Agents tab's
Composition menu that will show them (`docs/design/AGENTS_TAB.md` step 6). Checked against the code on
2026-12-31 (`game/squadfare/src/agents/agent_factory.cpp`, `engine/src/scene/agent.cpp`,
`agents/visual/torso.cpp`, `guns/gun_visual.cpp`, `agents/visual/proto_mesh.cpp`).

## 1. The player's tree

`spawnPlayerAgent`: one root entity, with up to three children parented by `attachChild`
(`scene_node.h`). The torso comes with the multi-part look, the hand only while a gun with a model is
held, and the ears are always added.

```mermaid
classDiagram
    direction LR
    class player {
        <<entity: root>>
        Name "player"
        Transform
    }
    class torso {
        <<child: visual/torso.cpp>>
        Name "torso"
        Transform (at the agent's point)
        SpriteVisual (the torso sheet)
    }
    class hand {
        <<child: guns/gun_visual.cpp>>
        Transform (kHand, follows the aim)
        ModelVisual (the held gun)
    }
    class audio_listener {
        <<child: agent_factory.cpp>>
        Name "audio_listener"
        Transform (kEarHeight)
        AudioListener
    }
    player *-- torso : multi-part look
    player *-- hand : a gun is held
    player *-- audio_listener : ears
```

## 2. The player's components, by who owns them

All on the root. Engine core comes from `makeAgent` and `possess`, the modules come from
`addAgentKit`, and so does Squadfare's own (plus `SelfHit` and `Collector` from `spawnPlayerAgent`).
The AI bots (`spawnAiAgent`) get the same kit, with a `Brain` and `StayAwake` added and no
`SelfHit`, `Collector` or ears.

```mermaid
classDiagram
    direction TB
    namespace Engine_core {
        class Transform
        class PrevPose
        class Intent
        class Controller
        class Movement
        class BodyState
        class AgentBody {
            the character's box
        }
        class PickBox
        class SpriteVisual
        class BlobShadow
    }
    namespace Engine_modules {
        class Health
        class Hurtbox
        class Team
        class SelfHit
        class Sprite8
        class Collector
    }
    namespace Squadfare {
        class Mover
        class Stamina
        class Jetpack
        class MeleeAttack
        class GunController {
            loadout, slot, held
        }
        class AimController {
            radius, target
        }
        class Inventory
        class Visual
        class PartVisual
        class Torso
        class Respawn
    }
```

`Health`, `Hurtbox`, `Team` and `SelfHit` come from the combat module, `Sprite8` from sprites8, and
`Collector` from loot. Of all these, only the reflected ones (`DANGINE_REFLECT_COMPONENT`) can show
fields today: Transform, SpriteVisual, BlobShadow, Health, Hurtbox, Team, Intent and Controller (the
last two live, read only). The rest show their name only until they are reflected.

## 3. A mob's tree and components

`spawnMob`: one root, a child only when the archetype has a proto mesh. No agent slots from
`makeAgent`: a `ProbedBody` (occupancy module) instead of `AgentBody`.

```mermaid
classDiagram
    direction LR
    class mob {
        <<entity: root>>
        Name, Transform, PrevPose
        ProbedBody
        Mover
        PickBox
        Brain
        MeleeEnemyTuning
        Navigation
        MeleeAttack
        Health, HealthBar
        Hurtbox, Team
        LootDrop
        Visual or ProtoMesh
        Tint
        Sprite8, SpriteVisual, BlobShadow
    }
    class proto_mesh {
        <<child: visual/proto_mesh.cpp>>
        Name "proto_mesh"
        Transform (yaw 180)
        ModelVisual
        Tint
    }
    mob *-- proto_mesh : archetype has protoMesh
```

## 4. The Makeup panel (built)

The Agents tab's Makeup panel draws this structure as slots (`dangine/editor/composition.h`, the
slots from `game/squadfare/src/editor/agent_slots.cpp`): each slot in its colour when filled, dark
`<empty>` when not, then Other and the children. A click on a component shows its fields in the
Inspector.

```mermaid
flowchart LR
    Slots["agent_slots.cpp (game)<br/>slot names, components, colours"] -->|setCompositionSlots| Tree["compositionTree (engine)"]
    Bench["the bench's agent"] --> Tree
    Tree -->|a component picked| Inspector["compositionInspector<br/>its fields, read only"]
```
