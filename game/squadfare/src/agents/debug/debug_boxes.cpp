#include "agents/debug/debug_boxes.h"

#include "agents/movement/mover.h"
#include "agents/respawn/respawn.h"

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/cvar.h>
#include <dangine/scene_node.h>

#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kSize = 0.05f; // BoxMesh_movebox / _brainbox
// agent.tscn's MoveBox and BrainBox, their centres in the agent's space.
constexpr glm::vec3 kMoveAt{-0.028177738f, 0.37833455f, 0.19928262f};
constexpr glm::vec3 kBrainAt{0.02837953f, 0.37833455f, 0.201184f};

struct DebugBoxes {
    EntityId move = kNoEntity, brain = kNoEntity;
};

CVar* g_on = nullptr;

EntityId box(Scene& scene, EntityId parent, const glm::vec3& centre) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = centre - glm::vec3(0.0f, kSize * 0.5f, 0.0f), .scale = glm::vec3(kSize)});
    if (const ModelAsset* model = scene.assets.model(*scene.renderer, "assets/models/box.obj")) reg.add<ModelVisual>(e, {.model = model});
    reg.add<Tint>(e, {glm::vec3(1.0f)});
    attachChild(scene, parent, e);
    return e;
}

glm::vec3 moveColour(MoveState s, bool airborne) {
    if (airborne) return {0.4f, 0.8f, 1.0f}; // _air_override
    switch (s) {
    case MoveState::Idle: return {1.0f, 1.0f, 1.0f};
    case MoveState::Walking: return {0.0f, 1.0f, 0.0f};
    case MoveState::Running: return {1.0f, 0.647f, 0.0f};    // Color.ORANGE
    case MoveState::Knockback: return {0.627f, 0.125f, 0.941f}; // Color.PURPLE
    default: return {0.745f, 0.745f, 0.745f};                 // Color.GRAY (not in _move_colors)
    }
}

glm::vec3 brainColour(const Brain* b) {
    if (b && b->state == "flow") return {0.0f, 1.0f, 0.0f};
    if (b && b->state == "aggro") return {1.0f, 0.647f, 0.0f};
    if (b && b->state == "attack") return {1.0f, 0.0f, 0.0f};
    return {1.0f, 1.0f, 1.0f};
}

void setTint(Registry& reg, EntityId e, const glm::vec3& c) {
    if (Tint* t = reg.get<Tint>(e)) t->color = c;
}
} // namespace

void registerDebugBoxes() {
    g_on = cvars().add("sf_debug_boxes", "1", "Squadfare: the movement and brain state boxes over every agent (visual_state_debugger.gd)");
}

void debugBoxesSystem(Scene& scene) {
    if (!scene.renderer || !g_on) return;
    Registry& reg = scene.registry;
    const bool on = g_on->asBool();
    if (!on) {
        std::vector<EntityId> had;
        reg.each<DebugBoxes>([&](EntityId e, DebugBoxes& d) {
            if (reg.alive(d.move)) reg.destroy(d.move);
            if (reg.alive(d.brain)) reg.destroy(d.brain);
            had.push_back(e);
        });
        for (EntityId e : had) reg.remove<DebugBoxes>(e);
        return;
    }
    std::vector<EntityId> fresh;
    reg.each<Mover, BodyState>([&](EntityId e, Mover&, BodyState&) {
        if (!reg.has<DebugBoxes>(e)) fresh.push_back(e);
    });
    for (EntityId e : fresh) reg.add<DebugBoxes>(e, {box(scene, e, kMoveAt), box(scene, e, kBrainAt)});
    reg.each<DebugBoxes, Mover, BodyState>([&](EntityId e, DebugBoxes& d, Mover& m, BodyState& body) {
        const combat::Health* h = reg.get<combat::Health>(e);
        if ((h && h->dead) || isDead(scene, e)) { // _on_agent_died
            setTint(reg, d.move, glm::vec3(0.0f));
            setTint(reg, d.brain, glm::vec3(0.0f));
            return;
        }
        setTint(reg, d.move, moveColour(m.state, !body.onGround));
        setTint(reg, d.brain, brainColour(reg.get<Brain>(e)));
    });
}

} // namespace squadfare
