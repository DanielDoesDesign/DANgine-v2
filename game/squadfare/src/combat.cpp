#include "combat.h"

#include <dangine/combat/combat.h>
#include <dangine/console.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/data_table.h>
#include <dangine/devtools.h>
#include <dangine/log.h>
#include <dangine/loot/pickup.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/player.h>
#include <dangine/sprites8/sprites8.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;
namespace lt = dangine::loot;
namespace pt = dangine::particles;

namespace {
constexpr int kPlayerTeam = 1, kEnemyTeam = 2;
constexpr float kMuzzleHeight = 0.2f; // projectiles fly at the agents' middle (hurtbox height 0.4)
constexpr float kNumberRise = 0.6f, kNumberTime = 0.75f; // floating numbers: metres up, seconds (ease-out quart)

// The floor under a point: a ray down the collision world from just above it (y itself when none).
float groundBelow(const Scene& scene, const glm::vec3& at) {
    RayHit hit;
    if (scene.world.collision.raycast(at + glm::vec3(0.0f, 0.5f, 0.0f), {0.0f, -1.0f, 0.0f}, 50.0f, hit)) return hit.point.y;
    return at.y;
}

bool number(const std::string& text, float& out) {
    try {
        std::size_t used = 0;
        out = std::stof(text, &used);
        return used == text.size();
    } catch (const std::exception&) {
        return false;
    }
}

// The weapons table: a projectile per row, and its explosion when the row names one.
void loadWeapons(const std::string& path) {
    DataTable t;
    std::string error;
    if (!t.load(path, error)) return void(log::warn("squadfare: {}", error));
    for (int row = 0; row < t.rowCount(); ++row) {
        cb::ProjectileSpec p;
        p.name = t.id(row);
        p.speed = t.getFloat(row, "speed", p.speed);
        p.lifetime = t.getFloat(row, "lifetime", p.lifetime);
        p.radius = t.getFloat(row, "radius", p.radius);
        p.gravity = t.getFloat(row, "gravity", p.gravity);
        p.bounce = t.getFloat(row, "bounce", p.bounce);
        p.damage = t.getInt(row, "damage", p.damage);
        p.knockback = t.getFloat(row, "knockback", p.knockback);
        p.damp = t.getFloat(row, "damp", p.damp);
        p.hitType = t.getString(row, "hit_type");
        p.onHit = cb::parseOnContact(t.getString(row, "on_hit"), p.onHit);
        p.onWorld = cb::parseOnContact(t.getString(row, "on_world"), p.onWorld);
        p.onExpire = cb::parseOnContact(t.getString(row, "on_expire"), p.onExpire);
        p.explosion = t.getString(row, "explosion");
        cb::defineProjectile(p);
        if (p.explosion.empty()) continue;
        cb::ExplosionSpec x;
        x.name = p.explosion;
        x.radius = t.getFloat(row, "ex_radius", x.radius);
        x.expandTime = t.getFloat(row, "ex_expand", x.expandTime);
        x.maxDamage = t.getFloat(row, "ex_damage", x.maxDamage);
        x.knockback = t.getFloat(row, "ex_knockback", x.knockback);
        x.damagePower = t.getFloat(row, "ex_damage_power", x.damagePower);
        x.knockbackPower = t.getFloat(row, "ex_knockback_power", x.knockbackPower);
        x.horizontalMult = t.getFloat(row, "ex_horizontal", x.horizontalMult);
        x.verticalMult = t.getFloat(row, "ex_vertical", x.verticalMult);
        x.upwardBias = t.getFloat(row, "ex_upward", x.upwardBias);
        x.damp = t.getFloat(row, "ex_damp", x.damp);
        cb::defineExplosion(x);
    }
}

void loadLoot(const std::string& path) {
    DataTable t;
    std::string error;
    std::vector<lt::LootTable> tables;
    if (!t.load(path, error) || !lt::loadLootTables(t, tables, error)) return void(log::warn("squadfare: {}", error));
    for (const lt::LootTable& table : tables) lt::defineLootTable(table);
}
} // namespace

TextureHandle Combat::dot(Renderer& r, const glm::vec3& rgb) {
    const int key = static_cast<int>(rgb.r * 255.0f) << 16 | static_cast<int>(rgb.g * 255.0f) << 8 | static_cast<int>(rgb.b * 255.0f);
    if (auto it = dots_.find(key); it != dots_.end()) return it->second;
    std::uint8_t px[8 * 8 * 4];
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const float dx = x - 3.5f, dy = y - 3.5f, d = std::sqrt(dx * dx + dy * dy);
            const float shade = d > 2.6f ? 0.45f : (dx + dy < -2.0f ? 1.4f : 1.0f); // dark rim, a highlight
            std::uint8_t* p = px + (y * 8 + x) * 4;
            for (int c = 0; c < 3; ++c) p[c] = static_cast<std::uint8_t>(std::clamp(rgb[c] * shade, 0.0f, 1.0f) * 255.0f);
            p[3] = d <= 3.6f ? 255 : 0;
        }
    }
    return dots_[key] = r.createTexture(8, 8, px);
}

