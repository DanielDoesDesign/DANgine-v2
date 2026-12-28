// The shotgun (gameplay/guns/Shotgun/Shotgun.gd): `pellets` rays in a cone of `spread` degrees round
// the aim, each a hitscan out to `range` dealing `damage` and its knockback along the ray.
#include "guns/fire_modes.h"
#include "guns/gun.h"
#include "guns/tracer.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/projectile.h>
#include <dangine/particles/particles.h>
#include <dangine/scene.h>

#include <glm/gtc/constants.hpp>
#include <cmath>
#include <random>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

glm::vec3 coneDirection(const glm::vec3& forward, float degrees, float spin) {
    glm::vec3 perp = glm::cross(forward, glm::vec3(0, 1, 0));
    if (glm::dot(perp, perp) < 1e-6f) perp = glm::vec3(1, 0, 0);
    perp = glm::normalize(perp);
    const glm::vec3 other = glm::cross(perp, forward);
    const float off = glm::radians(degrees);
    const glm::vec3 side = perp * std::cos(spin) + other * std::sin(spin);
    return glm::normalize(forward * std::cos(off) + side * std::sin(off));
}

namespace {
// A direction within `degrees` of `forward`, spun at random round it (Shotgun._spread_direction).
glm::vec3 spreadDirection(const glm::vec3& forward, float degrees, std::mt19937& rng) {
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const float off = degrees * unit(rng), spin = glm::two_pi<float>() * unit(rng);
    return coneDirection(forward, off, spin);
}
} // namespace

void registerShotgun() {
    registerFireMode("shotgun", [](Shot& s) {
        static std::mt19937 rng(0x5307); // the same spread each run: repeatable tests
        for (int i = 0; i < s.gun.pellets; ++i) {
            const glm::vec3 dir = spreadDirection(s.dir, s.gun.spread, rng);
            const cb::ScanHit hit = cb::hitscan(s.scene, s.muzzle, dir, s.gun.range, s.shooter);
            const glm::vec3 end = (hit.entity != kNoEntity || hit.world) ? hit.point : s.muzzle + dir * s.gun.range;
            tracer(s.particles, s.muzzle, end, {1.0f, 0.9f, 0.55f, 1.0f}, 0.08f, 0.04f);
            if (hit.world) s.particles.burst("impact", hit.point);
            if (hit.entity == kNoEntity) continue;
            cb::applyHit(s.scene, {.target = hit.entity, .source = s.shooter, .sourceTeam = s.team, .damage = static_cast<float>(s.gun.damage),
                                   .knockback = dir * s.gun.knockback, .damp = s.gun.damp, .from = s.muzzle, .type = "bullet"});
        }
        return true;
    });
}

} // namespace squadfare
