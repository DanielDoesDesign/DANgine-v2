// The repair gun (gameplay/guns/RepairGun/RepairGun.gd): held, it heals what is nearest the aim
// (within `latch` of it and `reach` of the shooter) by `heal` every `interval`, up to its full health:
// a damaged building, or a hurt teammate (the user, 2026-12-30: the healer; docs/design/AI.md). With
// neither in reach it heals the one holding it, when hurt; with nothing to heal it does not fire.
#include "buildings/building.h"
#include "guns/fire_modes.h"
#include "guns/gun.h"
#include "guns/tracer.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/scene.h>

#include <algorithm>
#include <limits>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
bool hurtAgent(const Registry& reg, EntityId e) {
    const cb::Health* h = reg.get<cb::Health>(e);
    return h && !h->dead && h->value < h->max && !reg.has<Building>(e);
}
} // namespace

EntityId repairTarget(Scene& scene, EntityId shooter, const glm::vec3& shooterAt, const glm::vec3& aim, const GunSpec& gun) {
    Registry& reg = scene.registry;
    EntityId best = kNoEntity;
    float bestDistance = std::numeric_limits<float>::max();
    const auto consider = [&](EntityId e, const glm::vec3& at) {
        const glm::vec3 toAim = at - aim, toMe = at - shooterAt;
        const float d = glm::length(glm::vec2(toAim.x, toAim.z));
        if (d > gun.latch || glm::length(glm::vec2(toMe.x, toMe.z)) > gun.reach || d >= bestDistance) return;
        best = e, bestDistance = d;
    };
    reg.each<Building, cb::Health, Transform>([&](EntityId e, Building&, cb::Health&, Transform& t) {
        if (repairable(scene, e)) consider(e, t.position); // damaged, or a wreck (repaired to full, it comes back up)
    });
    const cb::Team* mine = reg.get<cb::Team>(shooter);
    if (mine)
        reg.each<cb::Team, Transform>([&](EntityId e, cb::Team& t, Transform& tr) {
            if (e != shooter && t.id == mine->id && hurtAgent(reg, e)) consider(e, tr.position);
        });
    if (best == kNoEntity && hurtAgent(reg, shooter)) best = shooter; // nothing near: it heals itself
    return best;
}

void registerRepairGun() {
    registerFireMode("repair", [](Shot& s) {
        Registry& reg = s.scene.registry;
        const Transform* me = reg.get<Transform>(s.shooter);
        if (!me) return false;
        const EntityId best = repairTarget(s.scene, s.shooter, me->position, s.aim, s.gun);
        if (best == kNoEntity) return false;
        if (reg.has<Building>(best)) {
            repairBuilding(s.scene, best, s.gun.heal);
        } else {
            cb::Health& h = *reg.get<cb::Health>(best);
            h.value = std::min(h.max, h.value + static_cast<int>(s.gun.heal));
        }
        tracer(s.particles, s.muzzle, reg.get<Transform>(best)->position + glm::vec3(0.0f, 0.5f, 0.0f), {0.3f, 1.0f, 0.4f, 1.0f}, 0.25f, 0.04f);
        return true;
    });
}

} // namespace squadfare
