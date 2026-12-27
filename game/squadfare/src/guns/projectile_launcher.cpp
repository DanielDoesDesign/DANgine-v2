// The projectile guns (MachineGun.gd, GrenadeLauncher.gd, DiscLauncher.gd, PlasmaBallLauncher.gd,
// MortarGun.gd): each launches its projectile (projectiles.csv) at its own muzzle velocity.
#include "guns/fire_modes.h"
#include "guns/gun.h"

#include <dangine/combat/projectile.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void registerProjectileLauncher() {
    registerFireMode("projectile", [](Shot& s) {
        const cb::ProjectileSpec* spec = cb::findProjectile(s.gun.projectile);
        if (!spec) return false;
        const float speed = s.gun.speed > 0.0f ? s.gun.speed : spec->speed;
        return cb::fire(s.scene, *spec, s.muzzle, s.dir * speed, s.shooter, s.team) != kNoEntity;
    });
}

} // namespace squadfare
