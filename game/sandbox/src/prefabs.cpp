#include "prefabs.h"

#include "doors.h"
#include "game_data.h"
#include "loot.h"
#include "rigs.h"
#include "weapons.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <format>
#include <functional>
#include <map>
#include <set>
#include <sstream>

namespace {

using dangine::Entity;

// Collider of a model's bounds placed at the transform (rotation in 90 degree steps is exact).
dangine::AABB placedBounds(const dangine::ObjModel& model, const dangine::Transform& t) {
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

glm::vec3 local(const dangine::Transform& t, const glm::vec3& p) { // model space -> world
    const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), t.position), glm::radians(t.yawDeg), {0, 1, 0});
    return glm::vec3(m * glm::vec4(p, 1.0f));
}

dangine::AABB boxAround(const glm::vec3& base, float halfWidth, float height) {
    return {base + glm::vec3(-halfWidth, 0.0f, -halfWidth), base + glm::vec3(halfWidth, height, halfWidth)};
}

void addSolid(GameContext& ctx, Entity e, const dangine::AABB& box) {
    ctx.scene.registry.add<dangine::Solid>(e, {box});
    ctx.scene.world.collision.addBox(box);
}

// A Blockbench building: every cube taller than a step is a collider (walk over floor slabs);
// the whole footprint blocks the walk grid.
void addModelColliders(GameContext& ctx, Entity e, const dangine::ModelAsset& model) {
    const dangine::Transform t = *ctx.scene.registry.get<dangine::Transform>(e);
    for (const dangine::ObjObject& o : model.obj.objects) {
        if (o.boundsMax.y - o.boundsMin.y < 0.25f) continue;
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 c((i & 1) ? o.boundsMax.x : o.boundsMin.x, (i & 2) ? o.boundsMax.y : o.boundsMin.y,
                              (i & 4) ? o.boundsMax.z : o.boundsMin.z);
            lo = glm::min(lo, local(t, c));
            hi = glm::max(hi, local(t, c));
        }
        ctx.scene.world.collision.addBox({lo, hi});
    }
    ctx.scene.registry.add<dangine::Solid>(e, {placedBounds(model.obj, t)});
}

// Blockbench props (tools/blockbench/scripts/assets.js, models/bb/<name>.obj): one art style,
// 16 texels per metre. Returns the model, or nullptr if the file is missing (logged once).
const dangine::ModelAsset* addBbModel(GameContext& ctx, Entity e, std::string_view name) {
    const dangine::ModelAsset* m = ctx.scene.assets.model(*ctx.scene.renderer, blockbenchModelPath(name));
    ctx.scene.registry.add<dangine::ModelVisual>(e, {m});
    return m;
}

// A prop with one box collider round its foot (trunks, posts, stones): what the billboard had.
void addBbProp(GameContext& ctx, Entity e, std::string_view name, float halfWidth, float height) {
    addBbModel(ctx, e, name);
    if (halfWidth > 0.0f) addSolid(ctx, e, boxAround(ctx.scene.registry.get<dangine::Transform>(e)->position, halfWidth, height));
}

// A world piece: its cubes are the colliders.
void addBbPiece(GameContext& ctx, Entity e, std::string_view name) {
    if (const dangine::ModelAsset* m = addBbModel(ctx, e, name)) addModelColliders(ctx, e, *m);
}

// Something to take, turning slowly just off the ground.
void addBbPickup(GameContext& ctx, Entity e, std::string_view name, std::string item, int count = 1) {
    addBbModel(ctx, e, name);
    dangine::ModelVisual& v = *ctx.scene.registry.get<dangine::ModelVisual>(e);
    v.lift = 0.12f;
    v.bob = 0.05f;
    v.spin = 70.0f;
    ctx.scene.registry.add<Pickup>(e, {std::move(item), 0.8f, count});
}

// The world pieces with nothing but a model and its colliders.
constexpr std::string_view kBbPieces[] = {"crate",  "fence",   "cart",     "signpost", "bench",    "table",
                                          "anvil",  "haybale", "bush",     "mushroom", "logpile",  "cauldron",
                                          "bookshelf", "banner", "bucket"};

