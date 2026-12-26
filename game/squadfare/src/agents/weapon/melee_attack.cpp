#include "agents/weapon/melee_attack.h"

#include "agents/movement/move_actions.h"
#include "buildings/building.h"

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>

#include <glm/geometric.hpp>
#include <algorithm>
#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void meleeAttackSystem(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    std::vector<cb::HitRequest> hits; // applied after the loop: a hit may destroy entities
    const PlayerAction melee = moveActions().melee;
    reg.each<MeleeAttack, Brain>([&](EntityId e, MeleeAttack& w, Brain& b) {
        w.ready = std::max(0.0f, w.ready - dt);
        const Intent* in = reg.get<Intent>(e);
        if (!in || !in->holding(melee) || w.ready > 0.0f || reg.has<Asleep>(e)) return;
        const Transform* self = reg.get<Transform>(e);
        const Transform* target = reg.get<Transform>(b.board.target);
        if (!self || !target) return;
        glm::vec3 away = target->position - self->position;
        away.y = 0.0f;
        if (targetDistance(scene, b.board.target, self->position) > w.reach) return; // a building: to its face
        const float len = glm::length(away);
        away = len > 1e-4f ? away / len : glm::vec3(0.0f, 0.0f, 1.0f);
        const cb::Team* team = reg.get<cb::Team>(e);
        cb::HitRequest hit;
        hit.target = b.board.target;
        hit.source = e;
        hit.sourceTeam = team ? team->id : cb::kNoTeam;
        hit.damage = w.damage;
        hit.knockback = (away * (1.0f - w.knockbackUp) + glm::vec3(0.0f, w.knockbackUp, 0.0f)) * w.knockback;
        hit.from = self->position;
        hit.type = "melee";
        hits.push_back(hit);
        w.ready = w.cooldown;
        ++w.swings;
    });
    for (const cb::HitRequest& h : hits) cb::applyHit(scene, h);
}

} // namespace squadfare
