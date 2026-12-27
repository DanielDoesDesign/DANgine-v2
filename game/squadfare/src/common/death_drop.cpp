#include "common/death_drop.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/loot/pickup.h>
#include <dangine/scene.h>

namespace squadfare {

using namespace dangine;

void registerDeathDrop() {
    combat::onDeath([](Scene& s, const combat::Hit& h) {
        const LootDrop* d = s.registry.get<LootDrop>(h.target);
        const Transform* t = s.registry.get<Transform>(h.target);
        if (d && t) loot::dropLoot(s, d->table, t->position + glm::vec3(0.0f, 0.2f, 0.0f));
    });
}

} // namespace squadfare
