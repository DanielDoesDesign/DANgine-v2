#include "buildings/turret.h"
#include "buildings/power.h"

#include "buildings/building.h"
#include "buildings/building_parts.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/projectile.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/devtools.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <cmath>
#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr const char* kTurretShot = "turret_bullet";

struct Shot {
    EntityId turret;
    int team;
    glm::vec3 from, dir;
};

// An agent the turret may shoot: alive, not a building, an enemy of `team`, within `range` (flat).
bool shootable(Registry& reg, EntityId e, int team, const glm::vec3& at, float range) {
    const cb::Health* h = reg.get<cb::Health>(e);
    const cb::Team* t = reg.get<cb::Team>(e);
    const Transform* tr = reg.get<Transform>(e);
    if (!h || h->dead || !t || !tr || reg.has<Building>(e) || !cb::isEnemy(t->id, team)) return false;
    const glm::vec2 d(tr->position.x - at.x, tr->position.z - at.z);
    return glm::dot(d, d) <= range * range;
}

int gShots = 0;
} // namespace

void registerTurrets(Scene&) {
    watch("sf_turret_shots", [] { return static_cast<double>(gShots); }, "Squadfare: shots the turrets fired (this session)");
}

void turretSystem(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    std::vector<Shot> shots; // fired after the loop: a projectile is a new entity
    reg.each<TurretGun, Building, Transform, cb::Team, cb::Health>([&](EntityId e, TurretGun& g, Building& b, Transform& t, cb::Team& team,
                                                                     cb::Health& h) {
        g.ready = std::max(0.0f, g.ready - dt);
        if (h.dead || team.id == 0 || !powered(scene, e)) return; // low power: it holds fire (buildings/power.h)
        if (!shootable(reg, g.target, team.id, t.position, g.range)) { // lost it: the nearest other
            g.target = kNoEntity;
            float best = g.range * g.range;
            reg.each<cb::Health, cb::Team, Transform>([&](EntityId o, cb::Health&, cb::Team&, Transform& ot) {
                if (!shootable(reg, o, team.id, t.position, g.range)) return;
                const glm::vec2 d(ot.position.x - t.position.x, ot.position.z - t.position.z);
                if (const float d2 = glm::dot(d, d); d2 <= best) best = d2, g.target = o;
            });
        }
        if (g.target == kNoEntity) return;
        const glm::vec3 pivot = t.position + glm::vec3(0.0f, g.muzzleHeight > 0.0f ? g.muzzleHeight : b.size.y, 0.0f);
        const cb::Hurtbox* hb = reg.get<cb::Hurtbox>(g.target);
        const glm::vec3 aim = reg.get<Transform>(g.target)->position + glm::vec3(0.0f, hb ? hb->height * 0.5f : 0.2f, 0.0f);
        const glm::vec3 dir = aim - pivot;
        if (glm::length(dir) < 1e-3f) return;
        // _physics_process: the Pivot looks at the target (its -Z ahead; yaw 0 faces +Z), about Y.
        if (Transform* head = reg.get<Transform>(buildingPivot(scene, e)))
            head->yawDeg = glm::degrees(std::atan2(dir.x, dir.z)) + 180.0f - t.yawDeg;
        if (g.ready > 0.0f) return;
        const float reach = g.muzzleReach > 0.0f ? g.muzzleReach : b.size.x * 0.5f + 0.1f;
        shots.push_back({e, team.id, pivot + glm::normalize(dir) * reach, glm::normalize(dir)});
        g.ready = g.period;
        ++g.shots;
    });
    for (const Shot& s : shots) gShots += cb::fire(scene, kTurretShot, s.from, s.dir, s.turret, s.team) != kNoEntity;
}

} // namespace squadfare