dangine::TextureHandle tex(GameContext& ctx, const char* path) { return ctx.scene.assets.texture(*ctx.scene.renderer, path); }

// Names that outlive a table reload (prefab names are string_views).
std::string_view stableName(std::string_view name) {
    static std::set<std::string, std::less<>> names;
    return *names.emplace(name).first;
}

void warnOnce(std::string_view what) {
    static std::set<std::string, std::less<>> said;
    if (said.emplace(what).second) dangine::log::warn("prefabs: {}", what);
}

// "0.55 0.72 0.4" (spaces or commas) -> colour; `fallback` if not three numbers.
glm::vec3 parseVec3(const std::string& text, glm::vec3 fallback) {
    std::string t = text;
    std::replace(t.begin(), t.end(), ',', ' ');
    std::istringstream in(t);
    glm::vec3 v;
    return (in >> v.x >> v.y >> v.z) ? v : fallback;
}

// A table row for a prefab kind (assets/data/<table>.csv), or -1 (logged once).
int dataRow(std::string_view table, std::string_view id) {
    const int row = gameTable(table)->findRow(id);
    if (row < 0) warnOnce(std::format("no row '{}' in {}.csv: using defaults", id, table));
    return row;
}

// A billboard from a table row's sprite columns.
void addSpriteFromRow(GameContext& ctx, Entity e, const dangine::DataTable& t, int row, const std::string& sprite) {
    ctx.scene.registry.add<dangine::SpriteVisual>(e, {.texture = tex(ctx, sprite.c_str()),
                                       .size = {t.getFloat(row, "sprite_w", 1.1f), t.getFloat(row, "sprite_h", 2.2f)},
                                       .frames = t.getInt(row, "frames", 2),
                                       .fps = t.getFloat(row, "fps", 2.0f),
                                       .lift = t.getFloat(row, "lift", 0.0f),
                                       .bob = t.getFloat(row, "bob", 0.0f),
                                       .minLight = t.getFloat(row, "min_light", 0.0f)});
}

// What makes a monster (a row of enemies.csv): a body that walks with character physics, a
// brain, health, a bite, loot and a bounty. Level scaling (biomes.cpp) multiplies these once the
// monster is placed. A missing row or cell gives the defaults below.
void addMonster(GameContext& ctx, Entity e, std::string_view kind) {
    const dangine::DataTable& t = *gameTable("enemies");
    const int row = dataRow("enemies", kind);
    const std::string model = t.getString(row, "model"), sprite = t.getString(row, "sprite");
    if (!sprite.empty()) addSpriteFromRow(ctx, e, t, row, sprite);
    else ctx.scene.registry.add<dangine::ModelVisual>(e, {ctx.scene.assets.model(*ctx.scene.renderer, model.empty() ? "assets/models/slime.obj" : model)});
    if (t.has(row, "tint")) ctx.scene.registry.add<dangine::Tint>(e, {parseVec3(t.getString(row, "tint"), glm::vec3(1.0f))});
    if (const float scale = t.getFloat(row, "scale", 1.0f); scale != 1.0f) ctx.scene.registry.get<dangine::Transform>(e)->scale = glm::vec3(scale);
    if (t.getBool(row, "squash", false)) ctx.scene.registry.add<Squash>(e);

    const float hp = t.getFloat(row, "hp", 30.0f);
    dangine::Body body;
    body.settings.walkSpeed = t.getFloat(row, "speed", 2.4f);
    body.settings.jumpSpeed = t.getFloat(row, "jump", 3.6f);
    body.settings.airAccel = 6.0f;
    body.settings.halfWidth = t.getFloat(row, "half_width", 0.35f);
    body.settings.height = t.getFloat(row, "height", 0.65f);
    body.settings.eyeHeight = body.settings.height * 0.8f;
    body.controller.position = ctx.scene.registry.get<dangine::Transform>(e)->position;
    ctx.scene.registry.add<dangine::Body>(e, body);
    ctx.scene.registry.add<Health>(e, {.hp = hp, .max = hp});
    ctx.scene.registry.add<Brain>(e, {.sightRange = t.getFloat(row, "sight", 9.0f), .home = body.controller.position,
                                .leash = t.getFloat(row, "leash", 14.0f), .rng = 0x9E3779B9u ^ e});
    ctx.scene.registry.add<Attacker>(e, {.damage = t.getFloat(row, "damage", 8.0f), .range = t.getFloat(row, "range", 1.2f),
                                   .cooldown = t.getFloat(row, "cooldown", 1.1f)});
    if (const std::string loot = t.getString(row, "loot", "gem"); loot != "none")
        ctx.scene.registry.add<Loot>(e, {loot, t.getInt(row, "loot_count", 1)});
    ctx.scene.registry.add<Bounty>(e, {t.getInt(row, "xp", 10)});
}

