#include "guns/explosions/explosions.h"

#include "common/ground.h"

#include <dangine/combat/explosion.h>
#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/log.h>
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void trackExplosions() {
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("explosions", [](const DataTable& t) {
            for (const cb::ExplosionSpec& x : readRows<cb::ExplosionSpec>(t)) cb::defineExplosion(x);
        });
        return true;
    }();
    (void)tracked;
}

void registerExplosions(particles::ParticleSystem& particles) {
    trackExplosions();
    particles.define({.name = "explosion", .count = 40, .speedMin = 1.5f, .speedMax = 4.0f, .lifeMin = 0.3f, .lifeMax = 0.7f,
                      .sizeStart = 0.14f, .sizeEnd = 0.03f, .colorStart = {1.0f, 0.85f, 0.4f, 1.0f}, .colorEnd = {0.5f, 0.12f, 0.05f, 1.0f},
                      .gravity = 2.0f, .drag = 2.5f});
    cb::onExplode([&particles](Scene& s, const cb::ExplosionSpec&, const glm::vec3& at) {
        particles.burst("explosion", at, groundBelow(s, at));
    });
}

} // namespace squadfare
