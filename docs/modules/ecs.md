# The ECS: add a feature by composition {#ecs}

DANgine has no entity class hierarchy. The rule (see @ref architecture): **entities are ids, data
is components, behaviour is systems, recipes are prefabs.**

| Piece | Where | Is |
|---|---|---|
| `Registry` | `engine/include/dangine/registry.h` | entity ids + one dense store per component type |
| components | `game/sandbox/src/components.h` | plain structs, no virtuals (`Health`, `Body`, `Brain`, `Pickup`...) |
| systems | `systems.h`, `weapons.h`, `town.h`, ... | free functions `fooSystem(GameContext&, float dt)` |
| `GameContext` | `game_context.h` | the registry, the level, assets, the player: passed to every system |
| prefabs | `prefabs.h` / `prefabs.cpp` | `spawnPrefab(ctx, "slime", pos, yaw)` assembles components |

Iteration is `registry.each<A, B>([](Entity e, A& a, B& b) {...})`: it walks A's store and skips
entities without B. Adding or removing components, or destroying entities, inside `each` is safe
(applied after the loop).

## Worked example: a poison cloud

Goal: slimes can leave a cloud that hurts the player.

1. **Component** (`components.h`): data only.
```
struct Poison { float dps = 5.0f; float radius = 1.5f; float life = 4.0f; };
```
2. **System** (`systems.cpp`): reads `Transform` and `Poison`, writes `Health` of the player, and
   destroys expired clouds.
```
void poisonSystem(GameContext& ctx, float dt) {
    auto& reg = ctx.registry;
    reg.each<Transform, Poison>([&](Entity e, Transform& t, Poison& p) {
        // hurt the player if within p.radius, then p.life -= dt; destroy(e) when <= 0
    });
}
```
3. **Prefab** (`prefabs.cpp`): a `"poison_cloud"` recipe that adds `Name`, `Transform`, `Poison` and a
   `SpriteVisual`. It then also works from the `spawn poison_cloud` console command and from
   level JSON (`{"type": "poison_cloud", "pos": [x, z]}`) and shows in the editor's Place list.
4. **Call the system** in `Sandbox::onUpdate` (`main.cpp`), next to `combatSystem`.
5. **Test**: a scenario in `tests/scenarios/` (see @ref devtools).

Removing `poisonSystem` removes the feature and nothing else; no other component knew about it.

## Where to start reading

`registry.h` (162 lines, the whole mechanism), then `components.h`, then one small system
(`pickupSystem` in `systems.cpp`) and its prefab. Engine tests: `tests/test_registry.cpp`.
Related: @ref gameplay, @ref levels.