// A merchant's wares: "arrows*10@1 potion@2 weapon:dagger" (item, *count, @price in gems).
std::vector<Shop::Offer> parseOffers(const std::string& text) {
    std::vector<Shop::Offer> offers;
    std::istringstream in(text);
    for (std::string word; in >> word;) {
        Shop::Offer o;
        if (const auto at = word.find('@'); at != std::string::npos) {
            o.price = std::atoi(word.c_str() + at + 1);
            word.resize(at);
        }
        if (const auto star = word.find('*'); star != std::string::npos) {
            o.count = std::atoi(word.c_str() + star + 1);
            word.resize(star);
        }
        o.item = word;
        offers.push_back(std::move(o));
    }
    return offers;
}

// A person (a row of npcs.csv): a breathing sprite you can talk to (quests name them by id) or
// trade with (a shop), maybe a solid body and a lantern.
void addNpc(GameContext& ctx, Entity e, std::string_view id) {
    const dangine::DataTable& t = *gameTable("npcs");
    const int row = dataRow("npcs", id);
    const std::string name = t.getString(row, "name", id);
    addSpriteFromRow(ctx, e, t, row, t.getString(row, "sprite", std::format("assets/textures/{}.png", id)));
    if (t.has(row, "light")) {
        ctx.scene.registry.add<dangine::LightSource>(e, {.color = parseVec3(t.getString(row, "light"), dangine::LightSource{}.color),
                                          .radius = t.getFloat(row, "light_radius", 5.0f),
                                          .height = t.getFloat(row, "light_height", 1.2f)});
    }
    const std::string action = t.getString(row, "action", "talk");
    const float radius = t.getFloat(row, "use_radius", 2.6f);
    if (action == "shop") {
        ctx.scene.registry.add<dangine::Interactable>(e, {t.getString(row, "prompt", "Trade with " + name), "shop", radius});
        ctx.scene.registry.add<Shop>(e, {t.getString(row, "greeting"), parseOffers(t.getString(row, "shop"))});
    } else {
        ctx.scene.registry.add<Npc>(e, {std::string(id), name});
        ctx.scene.registry.add<dangine::Interactable>(e, {t.getString(row, "prompt", "Talk to " + name), "talk", radius});
    }
    if (const float w = t.getFloat(row, "solid_width", 0.0f); w > 0.0f)
        addSolid(ctx, e, boxAround(ctx.scene.registry.get<dangine::Transform>(e)->position, w, t.getFloat(row, "solid_height", 1.8f)));
}

using Recipe = std::function<void(GameContext&, Entity)>;

