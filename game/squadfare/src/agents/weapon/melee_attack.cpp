#include "agents/weapon/melee_attack.h"

#include "agents/movement/move_actions.h"
#include "agents/movement/mover.h"
#include "agents/visual/torso.h"
#include "buildings/building.h"

#include <dangine/agent.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/draw.h>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kHitboxDelay = 0.1f;   // hitbox_delay
constexpr float kOpenFor = 0.3f;       // animation_duration
constexpr float kRadius = 0.305f;      // SphereShape3D_melee
constexpr float kAhead = 0.5f, kUp = 0.3f; // the hitbox's CollisionShape3D at (0, 0.3, -0.5)
constexpr float kEps = 1e-6f;

// The agent's forward (agent.rotation.y): its 8-way sector. The player and the AI agents face their
// aim (concept_player_visual's body), the mobs where they move or stand facing (visual_system).
glm::vec3 forwardOf(const Registry& reg, EntityId e, const glm::vec3& from) {
    glm::vec2 d{0.0f, 1.0f};
    if (const Mover* m = reg.get<Mover>(e)) d = m->facing;
    const Intent* in = reg.get<Intent>(e);
    if (in && in->hasAim && reg.has<PartVisual>(e)) { // concept_player_visual: the body faces the aim
        const glm::vec2 a(in->aim.x - from.x, in->aim.z - from.z);
        if (glm::dot(a, a) > kEps) d = a;
    }
    if (glm::dot(d, d) <= kEps) d = {0.0f, 1.0f};
    const float sector = glm::quarter_pi<float>();
    const float yaw = std::round(std::atan2(d.x, d.y) / sector) * sector;
    return {std::sin(yaw), 0.0f, std::cos(yaw)};
}

glm::vec3 hitboxCentre(const Transform& t, const glm::vec3& forward) {
    return t.position + forward * kAhead + glm::vec3(0.0f, kUp, 0.0f);
}

// What the Melee layer holds (hurtboxes with layer 11): the agents' bodies and the Command; the other
// buildings' hurtboxes (turrets, generator, station) are on layers 9 and 10 only.
bool onMeleeLayer(const Registry& reg, EntityId e) {
    const Building* b = reg.get<Building>(e);
    return !b || b->kind == "command";
}
} // namespace

MeleeAttack playerMelee() {
    return {.damage = 30.0f, .cooldown = 0.3f, .knockback = 10.0f, .knockbackUp = 0.3f, .blend = 0.806f, .agentsOnly = true};
}

void meleeAttackSystem(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    std::vector<cb::HitRequest> hits; // applied after the loops: a hit may destroy entities
    const PlayerAction melee = moveActions().melee;
    reg.each<MeleeAttack, Transform>([&](EntityId e, MeleeAttack& w, Transform& self) {
        w.ready = std::max(0.0f, w.ready - dt);
        if (reg.has<Asleep>(e)) return;
        if (const cb::Health* h = reg.get<cb::Health>(e); h && h->dead) return;
        // try_attack: on melee_pressed, once the cooldown is over.
        const Intent* in = reg.get<Intent>(e);
        if (in && in->holding(melee) && w.ready <= 0.0f) {
            w.ready = w.cooldown;
            w.swing = 0.0f;
            w.hit.clear();
            ++w.swings;
            if (Mover* m = reg.get<Mover>(e)) m->lungeQueued = true; // attack_triggered
        }
        if (w.swing < 0.0f) return;
        w.swing += dt;
        if (w.swing > kHitboxDelay + kOpenFor) { // _close_hitbox
            w.swing = -1.0f;
            w.hit.clear();
            return;
        }
        if (w.swing < kHitboxDelay) return;
        // The open hitbox: every hurtbox in it, once a swing.
        const glm::vec3 forward = forwardOf(reg, e, self.position);
        const glm::vec3 centre = hitboxCentre(self, forward);
        const cb::Team* team = reg.get<cb::Team>(e);
        reg.each<cb::Hurtbox, Transform>([&](EntityId v, cb::Hurtbox& hb, Transform& vt) {
            if (v == e || std::find(w.hit.begin(), w.hit.end(), v) != w.hit.end()) return;
            if (w.agentsOnly && !onMeleeLayer(reg, v)) return;
            if (cb::hurtboxDistance(vt, hb, centre) > kRadius) return;
            w.hit.push_back(v);
            // Attacker to victim, blended with the facing (the slash's angle), then lifted.
            glm::vec3 toVictim = cb::hurtboxCentre(vt, hb) - self.position;
            toVictim.y = 0.0f;
            toVictim = glm::dot(toVictim, toVictim) < 0.001f ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::normalize(toVictim);
            glm::vec3 dir = toVictim * (1.0f - w.blend) + forward * w.blend;
            dir = glm::dot(dir, dir) > kEps ? glm::normalize(dir) : forward;
            cb::HitRequest hit;
            hit.target = v;
            hit.source = e;
            hit.sourceTeam = team ? team->id : cb::kNoTeam;
            hit.damage = w.damage;
            hit.knockback = glm::vec3(dir.x, w.knockbackUp, dir.z) * w.knockback;
            hit.from = self.position;
            hit.type = "melee";
            hits.push_back(hit);
        });
    });
    for (const cb::HitRequest& h : hits) cb::applyHit(scene, h);
}

void meleeDebugDraw(Scene& scene) {
    Registry& reg = scene.registry;
    reg.each<MeleeAttack, Transform>([&](EntityId e, MeleeAttack& w, Transform& t) {
        if (w.swing < kHitboxDelay) return;
        draw::sphere(hitboxCentre(t, forwardOf(reg, e, t.position)), kRadius, {.colour = {1.0f, 0.3f, 0.0f, 0.4f}}, 12);
    });
}

} // namespace squadfare
