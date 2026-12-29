#include "agents/debug/debug_boxes.h"

#include "agents/movement/mover.h"
#include "agents/respawn/respawn.h"

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/combat/damage.h>
#include <dangine/scene_helpers.h>

namespace squadfare {

using namespace dangine;

namespace {
glm::vec4 moveColour(MoveState s, bool airborne) {
    if (airborne) return {0.4f, 0.8f, 1.0f, 1.0f}; // _air_override
    switch (s) {
    case MoveState::Idle: return {1.0f, 1.0f, 1.0f, 1.0f};
    case MoveState::Walking: return {0.0f, 1.0f, 0.0f, 1.0f};
    case MoveState::Running: return {1.0f, 0.647f, 0.0f, 1.0f};    // Color.ORANGE
    case MoveState::Knockback: return {0.627f, 0.125f, 0.941f, 1.0f}; // Color.PURPLE
    default: return {0.745f, 0.745f, 0.745f, 1.0f};                 // Color.GRAY (not in _move_colors)
    }
}

glm::vec4 brainColour(const Brain* b) {
    if (b && b->state == "flow") return {0.0f, 1.0f, 0.0f, 1.0f};
    if (b && (b->state == "aggro" || b->state == "agro")) return {1.0f, 0.647f, 0.0f, 1.0f}; // the ai brain spells it agro
    if (b && b->state == "attack") return {1.0f, 0.0f, 0.0f, 1.0f};
    return {1.0f, 1.0f, 1.0f, 1.0f};
}
} // namespace

void registerDebugBoxes() {
    static bool done = false;
    if (done) return;
    done = true;
    addAiBadgeHook([](const Scene& scene, EntityId e, AiBadge& badge) {
        const Registry& reg = scene.registry;
        const Mover* m = reg.get<Mover>(e);
        const BodyState* body = reg.get<BodyState>(e);
        if (!m || !body) return;
        const combat::Health* h = reg.get<combat::Health>(e);
        if ((h && h->dead) || isDead(scene, e)) { // _on_agent_died
            badge.swatches = {{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f}};
            badge.text += badge.text.empty() ? "dead" : "  dead";
            return;
        }
        badge.swatches = {moveColour(m->state, !body->onGround), brainColour(reg.get<Brain>(e))};
        const char* move = body->onGround ? moveStateName(m->state) : "air";
        badge.text += badge.text.empty() ? move : std::string("  ") + move;
    });
}

} // namespace squadfare