const std::map<std::string_view, Recipe>& recipes() {
    static const std::map<std::string_view, Recipe> table = [] {
    std::map<std::string_view, Recipe> t = {
        {"torch",
         [](GameContext& ctx, Entity e) {
             ctx.scene.registry.add<dangine::SpriteVisual>(e, {.texture = ctx.assets.torch, .size = {0.8f, 1.6f}, .frames = 4,
                                                .fps = 8.0f, .fullbright = true});
             ctx.scene.registry.add<dangine::LightSource>(e);
         }},
        {"barrel", [](GameContext& ctx, Entity e) { addBbProp(ctx, e, "barrel", 0.45f, 1.1f); }},
        {"player_start", [](GameContext& ctx, Entity e) { ctx.scene.registry.add<dangine::PlayerStart>(e); }}, // the spawn point object
        {"door", [](GameContext& ctx, Entity e) { addBbModel(ctx, e, "crate"); setupDoor(ctx, e); }}, // doors.h
        {"gem", [](GameContext& ctx, Entity e) { addBbPickup(ctx, e, "gem", "gem"); }},
        {"chest",
         [](GameContext& ctx, Entity e) {
             ctx.scene.registry.add<dangine::ModelVisual>(e, {&ctx.assets.chest});
             addSolid(ctx, e, placedBounds(ctx.assets.chest.obj, *ctx.scene.registry.get<dangine::Transform>(e)));
             ctx.scene.registry.add<Chest>(e, {defaultChestLoot()}); // a level's "loot" param replaces it (setupChest)
             ctx.scene.registry.add<dangine::Interactable>(e, {"Open the chest", "open_chest", 1.8f});
         }},
        {"tree", [](GameContext& ctx, Entity e) { addBbProp(ctx, e, "tree", 0.3f, 3.0f); }},
        {"rock", [](GameContext& ctx, Entity e) { addBbProp(ctx, e, "rock", 0.6f, 1.0f); }},
        {"crypt",
         [](GameContext& ctx, Entity e) {
             // A Blockbench model: every cube taller than a step is a collider; the doorway is a
             // portal down to the dungeon; torches flank the door; arrivals from below appear outside.
             const dangine::Transform t = *ctx.scene.registry.get<dangine::Transform>(e);
             ctx.scene.registry.add<dangine::ModelVisual>(e, {&ctx.assets.crypt});
             addModelColliders(ctx, e, ctx.assets.crypt);
             const glm::vec3 a = local(t, {-0.9f, 0.0f, 0.6f}), b = local(t, {0.9f, 2.8f, 2.6f});
             ctx.scene.registry.add<dangine::Portal>(e, {"test_room", "start", {glm::min(a, b), glm::max(a, b)},
                                          "You descend the crypt stairs into the dark...",
                                          local(t, {0.0f, 0.0f, 5.2f})});
             ctx.scene.world.spawns["_door"] = {local(t, {0.0f, 0.0f, 5.2f}), t.yawDeg + 180.0f}; // named by applyEntityParams
             for (float side : {-1.7f, 1.7f}) spawnPrefab(ctx, "torch", local(t, {side, 0.0f, 4.0f}));
         }},
        {"exit",
         [](GameContext& ctx, Entity e) {
             // Stairs back up to daylight (dungeon side of the crypt).
             const glm::vec3 p = ctx.scene.registry.get<dangine::Transform>(e)->position;
             ctx.scene.registry.add<dangine::SpriteVisual>(e, {.texture = ctx.assets.stairsUp, .size = {1.8f, 2.2f}, .fullbright = true});
             ctx.scene.registry.add<dangine::Portal>(e, {"overworld", "crypt_door", boxAround(p, 0.55f, 2.0f),
                                          "You climb the stairs back into daylight."});
         }},
        {"exit_door",
         [](GameContext& ctx, Entity e) {
             // The way out set into a dungeon wall: the entity stands on the recess tile (carved out
             // of the wall), the room toward +z. Walking into the recess teleports like "exit";
             // a shut door leaf stands at its back unless the level says "door": false.
             const dangine::Transform t = *ctx.scene.registry.get<dangine::Transform>(e);
             addBbPiece(ctx, e, "exit_door");
             const glm::vec3 a = local(t, {-0.8f, 0.0f, -0.95f}), b = local(t, {0.8f, 2.5f, 0.4f});
             ctx.scene.registry.add<dangine::Portal>(e, {"overworld", "crypt_door", {glm::min(a, b), glm::max(a, b)},
                                          "You climb the stairs back into daylight.", local(t, {0.0f, 0.0f, 1.8f})});
             const Entity leaf = ctx.scene.registry.create();
             ctx.scene.registry.add<dangine::Name>(leaf, {"exit_door_leaf"});
             ctx.scene.registry.add<dangine::Transform>(leaf, t);
             addBbModel(ctx, leaf, "exit_door_leaf");
             ctx.scene.registry.add<DoorLeaf>(e, {leaf});
         }},
        {"house",
         [](GameContext& ctx, Entity e) {
             ctx.scene.registry.add<dangine::ModelVisual>(e, {&ctx.assets.house});
             addModelColliders(ctx, e, ctx.assets.house);
         }},
        {"well",
         [](GameContext& ctx, Entity e) {
             ctx.scene.registry.add<dangine::ModelVisual>(e, {&ctx.assets.well});
             addModelColliders(ctx, e, ctx.assets.well);
             ctx.scene.registry.add<dangine::Interactable>(e, {"Drink from the well", "heal", 2.4f});
         }},
        {"stall",
         [](GameContext& ctx, Entity e) {
             // The counter faces +Z; its merchant stands behind it.
             const dangine::Transform t = *ctx.scene.registry.get<dangine::Transform>(e);
             ctx.scene.registry.add<dangine::ModelVisual>(e, {&ctx.assets.stall});
             addModelColliders(ctx, e, ctx.assets.stall);
             spawnPrefab(ctx, "merchant", local(t, {0.0f, 0.0f, -0.25f}), t.yawDeg);
         }},
        {"quiver", [](GameContext& ctx, Entity e) { addBbPickup(ctx, e, "quiver", "arrows", 10); }},
        {"potion", [](GameContext& ctx, Entity e) { addBbPickup(ctx, e, "potion", "potion"); }},
        {"shells", [](GameContext& ctx, Entity e) { addBbPickup(ctx, e, "shells", "shells", 8); }},
        {"spikes", [](GameContext& ctx, Entity e) { addBbPickup(ctx, e, "spikes", "spikes", 30); }},
        {"rockets", [](GameContext& ctx, Entity e) { addBbPickup(ctx, e, "rockets", "rockets", 4); }},
        {"dead_tree", [](GameContext& ctx, Entity e) { addBbProp(ctx, e, "dead_tree", 0.25f, 3.0f); }},
        {"reeds", [](GameContext& ctx, Entity e) { addBbProp(ctx, e, "reeds", 0.0f, 0.0f); }},
        {"grave", [](GameContext& ctx, Entity e) { addBbProp(ctx, e, "grave", 0.45f, 1.2f); }},
        {"pillar", [](GameContext& ctx, Entity e) { addBbProp(ctx, e, "pillar", 0.45f, 2.5f); }},
        {"lamppost",
         [](GameContext& ctx, Entity e) {
             addBbPiece(ctx, e, "lamppost");
             ctx.scene.registry.add<dangine::LightSource>(e, {.color = {1.3f, 0.95f, 0.55f}, .radius = 7.0f, .height = 2.1f});
         }},
        {"rig", // an animated Blockbench model; params "model" and "clip" (applyRigParams)
         [](GameContext& ctx, Entity e) {
             if (setRig(ctx.scene, e, kDefaultRig)) playClip(ctx.scene, e, "idle", {.fade = 0.0f});
         }},
        {"campfire",
         [](GameContext& ctx, Entity e) {
             addBbPiece(ctx, e, "campfire");
             ctx.scene.registry.add<dangine::LightSource>(e, {.color = {1.6f, 0.8f, 0.35f}, .radius = 7.5f, .height = 0.6f});
         }},
    };
    for (std::string_view name : kBbPieces) t[name] = [name](GameContext& ctx, Entity e) { addBbPiece(ctx, e, name); };
    // One pickup per weapon (its id is the prefab name), straight from the weapons table.
    for (const WeaponDef& w : weaponDefs()) {
        if (w.model.empty()) continue;
        const std::string_view id = stableName(w.id);
        t[id] = [id](GameContext& ctx, Entity e) {
            const WeaponDef* def = findWeapon(id);
            addBbPickup(ctx, e, def && !def->model.empty() ? def->model : id, "weapon:" + std::string(id));
            // With every slot full, walking over it does nothing: E swaps it for the weapon in hand.
            ctx.scene.registry.add<dangine::Interactable>(e, {"Take the " + (def ? def->name : std::string(id)), "take", 1.8f});
        };
    }
    // One prefab per row of enemies.csv and npcs.csv: their values are read at spawn.
    for (const char* table : {"enemies", "npcs"}) {
        const dangine::DataTable& d = *gameTable(table);
        const bool monster = std::string_view(table) == "enemies";
        for (int r = 0; r < d.rowCount(); ++r) {
            const std::string_view id = stableName(d.id(r));
            if (id.empty() || t.contains(id)) continue;
            t[id] = monster ? Recipe([id](GameContext& ctx, Entity e) { addMonster(ctx, e, id); })
                            : Recipe([id](GameContext& ctx, Entity e) { addNpc(ctx, e, id); });
        }
    }
    return t;
    }();
    return table;
}

} // namespace

