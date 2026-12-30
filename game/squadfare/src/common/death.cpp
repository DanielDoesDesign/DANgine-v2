#include "common/death.h"

#include "agents/brain/ai_brain.h"
#include "agents/respawn/respawn.h"
#include "agents/visual/agent_visual.h"

#include <dangine/combat/damage.h>
#include <dangine/log.h>
#include <dangine/scene.h>
#include <dangine/sprites8/sprites8.h>

#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kCleanupAfter = 2.0f; // die(): the fallback cleanup timer
constexpr float kLastFrameHold = 0.1f; // the last frame shows a moment before the body goes
} // namespace

void registerDeath() {
    combat::onDeath([](Scene& s, const combat::Hit& h) {
        Registry& reg = s.registry;
        if (reg.has<Respawn>(h.target) || !reg.alive(h.target)) return; // it comes back (agents/respawn/respawn.h)
        if (reg.has<Visual>(h.target)) { // an agent: its death plays first
            if (!reg.has<Dying>(h.target)) reg.add<Dying>(h.target, {});
            if (!reg.has<Frozen>(h.target)) reg.add<Frozen>(h.target);
            return;
        }
        if (reg.has<Wreckable>(h.target)) return; // a wreck: it stays, to be repaired
        reg.destroy(h.target);
    });
}

void dyingSystem(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    std::vector<EntityId> done;
    reg.each<Dying>([&](EntityId e, Dying& d) {
        d.time += dt;
        const sprites8::Sprite8* s = reg.get<sprites8::Sprite8>(e);
        if (s && s->finished && s->playing == "death" && d.finished < 0.0f) d.finished = d.time;
        if (d.time >= kCleanupAfter || (d.finished >= 0.0f && d.time - d.finished >= kLastFrameHold)) done.push_back(e);
    });
    for (EntityId e : done) reg.destroy(e);
}

} // namespace squadfare