void Combat::init(Scene& scene) {
    scene_ = &scene;
    cb::registerCombat(scene);
    lt::registerLoot(scene, 1);
    pt::registerParticles(particles_);
    loadWeapons("assets/data/weapons.csv");
    loadLoot("assets/data/loot.csv");
    colours_ = {{"disc", {0.55f, 0.75f, 1.0f}}, {"grenade", {0.35f, 0.55f, 0.25f}}, {"bullet", {1.0f, 0.9f, 0.4f}},
                {"coin", {1.0f, 0.82f, 0.2f}}, {"bullets", {0.8f, 0.8f, 0.85f}}};

    particles_.define({.name = "hit", .count = 10, .speedMin = 1.0f, .speedMax = 2.5f, .lifeMin = 0.2f, .lifeMax = 0.4f,
                       .sizeStart = 0.06f, .sizeEnd = 0.02f, .colorStart = {1.0f, 1.0f, 0.85f, 1.0f}, .colorEnd = {1.0f, 0.55f, 0.2f, 1.0f},
                       .gravity = 6.0f, .drag = 2.0f});
    particles_.define({.name = "explosion", .count = 40, .speedMin = 1.5f, .speedMax = 4.0f, .lifeMin = 0.3f, .lifeMax = 0.7f,
                       .sizeStart = 0.14f, .sizeEnd = 0.03f, .colorStart = {1.0f, 0.85f, 0.4f, 1.0f}, .colorEnd = {0.5f, 0.12f, 0.05f, 1.0f},
                       .gravity = 2.0f, .drag = 2.5f});
    particles_.define({.name = "impact", .count = 6, .speedMin = 0.5f, .speedMax = 1.5f, .lifeMin = 0.15f, .lifeMax = 0.3f,
                       .sizeStart = 0.05f, .sizeEnd = 0.02f, .colorStart = {0.8f, 0.8f, 0.75f, 1.0f}, .colorEnd = {0.5f, 0.5f, 0.5f, 1.0f},
                       .gravity = 4.0f, .drag = 3.0f, .spread = 70.0f});
    particles_.define({.name = "pickup", .count = 8, .speedMin = 0.4f, .speedMax = 1.0f, .lifeMin = 0.25f, .lifeMax = 0.45f,
                       .sizeStart = 0.05f, .sizeEnd = 0.02f, .colorStart = {1.0f, 0.95f, 0.5f, 1.0f}, .colorEnd = {1.0f, 0.7f, 0.1f, 1.0f},
                       .gravity = -1.0f, .drag = 2.0f});

    // What the events mean in Squadfare.
    cb::onHit([this](Scene& s, const cb::Hit& h) {
        flash(s, h.target); // the source's HitFlash: 0.15 s white
        // Knockback through the movement controller (the force / mass, decaying by the weapon's damp):
        // the player's body, or any other mover's Body.
        if (glm::dot(h.knockback, h.knockback) > 0.0f) {
            if (h.target == s.playerEntity && s.player) {
                PlayerBody& b = s.player->playerBody();
                b.controller().applyKnockback(h.knockback, h.damp, b.settings());
            } else if (Body* body = s.registry.get<Body>(h.target)) {
                body->controller.applyKnockback(h.knockback, h.damp, body->settings);
            }
        }
        const Transform* t = s.registry.get<Transform>(h.target);
        const cb::Hurtbox* hb = s.registry.get<cb::Hurtbox>(h.target);
        if (!t || !hb) return;
        particles_.burst("hit", cb::hurtboxCentre(*t, *hb), t->position.y);
        if (h.dealt > 0) numbers_.push_back({t->position + glm::vec3(0.0f, hb->height + 0.3f, 0.0f), h.dealt, 0.0f});
    });
    cb::onDeath([](Scene& s, const cb::Hit& h) {
        if (h.target == s.playerEntity) return void(log::info("squadfare: the player is down (no death flow yet)"));
        const Transform* t = s.registry.get<Transform>(h.target);
        if (!t) return;
        const glm::vec3 at = t->position;
        if (const LootDrop* d = s.registry.get<LootDrop>(h.target)) lt::dropLoot(s, d->table, at + glm::vec3(0.0f, 0.2f, 0.0f));
        s.registry.destroy(h.target);
    });
    cb::onExplode([this](Scene& s, const cb::ExplosionSpec&, const glm::vec3& at) {
        particles_.burst("explosion", at, groundBelow(s, at));
    });
    cb::onImpact([this](Scene&, const cb::ProjectileSpec&, const glm::vec3& at, const glm::vec3& normal) {
        pt::BurstSpec spec = *particles_.find("impact");
        spec.direction = normal;
        particles_.burst(spec, at + normal * 0.02f);
    });
    lt::onCollected([this](Scene& s, EntityId collector, const std::string& item, int count) {
        if (collector != s.playerEntity) return;
        items_[item] += count;
        if (const Transform* t = s.registry.get<Transform>(collector)) particles_.burst("pickup", t->position + glm::vec3(0.0f, 0.3f, 0.0f));
    });

    Scene* sc = &scene;
    watch("sf_player_hp", [sc] { const cb::Health* h = sc->registry.get<cb::Health>(sc->playerEntity); return h ? h->value : -1.0; },
          "the player's health (-1: none yet)");
    watch("sf_targets", [this] {
        return static_cast<double>(std::count_if(targets_.begin(), targets_.end(), [this](EntityId e) { return scene_->registry.has<cb::Health>(e); }));
    }, "training targets alive (sf_target)");
    const auto targetHp = [this](std::size_t i) { // a destroyed (killed) target reads 0; never spawned, -1
        if (i >= targets_.size()) return -1.0;
        const cb::Health* h = scene_->registry.get<cb::Health>(targets_[i]);
        return h ? static_cast<double>(h->value) : 0.0;
    };
    watch("sf_target_hp", [this, targetHp] { return targets_.empty() ? -1.0 : targetHp(targets_.size() - 1); }, "the last spawned target's health (0 once killed)");
    for (std::size_t i = 0; i < 4; ++i)
        watch(std::format("sf_target_hp_{}", i + 1), [targetHp, i] { return targetHp(i); }, "a target's health, by spawn order (0 killed, -1 none)");
    watch("sf_coins", [this] { auto it = items_.find("coin"); return it == items_.end() ? 0.0 : it->second; }, "coins the player has picked up");
    watch("sf_numbers", [this] { return static_cast<double>(numbers_.size()); }, "floating damage numbers showing");

    Console& con = console();
    con.addCommand("sf_target", "sf_target <x> <z> [health=100] [team=2] [loot=basic_enemy]: a training target on the floor (loot '-' for none)",
                   [this, sc](const Console::Args& a, std::string& out) {
                       float x = 0.0f, z = 0.0f, hp = 100.0f, team = kEnemyTeam;
                       if (a.size() < 3 || !number(a[1], x) || !number(a[2], z) || (a.size() > 3 && !number(a[3], hp)) || (a.size() > 4 && !number(a[4], team)))
                           return void(out += "usage: sf_target <x> <z> [health] [team] [loot]\n");
                       const EntityId e = spawnTarget(*sc, x, z, static_cast<int>(hp), static_cast<int>(team), a.size() > 5 ? a[5] : "basic_enemy");
                       out += std::format("entity {}\n", e);
                   });
    con.addCommand("sf_fire", "sf_fire [weapon] [x z]: fire a weapon (disc, grenade, bullet) from the player, towards (x, z) or along the view",
                   [this, sc](const Console::Args& a, std::string& out) {
                       const std::string weapon = a.size() > 1 ? a[1] : weapon_;
                       glm::vec3 target(0.0f);
                       const bool aimed = a.size() > 3 && number(a[2], target.x) && number(a[3], target.z);
                       const EntityId e = fireFromPlayer(*sc, weapon, aimed ? &target : nullptr);
                       out += e ? std::format("entity {}\n", e) : std::format("can't fire '{}' (cb_list)\n", weapon);
                   });
    con.addCommand("sf_weapon", "sf_weapon [name]: the weapon the left mouse button fires (disc, grenade, bullet)",
                   [this](const Console::Args& a, std::string& out) {
                       if (a.size() > 1) {
                           if (!cb::findProjectile(a[1])) return void(out += std::format("no weapon '{}' (cb_list)\n", a[1]));
                           weapon_ = a[1];
                       }
                       out += weapon_ + "\n";
                   });
}