void addModelCollidersTo(GameContext& ctx, dangine::Entity e, const dangine::ModelAsset& model) { addModelColliders(ctx, e, model); }

std::string blockbenchModelPath(std::string_view prefab) { return std::format("assets/models/bb/{}.obj", prefab); }

const std::vector<std::string_view>& blockbenchPrefabs() {
    static const std::vector<std::string_view> names = [] {
        std::vector<std::string_view> n = {"barrel", "gem",   "tree",  "rock",     "quiver",  "potion",
                                           "chest",  "dead_tree", "reeds", "grave", "pillar", "lamppost", "campfire",
                                           "shells", "spikes", "rockets", "exit_door"};
        n.insert(n.end(), std::begin(kBbPieces), std::end(kBbPieces));
        for (const WeaponDef& w : weaponDefs()) {
            if (!w.model.empty()) n.push_back(stableName(w.id));
        }
        return n;
    }();
    return names;
}

const std::vector<std::string_view>& prefabNames() {
    static const std::vector<std::string_view> names = [] {
        std::vector<std::string_view> n;
        for (const auto& [name, recipe] : recipes()) n.push_back(name);
        return n;
    }();
    return names;
}

PrefabGroup prefabGroup(std::string_view kind) {
    if (gameTable("enemies")->findRow(kind) >= 0) return PrefabGroup::Enemies;
    if (gameTable("npcs")->findRow(kind) >= 0) return PrefabGroup::Npcs;
    static const std::set<std::string_view> kPickups = {"gem", "quiver", "potion", "shells", "spikes", "rockets"}; // the addBbPickup recipes above
    if (kPickups.contains(kind) || findWeapon(kind)) return PrefabGroup::Items;
    return PrefabGroup::Level;
}

dangine::Entity spawnPrefab(GameContext& ctx, std::string_view kind, const glm::vec3& position, float yawDeg) {
    const auto it = recipes().find(kind);
    // A row added to enemies.csv / npcs.csv since start is a prefab too.
    const bool enemyRow = it == recipes().end() && gameTable("enemies")->findRow(kind) >= 0;
    const bool npcRow = it == recipes().end() && !enemyRow && gameTable("npcs")->findRow(kind) >= 0;
    if (it == recipes().end() && !enemyRow && !npcRow) return dangine::kNoEntity;
    const Entity e = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Name>(e, {std::string(kind)});
    ctx.scene.registry.add<dangine::Transform>(e, {position, yawDeg});
    if (enemyRow) addMonster(ctx, e, kind);
    else if (npcRow) addNpc(ctx, e, kind);
    else it->second(ctx, e);
    return e;
}

GameContext::GameContext() {
    scene.prefabs.names = []() -> const std::vector<std::string_view>& { return prefabNames(); };
    scene.prefabs.spawn = [this](std::string_view kind, const glm::vec3& position, float yawDeg) {
        return spawnPrefab(*this, kind, position, yawDeg);
    };
}
