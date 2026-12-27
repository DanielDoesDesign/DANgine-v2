#include "guns/explosions/explosions.h"

#include "common/ground.h"

#include <dangine/combat/explosion.h>
#include <dangine/data_table.h>
#include <dangine/log.h>
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void loadExplosions(const std::string& path) {
    DataTable t;
    std::string error;
    if (!t.load(path, error)) return void(log::warn("squadfare: {}", error));
    for (int row = 0; row < t.rowCount(); ++row) {
        cb::ExplosionSpec x;
        x.name = t.id(row);
        x.radius = t.getFloat(row, "radius", x.radius);
        x.expandTime = t.getFloat(row, "expand", x.expandTime);
        x.maxDamage = t.getFloat(row, "damage", x.maxDamage);
        x.knockback = t.getFloat(row, "knockback", x.knockback);
        x.damagePower = t.getFloat(row, "damage_power", x.damagePower);
        x.knockbackPower = t.getFloat(row, "knockback_power", x.knockbackPower);
        x.horizontalMult = t.getFloat(row, "horizontal", x.horizontalMult);
        x.verticalMult = t.getFloat(row, "vertical", x.verticalMult);
        x.upwardBias = t.getFloat(row, "upward", x.upwardBias);
        x.damp = t.getFloat(row, "damp", x.damp);
        cb::defineExplosion(x);
    }
}

void registerExplosions(particles::ParticleSystem& particles, const std::string& path) {
    loadExplosions(path);
    particles.define({.name = "explosion", .count = 40, .speedMin = 1.5f, .speedMax = 4.0f, .lifeMin = 0.3f, .lifeMax = 0.7f,
                      .sizeStart = 0.14f, .sizeEnd = 0.03f, .colorStart = {1.0f, 0.85f, 0.4f, 1.0f}, .colorEnd = {0.5f, 0.12f, 0.05f, 1.0f},
                      .gravity = 2.0f, .drag = 2.5f});
    cb::onExplode([&particles](Scene& s, const cb::ExplosionSpec&, const glm::vec3& at) {
        particles.burst("explosion", at, groundBelow(s, at));
    });
}

} // namespace squadfare