EntityId Combat::spawnTarget(Scene& scene, float x, float z, int health, int team, const std::string& loot) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    const Transform* player = reg.get<Transform>(scene.playerEntity); // the floor at the player's level (not a roof above)
    const float y = player ? player->position.y : 0.0f;
    const glm::vec3 feet(x, groundBelow(scene, {x, y + 0.5f, z}), z);
    reg.add<Name>(e, {"target"});
    reg.add<Transform>(e, {.position = feet});
    reg.add<cb::Health>(e, {.value = health, .max = health});
    reg.add<cb::Hurtbox>(e, {}); // the source's agents: radius 0.1, height 0.4
    reg.add<cb::Team>(e, {.id = team});
    if (!loot.empty() && loot != "-") reg.add<LootDrop>(e, {loot});
    if (scene.renderer) {
        if (const sprites8::Sheet* sheet = sprites8::loadFirstSheet(
                *scene.renderer, {"assets_dev/sprites/male_adventurer.json", "assets/sprites/test/placeholder.json"})) {
            reg.add<sprites8::Sprite8>(e, {.sheet = sheet, .facingYaw = 3.14159265f});
            reg.add<SpriteVisual>(e, {.facing = SpriteFacing::Camera, .depthOffset = 0.3f});
        }
        reg.add<Tint>(e, {{1.0f, 0.55f, 0.55f}}); // an enemy's red cast
        reg.add<BlobShadow>(e, {.radius = 0.12f});
    }
    targets_.push_back(e);
    return e;
}

