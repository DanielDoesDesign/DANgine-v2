#include "common/death.h"

#include "agents/respawn/respawn.h"

#include <dangine/combat/damage.h>
#include <dangine/log.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;

void registerDeath() {
    combat::onDeath([](Scene& s, const combat::Hit& h) {
        if (s.registry.has<Respawn>(h.target)) return; // it comes back (agents/respawn/respawn.h)
        if (s.registry.alive(h.target)) s.registry.destroy(h.target);
    });
}

} // namespace squadfare
