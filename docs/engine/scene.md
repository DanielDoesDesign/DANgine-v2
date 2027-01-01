# The scene: entities, components, prefabs and hooks {#scene}

The scene layer (`engine/src/scene/`) is what a running game holds besides its own rules. It is how a
game built on DANgine gets levels, streaming, drawing, dialogue and the editor without writing them.

## Composition

DANgine has no entity class hierarchy. The rule (see @ref architecture): **entities are ids, data is
components, behaviour is systems, recipes are prefabs.**

| Piece | Where | Is |
|---|---|---|
| `Registry` | `registry.h` | entity ids plus one dense store per component type |
| core components | `components.h` | plain structs any game uses: `Name`, `Transform`, `SpriteVisual`, `ModelVisual`, `LightSource`, `Solid`, `Body`, `Portal`, `Sealed`, `Npc`, `InArea`, `RigVisual`, `Animator`... |
| game components | the game's own header (the sandbox: `game/sandbox/src/components.h`) | `Health`, `Brain`, `Pickup`, `Armory`... next to the core ones |
| systems | free functions over a `Scene` (`core_systems.h`) or the game's context | `lightingSystem`, `bodySystem`, `portalSystem`, `renderSystem`; the game's `combatSystem`... |
| prefabs | `PrefabRegistry` (`prefabs.h`), filled by the game | `scene.prefabs.spawn("slime", pos, yaw)` assembles components |

Iteration is `registry.each<A, B>([](EntityId e, A& a, B& b) {...})`. It walks A's store and skips
entities without B. Adding or removing components, or destroying entities, inside `each` is safe:
the changes are applied after the loop.

## World and Scene (`scene.h`)

- **`World`**: one loaded level. Its name and title, the grid map, the collision world, lighting,
  the meshes drawn for it (`LevelView`), terrain, areas and portals, biomes and named spawn points.
- **`Scene`**: the session around it. The registry, the active World, the asset caches
  (`AssetCache`, `assets.h`), the prefab registry, the renderer, the player, world flags
  (`"cleared:crypt"`), a pending level change (`travel`), and the editor's highlight and selection
  marks.

A game keeps its own state next to a Scene. The sandbox's `GameContext` holds a `Scene` plus the
game's assets, the HUD, the open shop and the danger level, and its systems take the
`GameContext`.

## How a game takes part: hooks

The engine provides the mechanism and the game registers what it means. The engine never names a
prefab, a weapon or a quest. Each hook may be left empty.

| Hook | In | The game says |
|---|---|---|
| `PrefabRegistry` | `scene.prefabs` | its prefab names, how to spawn one, each one's level-file params and editor folder, and its look as data (`look`, `prefab_look.h`: the editor's place ghost and thumbnails, the Mockup tab's references; a sprite part may name a texture the game holds, a frame `uv` and `faceCamera`, drawn by `lookSprites`) |
| reference looks | `look_references.h` | looks of things that are not prefabs (a game's agents, its projectiles), by folder: the Mockup tab's references; optional `spawn` (a live entity in the Mockup's own scene, ticked by `setLookReferenceTick`) and `apply` (`setLookReferenceApply`: the Mockup's Apply to game) |
| `LevelHooks` | `scene.levelHooks` | rewrite a level before it builds (generators), its params on each entity, fix-ups after loading, its play set up once the level is in (`levelLoaded`: nobody is possessed, the game makes its player, `makePlayerEntity`), its greeting on entering a level (`entered`), what `respawn` takes away |
| `SleepRules` | `scene.sleepRules` | which of its entities sleep far away, and which stay awake while fighting |
| `StoryHooks` | `scene.story` | quest rewards, items given in conversations, banners, its own conversation effects |
| `say`, `flashRed` | `scene` | a line for its HUD; which entities draw red this frame |
| `takeControl`, `lookText` | `scene` | close its menu when a command takes over (`level`, `cutscene`); what the crosshair is on (`look`) |
| errand kinds | `addErrandKind` | its own bot jobs (the sandbox: `hunt`) |
| editor hooks | `EditorHooks`, `DataTableSource` | see @ref editor |

A game calls `registerSceneCommands(scene, intro)` (`scene_commands.h`) for the console commands
every scene has: `level`, `respawn`, `spawn`, `flag`, `area_stream`, `cutscene`, `errand`, `quests`,
`say`, `noclip`, `look`, `cam_look`, `wireframe`, `rig_spawn`, `rig_play` and `doc_commands` (`intro`
opens the game's half of COMMANDS.md). `registerSceneWatches(scene)` adds the scene's watches.

## Worked example: a poison cloud

Goal: slimes can leave a cloud that hurts the player. Everything here is game code.

1. **Component** (the game's `components.h`): data only.
```
struct Poison { float dps = 5.0f; float radius = 1.5f; float life = 4.0f; };
```
2. **System** (`systems.cpp`): reads `Transform` and `Poison`, hurts the player, and destroys
   expired clouds.
```
void poisonSystem(dangine::Scene& scene, float dt) {
    auto& reg = scene.registry; // the state's own scene
    reg.each<dangine::Transform, Poison>([&](dangine::EntityId e, dangine::Transform& t, Poison& p) {
        // hurt the player if within p.radius, then p.life -= dt; destroy(e) when <= 0
    });
}
```
3. **Prefab** (`prefabs.cpp`): a `"poison_cloud"` recipe that adds `Name`, `Transform`, `Poison` and a
   `SpriteVisual`. Because it is in the prefab registry, it also works from the `spawn poison_cloud`
   console command, from level JSON (`{"type": "poison_cloud", "pos": [x, z]}`), from cutscenes and
   in the editor's Place list, with no further code.
4. **Call the system** in `Sandbox::onUpdate` (`main.cpp`), next to `combatSystem`.
5. **Test** it with a scenario in `tests/scenarios/` (see @ref devtools).

Removing `poisonSystem` removes the feature and nothing else: no other component knew about it.

## Where to start reading

`registry.h` (the whole mechanism in under 200 lines), `components.h`, `scene.h`, `prefabs.h`, then
`core_systems.cpp`. On the game side, `prefabs.cpp` (what a slime is) and the `GameContext`
constructor, which registers the hooks. Tests: `tests/test_registry.cpp`, and
`tests/engine_only/`, which shows the smallest app that uses all of it.
Related: @ref levels, @ref story, @ref game.
