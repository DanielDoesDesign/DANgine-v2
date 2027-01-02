// The projectile guns (MachineGun.gd, GrenadeLauncher.gd, DiscLauncher.gd, PlasmaBallLauncher.gd,
// MortarGun.gd): each launches its projectile (assets/prefabs/projectiles) at its own muzzle velocity.
#include "guns/fire_modes.h"
#include "guns/gun.h"

#include <dangine/combat/projectile.h>
#include <dangine/core_systems.h>
#include <dangine/scene.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <cmath>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void registerProjectileLauncher() {
    registerFireMode("projectile", [](Shot& s) {
        const cb::ProjectileSpec* spec = cb::findProjectile(s.gun.projectile);
        if (!spec) return false;
        const float speed = s.gun.speed > 0.0f ? s.gun.speed : spec->speed;
        const EntityId e = cb::fire(s.scene, *spec, s.muzzle, s.dir * speed, s.shooter, s.team);
        if (e == kNoEntity) return false;
        // Its up is the muzzle's: the roll (about its line of flight, kept in flight) that turns the up a
        // Transform with its yaw and pitch has onto the muzzle's.
        if (Transform* t = s.scene.registry.get<Transform>(e)) {
            Transform level = *t;
            level.rollDeg = 0.0f;
            const glm::mat4 m = modelMatrix(level);
            const glm::vec3 forward = glm::normalize(glm::vec3(m[2])), right = glm::vec3(m[0]), up = glm::vec3(m[1]);
            const glm::vec3 want = s.up - forward * glm::dot(s.up, forward);
            if (glm::dot(want, want) > 1e-6f) t->rollDeg = glm::degrees(std::atan2(-glm::dot(want, right), glm::dot(want, up)));
        }
        return true;
    });
}

} // namespace squadfare
