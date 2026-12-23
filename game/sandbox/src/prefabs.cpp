#include "prefabs.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <functional>
#include <map>

namespace {

using dangine::Entity;

// Collider of a model's bounds placed at the transform (rotation in 90 degree steps is exact).
dangine::AABB placedBounds(const dangine::ObjModel& model, const Transform& t) {
    const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), t.position), glm::radians(t.yawDeg), {0, 1, 0});
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 c((i & 1) ? model.boundsMax.x : model.boundsMin.x, (i & 2) ? model.boundsMax.y : model.boundsMin.y,
                          (i & 4) ? model.boundsMax.z : model.boundsMin.z);
        const glm::vec3 p = glm::vec3(m * glm::vec4(c, 1.0f));
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    return {lo, hi};
}

glm::vec3 local(const Transform& t, const glm::vec3& p) { // model space -> world
    const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), t.position), glm::radians(t.yawDeg), {0, 1, 0});
    return glm::vec3(m * glm::vec4(p, 1.0f));
}

dangine::AABB boxAround(const glm::vec3& base, float halfWidth, float height) {
    return {base + glm::vec3(-halfWidth, 0.0f, -halfWidth), base + glm::vec3(halfWidth, height, halfWidth)};
}

void addSolid(GameContext& ctx, Entity e, const dangine::AABB& box) {
    ctx.registry.add<Solid>(e, {box});
    ctx.collision->addBox(box);
}

using Recipe = std::function<void(GameContext&, Entity)>;

const std::map<std::string_view, Recipe>& recipes() {
    static const std::map<std::string_view, Recipe> table = {
        {"torch",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.torch, .size = {0.8f, 1.6f}, .frames = 4,
                                                .fps = 8.0f, .fullbright = true});
             ctx.registry.add<LightSource>(e);
         }},
        {"barrel",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.barrel, .size = {1.0f, 1.0f}});
             const glm::vec3 p = ctx.registry.get<Transform>(e)->position;
             addSolid(ctx, e, {p + glm::vec3(-0.4f, 0.0f, -0.4f), p + glm::vec3(0.4f, 1.1f, 0.4f)});
         }},
        {"gem",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.gem, .size = {0.45f, 0.45f}, .frames = 4,
                                                .fps = 6.0f, .lift = 0.35f, .bob = 0.08f, .minLight = 0.7f});
             ctx.registry.add<Pickup>(e, {"gem"});
         }},
        {"chest",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<ModelVisual>(e, {&ctx.assets.chest});
             addSolid(ctx, e, placedBounds(ctx.assets.chest.obj, *ctx.registry.get<Transform>(e)));
         }},
        {"tree",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.tree, .size = {3.2f, 6.4f}});
             addSolid(ctx, e, boxAround(ctx.registry.get<Transform>(e)->position, 0.3f, 3.0f));
         }},
        {"rock",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.rock, .size = {1.8f, 1.35f}});
             addSolid(ctx, e, boxAround(ctx.registry.get<Transform>(e)->position, 0.6f, 1.0f));
         }},
        {"crypt",
         [](GameContext& ctx, Entity e) {
             // A Blockbench model: every cube taller than a step is a collider; the doorway is a
             // portal down to the dungeon; torches flank the door; arrivals from below appear outside.
             const Transform t = *ctx.registry.get<Transform>(e);
             const ModelAsset& model = ctx.assets.crypt;
             ctx.registry.add<ModelVisual>(e, {&model});
             for (const dangine::ObjObject& o : model.obj.objects) {
                 if (o.boundsMax.y - o.boundsMin.y < 0.25f) continue; // floor slabs: walk over them
                 glm::vec3 lo(1e30f), hi(-1e30f);
                 for (int i = 0; i < 8; ++i) {
                     const glm::vec3 c((i & 1) ? o.boundsMax.x : o.boundsMin.x, (i & 2) ? o.boundsMax.y : o.boundsMin.y,
                                       (i & 4) ? o.boundsMax.z : o.boundsMin.z);
                     lo = glm::min(lo, local(t, c));
                     hi = glm::max(hi, local(t, c));
                 }
                 ctx.collision->addBox({lo, hi});
             }
             ctx.registry.add<Solid>(e, {placedBounds(model.obj, t)}); // footprint (walk grid)
             const glm::vec3 a = local(t, {-0.9f, 0.0f, 0.6f}), b = local(t, {0.9f, 2.8f, 2.6f});
             ctx.registry.add<Portal>(e, {"test_room", "start", {glm::min(a, b), glm::max(a, b)},
                                          "You descend the crypt stairs into the dark...",
                                          local(t, {0.0f, 0.0f, 5.2f})});
             ctx.spawns["crypt_door"] = {local(t, {0.0f, 0.0f, 5.2f}), t.yawDeg + 180.0f};
             for (float side : {-1.7f, 1.7f}) spawnPrefab(ctx, "torch", local(t, {side, 0.0f, 4.0f}));
         }},
        {"exit",
         [](GameContext& ctx, Entity e) {
             // Stairs back up to daylight (dungeon side of the crypt).
             const glm::vec3 p = ctx.registry.get<Transform>(e)->position;
             ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.stairsUp, .size = {1.8f, 2.2f}, .fullbright = true});
             ctx.registry.add<Portal>(e, {"overworld", "crypt_door", boxAround(p, 0.55f, 2.0f),
                                          "You climb the stairs back into daylight."});
         }},
        {"slime",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<ModelVisual>(e, {&ctx.assets.slime});
             Body body;
             body.settings.walkSpeed = 2.4f;
             body.settings.jumpSpeed = 3.6f;
             body.settings.airAccel = 6.0f; // slimes steer mid-hop
             body.settings.halfWidth = 0.35f;
             body.settings.height = 0.65f;
             body.settings.eyeHeight = 0.5f;
             body.controller.position = ctx.registry.get<Transform>(e)->position;
             ctx.registry.add<Body>(e, body);
             ctx.registry.add<Health>(e, {.hp = 30.0f, .max = 30.0f});
             ctx.registry.add<Brain>(e, {.rng = 0x9E3779B9u ^ e});
             ctx.registry.add<Attacker>(e, {.damage = 8.0f, .range = 1.2f, .cooldown = 1.1f});
             ctx.registry.add<Squash>(e);
             ctx.registry.add<Loot>(e, {"gem"});
         }},
    };
    return table;
}

} // namespace

const std::vector<std::string_view>& prefabNames() {
    static const std::vector<std::string_view> names = [] {
        std::vector<std::string_view> n;
        for (const auto& [name, recipe] : recipes()) n.push_back(name);
        return n;
    }();
    return names;
}

dangine::Entity spawnPrefab(GameContext& ctx, std::string_view kind, const glm::vec3& position, float yawDeg) {
    const auto it = recipes().find(kind);
    if (it == recipes().end()) return dangine::kNoEntity;
    const Entity e = ctx.registry.create();
    ctx.registry.add<Name>(e, {std::string(kind)});
    ctx.registry.add<Transform>(e, {position, yawDeg});
    it->second(ctx, e);
    return e;
}
