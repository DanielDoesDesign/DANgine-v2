#include "prefabs.h"

#include "weapons.h"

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

// A Blockbench building: every cube taller than a step is a collider (walk over floor slabs);
// the whole footprint blocks the walk grid.
void addModelColliders(GameContext& ctx, Entity e, const ModelAsset& model) {
    const Transform t = *ctx.registry.get<Transform>(e);
    for (const dangine::ObjObject& o : model.obj.objects) {
        if (o.boundsMax.y - o.boundsMin.y < 0.25f) continue;
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 c((i & 1) ? o.boundsMax.x : o.boundsMin.x, (i & 2) ? o.boundsMax.y : o.boundsMin.y,
                              (i & 4) ? o.boundsMax.z : o.boundsMin.z);
            lo = glm::min(lo, local(t, c));
            hi = glm::max(hi, local(t, c));
        }
        ctx.collision->addBox({lo, hi});
    }
    ctx.registry.add<Solid>(e, {placedBounds(model.obj, t)});
}

// Something lying on the ground to walk over and take.
void addPickup(GameContext& ctx, Entity e, dangine::TextureHandle texture, glm::vec2 size, std::string item, int count = 1) {
    ctx.registry.add<SpriteVisual>(e, {.texture = texture, .size = size, .lift = 0.25f, .bob = 0.06f, .minLight = 0.6f});
    ctx.registry.add<Pickup>(e, {std::move(item), 0.8f, count});
}

// What makes a monster: a body that walks with character physics, a brain, health, a bite.
// Level scaling (biomes.cpp) multiplies these once the monster is placed.
struct MonsterStats {
    float hp = 30.0f, damage = 8.0f, range = 1.2f, cooldown = 1.1f;
    float walk = 2.4f, jump = 3.6f, halfWidth = 0.35f, height = 0.65f, sight = 9.0f;
    int xp = 10; // bounty at level 1
};

void addMonster(GameContext& ctx, Entity e, const MonsterStats& s) {
    Body body;
    body.settings.walkSpeed = s.walk;
    body.settings.jumpSpeed = s.jump;
    body.settings.airAccel = 6.0f;
    body.settings.halfWidth = s.halfWidth;
    body.settings.height = s.height;
    body.settings.eyeHeight = s.height * 0.8f;
    body.controller.position = ctx.registry.get<Transform>(e)->position;
    ctx.registry.add<Body>(e, body);
    ctx.registry.add<Health>(e, {.hp = s.hp, .max = s.hp});
    ctx.registry.add<Brain>(e, {.sightRange = s.sight, .home = body.controller.position, .rng = 0x9E3779B9u ^ e});
    ctx.registry.add<Attacker>(e, {.damage = s.damage, .range = s.range, .cooldown = s.cooldown});
    ctx.registry.add<Loot>(e, {"gem"});
    ctx.registry.add<Bounty>(e, {s.xp});
}

// A billboard with a fixed collider (trees, graves, pillars); halfWidth 0 = walk through it.
void addProp(GameContext& ctx, Entity e, const char* texture, glm::vec2 size, float halfWidth, float height) {
    ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.texture(*ctx.renderer, texture), .size = size});
    if (halfWidth > 0.0f) addSolid(ctx, e, boxAround(ctx.registry.get<Transform>(e)->position, halfWidth, height));
}

dangine::TextureHandle tex(GameContext& ctx, const char* path) { return ctx.assets.texture(*ctx.renderer, path); }

// A person: a 2-frame breathing sprite you can talk to (quests name them by id).
void addNpc(GameContext& ctx, Entity e, const char* id, const char* name, const char* texture) {
    ctx.registry.add<SpriteVisual>(e, {.texture = tex(ctx, texture), .size = {1.1f, 2.2f}, .frames = 2, .fps = 1.2f,
                                       .minLight = 0.45f});
    ctx.registry.add<Npc>(e, {id, name});
    ctx.registry.add<Interactable>(e, {std::string("Talk to ") + name, "talk", 2.6f});
    addSolid(ctx, e, boxAround(ctx.registry.get<Transform>(e)->position, 0.3f, 1.8f));
}

