#include "common/death.h"

#include <dangine/combat/damage.h>
#include <dangine/log.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;

void registerDeath() {
    combat::onDeath([](Scene& s, const combat::Hit& h) {
        if (h.target == s.playerEntity) return void(log::info("squadfare: the player is down (no death flow yet)"));
        if (s.registry.alive(h.target)) s.registry.destroy(h.target);
    });
}

} // namespace squadfare
