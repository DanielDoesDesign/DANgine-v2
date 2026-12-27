#include "guns/projectiles/projectiles.h"

#include "common/dot_sprite.h"

#include <dangine/combat/projectile.h>
#include <dangine/components.h>
#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/log.h>
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void trackProjectiles() {
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("projectiles", [](const DataTable& t) {
            const auto contacts = [](cb::ProjectileSpec& p, const DataTable& t, int row) {
                p.onHit = cb::parseOnContact(t.getString(row, "on_hit"), p.onHit);
                p.onWorld = cb::parseOnContact(t.getString(row, "on_world"), p.onWorld);
                p.onExpire = cb::parseOnContact(t.getString(row, "on_expire"), p.onExpire);
            };
            for (const cb::ProjectileSpec& p : readRows<cb::ProjectileSpec>(t, contacts)) cb::defineProjectile(p);
        });
        return true;
    }();
    (void)tracked;
}

void Projectiles::init(particles::ParticleSystem& particles) {
    trackProjectiles();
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
