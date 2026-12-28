// The repair gun (gameplay/guns/RepairGun/RepairGun.gd): held, it heals the building nearest the aim
// (within `latch` of it and `reach` of the shooter) by `heal` every `interval`, up to its full health.
// With nothing to heal it does not fire.
#include "buildings/building.h"
#include "guns/fire_modes.h"
#include "guns/gun.h"
#include "guns/tracer.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/scene.h>

#include <algorithm>
#include <limits>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

EntityId repairTarget(Scene& scene, const glm::vec3& shooterAt, const glm::vec3& aim, const GunSpec& gun) {
    EntityId best = kNoEntity;
    float bestDistance = std::numeric_limits<float>::max();
    scene.registry.each<Building, cb::Health, Transform>([&](EntityId e, Building&, cb::Health& h, Transform& t) {
        if (h.value <= 0 || h.value >= h.max) return;
        const glm::vec3 toAim = t.position - aim, toMe = t.position - shooterAt;
        const float d = glm::length(glm::vec2(toAim.x, toAim.z));
        if (d > gun.latch || glm::length(glm::vec2(toMe.x, toMe.z)) > gun.reach || d >= bestDistance) return;
        best = e, bestDistance = d;
    });
    return best;
}

void registerRepairGun() {
    registerFireMode("repair", [](Shot& s) {
        Registry& reg = s.scene.registry;
        const Transform* me = reg.get<Transform>(s.shooter);
        if (!me) return false;
        const EntityId best = repairTarget(s.scene, me->position, s.aim, s.gun);
        if (best == kNoEntity) return false;
        cb::Health& h = *reg.get<cb::Health>(best);
        h.value = std::min(h.max, h.value + s.gun.heal);
        tracer(s.particles, s.muzzle, reg.get<Transform>(best)->position + glm::vec3(0.0f, 0.5f, 0.0f), {0.3f, 1.0f, 0.4f, 1.0f}, 0.25f, 0.04f);
        return true;
    });
}

} // namespace squadfare
