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
