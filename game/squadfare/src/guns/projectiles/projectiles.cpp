#include "guns/projectiles/projectiles.h"

#include "common/dot_sprite.h"

#include <dangine/combat/projectile.h>
#include <dangine/components.h>
#include <dangine/data_table.h>
#include <dangine/log.h>
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void loadProjectiles(const std::string& path) {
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
        p.health = t.getFloat(row, "health", p.health);               // grenade.gd grenade_health
        p.impactDamage = t.getFloat(row, "impact_damage", p.impactDamage); // grenade.gd impact_damage_factor
        p.damage = t.getInt(row, "damage", p.damage);
        p.knockback = t.getFloat(row, "knockback", p.knockback);
        p.damp = t.getFloat(row, "damp", p.damp);
        p.hitType = t.getString(row, "hit_type");
        p.onHit = cb::parseOnContact(t.getString(row, "on_hit"), p.onHit);
        p.onWorld = cb::parseOnContact(t.getString(row, "on_world"), p.onWorld);
        p.onExpire = cb::parseOnContact(t.getString(row, "on_expire"), p.onExpire);
        p.explosion = t.getString(row, "explosion"); // explosions.csv
        cb::defineProjectile(p);
    }
}

void Projectiles::init(particles::ParticleSystem& particles, const std::string& path) {
    loadProjectiles(path);
    colours_ = {{"disc", {0.55f, 0.75f, 1.0f}}, {"grenade", {0.35f, 0.55f, 0.25f}}, {"bullet", {1.0f, 0.9f, 0.4f}}};
    particles.define({.name = "impact", .count = 6, .speedMin = 0.5f, .speedMax = 1.5f, .lifeMin = 0.15f, .lifeMax = 0.3f,
                      .sizeStart = 0.05f, .sizeEnd = 0.02f, .colorStart = {0.8f, 0.8f, 0.75f, 1.0f}, .colorEnd = {0.5f, 0.5f, 0.5f, 1.0f},
                      .gravity = 4.0f, .drag = 3.0f, .spread = 70.0f});
    cb::onImpact([&particles](Scene&, const cb::ProjectileSpec&, const glm::vec3& at, const glm::vec3& normal) {
        particles::BurstSpec spec = *particles.find("impact");
        spec.direction = normal;
        particles.burst(spec, at + normal * 0.02f);
    });
}

void Projectiles::dress(Scene& scene) {
    if (!scene.renderer) return;
    Registry& reg = scene.registry;
    std::vector<std::pair<EntityId, glm::vec3>> fresh; // added after the loop (a new store would move under it)
    reg.each<cb::Projectile>([&](EntityId e, cb::Projectile& p) {
        if (reg.has<SpriteVisual>(e)) return;
        const auto it = colours_.find(p.spec.name);
        fresh.emplace_back(e, it == colours_.end() ? glm::vec3(1.0f) : it->second);
    });
    for (const auto& [e, rgb] : fresh) {
        reg.add<SpriteVisual>(e, {.texture = dotSprite(*scene.renderer, rgb), .size = glm::vec2(0.14f), .lift = -0.07f, .minLight = 0.6f,
                                  .facing = SpriteFacing::Camera, .depthOffset = 0.1f});
        reg.add<BlobShadow>(e, {.radius = 0.05f});
    }
}

} // namespace squadfare
