#include "common/hurtbox.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/occupancy/probed_body.h>
#include <dangine/player.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

void registerHurtboxKnockback() {
    cb::onHit([](Scene& s, const cb::Hit& h) {
        if (glm::dot(h.knockback, h.knockback) <= 0.0f) return;
        if (h.target == s.playerEntity && s.player) {
            PlayerBody& b = s.player->playerBody();
            b.controller().applyKnockback(h.knockback, h.damp, b.settings());
        } else if (Body* body = s.registry.get<Body>(h.target)) {
            body->controller.applyKnockback(h.knockback, h.damp, body->settings);
        } else if (ProbedBody* probed = s.registry.get<ProbedBody>(h.target)) { // the mobs
            applyKnockback(*probed, h.knockback, h.damp);
        }
    });
}

} // namespace squadfare
