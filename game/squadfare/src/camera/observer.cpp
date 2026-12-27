#include "camera/observer.h"

#include "agents/respawn/respawn.h"

#include <dangine/agent.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/math.h>

#include <algorithm>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kDeathHold = 2.0f; // the camera holds on the body this long
}

std::optional<glm::vec3> Observer::update(Scene& scene, Input& in) {
    Registry& reg = scene.registry;
    const AgentLife* life = reg.get<AgentLife>(scene.playerEntity);
    if (!life || !life->dead || life->deadTime < kDeathHold) {
        observing_ = false;
        return std::nullopt;
    }
    if (!observing_) { // enter_observer_mode: the allies, nearest first
        observing_ = true;
        allies_.clear();
        index_ = 0;
        const cb::Team* mine = reg.get<cb::Team>(scene.playerEntity);
        const Transform* me = reg.get<Transform>(scene.playerEntity);
        reg.each<AgentBody, cb::Team, Transform>([&](EntityId e, AgentBody&, cb::Team& t, Transform&) {
            if (e != scene.playerEntity && mine && t.id == mine->id) allies_.push_back(e);
        });
        if (me) {
            std::sort(allies_.begin(), allies_.end(), [&](EntityId a, EntityId b) {
                return math::flatLength(reg.get<Transform>(a)->position - me->position) <
                       math::flatLength(reg.get<Transform>(b)->position - me->position);
            });
        }
    }
    // Only the living (focus_next_ally filters out the dead).
    std::erase_if(allies_, [&](EntityId e) { return !reg.alive(e) || isDead(scene, e); });
    if (in.mouseWheel() != 0.0f && !allies_.empty()) index_ = (index_ + 1) % static_cast<int>(allies_.size());
    if (in.pressed(Key::MouseLeft)) manualRespawn(scene);
    if (allies_.empty()) return std::nullopt;
    index_ = std::min(index_, static_cast<int>(allies_.size()) - 1);
    return reg.get<Transform>(allies_[static_cast<std::size_t>(index_)])->position;
}

} // namespace squadfare
