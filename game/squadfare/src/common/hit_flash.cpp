#include "common/hit_flash.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void registerHitFlash(particles::ParticleSystem& particles) {
    particles.define({.name = "hit", .count = 10, .speedMin = 1.0f, .speedMax = 2.5f, .lifeMin = 0.2f, .lifeMax = 0.4f,
                      .sizeStart = 0.06f, .sizeEnd = 0.02f, .colorStart = {1.0f, 1.0f, 0.85f, 1.0f}, .colorEnd = {1.0f, 0.55f, 0.2f, 1.0f},
                      .gravity = 6.0f, .drag = 2.0f});
    cb::onHit([&particles](Scene& s, const cb::Hit& h) {
        flash(s, h.target); // 0.15 s white
        const Transform* t = s.registry.get<Transform>(h.target);
        const cb::Hurtbox* hb = s.registry.get<cb::Hurtbox>(h.target);
        if (t && hb) particles.burst("hit", cb::hurtboxCentre(*t, *hb), t->position.y);
    });
}

} // namespace squadfare