using Recipe = std::function<void(GameContext&, Entity)>;

const std::map<std::string_view, Recipe>& recipes() {
    static const std::map<std::string_view, Recipe> table = [] {
    std::map<std::string_view, Recipe> t = {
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
             ctx.registry.add<ModelVisual>(e, {&ctx.assets.crypt});
             addModelColliders(ctx, e, ctx.assets.crypt);
             const glm::vec3 a = local(t, {-0.9f, 0.0f, 0.6f}), b = local(t, {0.9f, 2.8f, 2.6f});
             ctx.registry.add<Portal>(e, {"test_room", "start", {glm::min(a, b), glm::max(a, b)},
                                          "You descend the crypt stairs into the dark...",
                                          local(t, {0.0f, 0.0f, 5.2f})});
             ctx.spawns["_door"] = {local(t, {0.0f, 0.0f, 5.2f}), t.yawDeg + 180.0f}; // named by applyEntityParams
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
        {"house",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<ModelVisual>(e, {&ctx.assets.house});
             addModelColliders(ctx, e, ctx.assets.house);
         }},
        {"well",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<ModelVisual>(e, {&ctx.assets.well});
             addModelColliders(ctx, e, ctx.assets.well);
             ctx.registry.add<Interactable>(e, {"Drink from the well", "heal", 2.4f});
         }},
        {"stall",
         [](GameContext& ctx, Entity e) {
             // The counter faces +Z; its merchant stands behind it.
             const Transform t = *ctx.registry.get<Transform>(e);
             ctx.registry.add<ModelVisual>(e, {&ctx.assets.stall});
             addModelColliders(ctx, e, ctx.assets.stall);
             spawnPrefab(ctx, "merchant", local(t, {0.0f, 0.0f, -0.25f}), t.yawDeg);
         }},
        {"merchant",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.texture(*ctx.renderer, "assets/textures/merchant.png"),
                                                .size = {1.1f, 2.2f}, .frames = 2, .fps = 1.2f,
                                                .minLight = 0.55f}); // lantern-lit under the awning
             ctx.registry.add<LightSource>(e, {.color = {1.1f, 0.8f, 0.45f}, .radius = 5.0f, .height = 1.2f}); // lantern
             ctx.registry.add<Interactable>(e, {"Trade with the merchant", "shop", 2.8f});
             ctx.registry.add<Shop>(e, {"\"Steel and arrows, potions for the brave. What'll it be?\"",
                                        {{"arrows", 10, 1},
                                         {"potion", 1, 2},
                                         {"weapon:dagger"},
                                         {"weapon:sword"},
                                         {"weapon:axe"},
                                         {"weapon:bow"},
                                         {"weapon:hammer"}}});
         }},
        {"quiver",
         [](GameContext& ctx, Entity e) {
             addPickup(ctx, e, ctx.assets.texture(*ctx.renderer, "assets/textures/quiver.png"), {0.5f, 0.75f}, "arrows", 10);
         }},
        {"potion",
         [](GameContext& ctx, Entity e) {
             addPickup(ctx, e, ctx.assets.texture(*ctx.renderer, "assets/textures/potion.png"), {0.45f, 0.45f}, "potion");
         }},
        {"slime",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<ModelVisual>(e, {&ctx.assets.slime});
             addMonster(ctx, e, {});
             ctx.registry.add<Squash>(e);
         }},
        {"bog_slime", // the slime's swamp cousin: murkier, tougher
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<ModelVisual>(e, {&ctx.assets.slime});
             ctx.registry.add<Tint>(e, {{0.55f, 0.72f, 0.4f}});
             ctx.registry.get<Transform>(e)->scale = glm::vec3(1.25f);
             addMonster(ctx, e, {.hp = 38.0f, .damage = 9.0f, .range = 1.4f, .walk = 2.2f, .halfWidth = 0.45f, .height = 0.8f, .xp = 14});
             ctx.registry.add<Squash>(e);
         }},
        {"wolf",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = tex(ctx, "assets/textures/wolf.png"), .size = {1.3f, 1.3f},
                                                .frames = 2, .fps = 6.0f});
             addMonster(ctx, e, {.hp = 24.0f, .damage = 7.0f, .range = 1.3f, .cooldown = 0.8f, .walk = 4.0f,
                                 .halfWidth = 0.4f, .height = 0.9f, .sight = 12.0f, .xp = 12});
         }},
        {"skeleton",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = tex(ctx, "assets/textures/skeleton.png"), .size = {1.1f, 2.2f},
                                                .frames = 2, .fps = 3.0f});
             addMonster(ctx, e, {.hp = 34.0f, .damage = 11.0f, .range = 1.5f, .cooldown = 1.2f, .walk = 2.6f,
                                 .halfWidth = 0.35f, .height = 1.8f, .sight = 10.0f, .xp = 16});
         }},
        {"wraith",
         [](GameContext& ctx, Entity e) {
             ctx.registry.add<SpriteVisual>(e, {.texture = tex(ctx, "assets/textures/wraith.png"), .size = {1.3f, 1.95f},
                                                .frames = 2, .fps = 2.5f, .lift = 0.25f, .bob = 0.12f, .minLight = 0.3f});
             addMonster(ctx, e, {.hp = 30.0f, .damage = 13.0f, .range = 1.5f, .cooldown = 1.3f, .walk = 3.0f,
                                 .halfWidth = 0.4f, .height = 1.8f, .sight = 14.0f, .xp = 20});
         }},
        {"elder", [](GameContext& ctx, Entity e) { addNpc(ctx, e, "elder", "Elder Maren", "assets/textures/elder.png"); }},
        {"hermit", [](GameContext& ctx, Entity e) { addNpc(ctx, e, "hermit", "Tobin the hermit", "assets/textures/hermit.png"); }},
        {"witch", [](GameContext& ctx, Entity e) { addNpc(ctx, e, "witch", "Mother Sedge", "assets/textures/witch.png"); }},
        {"ghost", [](GameContext& ctx, Entity e) {
             addNpc(ctx, e, "ghost", "The barrow ghost", "assets/textures/ghost.png");
             SpriteVisual* s = ctx.registry.get<SpriteVisual>(e);
             s->lift = 0.3f;
             s->bob = 0.1f;
             s->minLight = 0.8f;
         }},
        {"dead_tree", [](GameContext& ctx, Entity e) { addProp(ctx, e, "assets/textures/dead_tree.png", {3.0f, 6.0f}, 0.25f, 3.0f); }},
        {"reeds", [](GameContext& ctx, Entity e) { addProp(ctx, e, "assets/textures/reeds.png", {1.8f, 1.35f}, 0.0f, 0.0f); }},
        {"grave", [](GameContext& ctx, Entity e) { addProp(ctx, e, "assets/textures/grave.png", {0.7f, 1.05f}, 0.3f, 1.0f); }},
        {"pillar", [](GameContext& ctx, Entity e) { addProp(ctx, e, "assets/textures/pillar.png", {1.3f, 2.6f}, 0.45f, 2.4f); }},
    };
    // One pickup per weapon (its id is the prefab name), straight from the weapons table.
    for (const WeaponDef& w : weaponDefs()) {
        if (w.sprite.empty()) continue;
        t[w.id] = [&w](GameContext& ctx, Entity e) {
            addPickup(ctx, e, ctx.assets.texture(*ctx.renderer, std::string(w.sprite)), {0.8f, 0.8f},
                      "weapon:" + std::string(w.id));
        };
    }
    return t;
    }();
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