EntityId Combat::fireFromPlayer(Scene& scene, const std::string& weapon, const glm::vec3* target) {
    const Transform* t = scene.registry.get<Transform>(scene.playerEntity);
    if (!t || !cb::findProjectile(weapon)) return kNoEntity;
    glm::vec3 dir;
    if (target) {
        dir = glm::vec3(target->x - t->position.x, 0.0f, target->z - t->position.z);
    } else if (scene.player) { // along the way the player faces, level
        const float yaw = scene.player->camera().yaw;
        dir = glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw));
    } else {
        return kNoEntity;
    }
    if (glm::length(dir) < 1e-4f) return kNoEntity;
    dir = glm::normalize(dir);
    const cb::Team* team = scene.registry.get<cb::Team>(scene.playerEntity);
    const glm::vec3 muzzle = t->position + glm::vec3(0.0f, kMuzzleHeight, 0.0f) + dir * 0.3f;
    return cb::fire(scene, weapon, muzzle, dir, scene.playerEntity, team ? team->id : cb::kNoTeam);
}

void Combat::update(Scene& scene, float dt, const glm::vec3* aim) {
    Registry& reg = scene.registry;
    const EntityId player = scene.playerEntity;
    if (reg.has<Transform>(player) && !reg.has<cb::Health>(player)) { // a new player entity (a level load)
        targets_.clear(); // they went with the old level
        numbers_.clear();
        particles_.clear();
        reg.add<cb::Health>(player, {});
        reg.add<cb::Hurtbox>(player, {});
        reg.add<cb::Team>(player, {.id = kPlayerTeam});
        reg.add<lt::Collector>(player, {}); // the source's pickup bubble: 1.2 m
    }
    if (input().pressed(Key::MouseLeft)) fireFromPlayer(scene, weapon_, aim); // at the cursor's ground point

    cb::combatSystem(scene, dt);
    lt::lootSystem(scene, dt);
    particles_.update(dt);
    for (Number& n : numbers_) n.age += dt;
    std::erase_if(numbers_, [](const Number& n) { return n.age >= kNumberTime; });

    if (!scene.renderer) return;
    Renderer& r = *scene.renderer;
    const auto colour = [this](const std::string& what) {
        auto it = colours_.find(what);
        return it == colours_.end() ? glm::vec3(1.0f) : it->second;
    };
    std::vector<std::pair<EntityId, glm::vec3>> dress; // added after the loops (a new store would move under them)
    reg.each<cb::Projectile>([&](EntityId e, cb::Projectile& p) {
        if (!reg.has<SpriteVisual>(e)) dress.emplace_back(e, colour(p.spec.name));
    });
    reg.each<lt::Pickup>([&](EntityId e, lt::Pickup& p) {
        if (!reg.has<SpriteVisual>(e)) dress.emplace_back(e, colour(p.item));
    });
    for (const auto& [e, rgb] : dress) {
        reg.add<SpriteVisual>(e, {.texture = dot(r, rgb), .size = glm::vec2(0.14f), .lift = -0.07f, .minLight = 0.6f,
                                  .facing = SpriteFacing::Camera, .depthOffset = 0.1f});
        reg.add<BlobShadow>(e, {.radius = 0.05f});
    }
}

void Combat::draw(Renderer& r, float alpha) { particles_.draw(r, alpha); }

void Combat::drawNumbers(pixelcam::PixelCamera& camera, Renderer& r) const {
    for (const Number& n : numbers_) {
        const float k = std::clamp(n.age / kNumberTime, 0.0f, 1.0f);
        const float rise = 1.0f - std::pow(1.0f - k, 4.0f); // ease-out quart, as the source's tween
        glm::vec2 p;
        if (!camera.toScreen(n.at + glm::vec3(0.0f, kNumberRise * rise, 0.0f), p)) continue;
        const std::string text = std::to_string(n.value);
        const float x = p.x - textWidth(text) * 0.5f;
        r.drawText(x + 1.0f, p.y + 1.0f, text, {0.0f, 0.0f, 0.0f, 1.0f});
        r.drawText(x, p.y, text, {1.0f, 0.35f, 0.3f, 1.0f});
    }
}

} // namespace squadfare
