#include "agents/visual/agent_visual.h"

#include "agents/visual/characters.h"
#include "agents/visual/proto_mesh.h"
#include "agents/visual/torso.h"
#include "agents/visual/visual_config.h"
#include "agents/movement/jetpack.h"
#include "agents/respawn/respawn.h"

#include <dangine/agent.h>
#include <dangine/combat/damage.h>
#include <dangine/core_systems.h>
#include <dangine/log.h>
#include <dangine/math.h>
#include <dangine/components.h>
#include <dangine/sprites8/sprites8.h>

#include <cmath>
#include <format>
#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kFacingSpeed = 0.2f; // m/s: slower than this keeps the last facing

// Gives `e` the sheet for `id` (or swaps it; "random" within `type`). False when no sheet loads.
bool loadSingleSprite(Scene& scene, EntityId e, const std::string& id, const std::string& type) {
    Registry& reg = scene.registry;
    const sprites8::Sheet* sheet = characterSheet(*scene.renderer, id, type);
    if (!sheet) return false;
    if (sprites8::Sprite8* s = reg.get<sprites8::Sprite8>(e)) {
        s->sheet = sheet;
        s->playing.clear();
    } else {
        reg.add<sprites8::Sprite8>(e, {.sheet = sheet, .facingYaw = 3.14159265f}); // facing south, at the camera
        reg.add<SpriteVisual>(e, {.facing = SpriteFacing::Camera, .depthOffset = 0.3f});
        reg.add<BlobShadow>(e, {.radius = 0.12f});
    }
    return true;
}

std::string agentName(const Registry& reg, EntityId e) {
    const Name* n = reg.get<Name>(e);
    return n ? n->kind : std::format("entity {}", e);
}

std::string keyOf(const VisualConfig& c) {
    return c.system + "|" + c.visualType + "|" + c.visualId + "|" + c.protoMesh + "|" + c.legsSheet + "|" + c.torsoSheet + "|" + c.headMesh;
}

// Adds the components a VisualConfig asks for and removes those it no longer does: the three-piece system
// (PartVisual: legs and torso, torso.h), or the one-piece system's ONE sheet (Visual) or ONE model
// (ProtoMesh). The sheets themselves are loaded by the pass after this one.
void applyVisualMode(Scene& scene, EntityId e, const VisualConfig& c) {
    Registry& reg = scene.registry;
    const auto offProto = [&] {
        if (const ProtoMesh* p = reg.get<ProtoMesh>(e)) {
            if (reg.alive(p->shown)) reg.destroy(p->shown);
            reg.remove<ProtoMesh>(e);
        }
    };
    const auto offSheet = [&] {
        removeTorsoEntity(scene, e);
        reg.remove<PartVisual>(e);
        reg.remove<sprites8::Sprite8>(e);
        reg.remove<SpriteVisual>(e);
        reg.remove<ShownVisual>(e);
        reg.remove<Visual>(e);
    };
    const auto setVisual = [&](const std::string& id) {
        if (Visual* v = reg.get<Visual>(e)) v->id = id;
        else reg.add<Visual>(e, {id});
    };
    if (c.system == kThreePiece) {
        offProto();
        setVisual("");
        if (!reg.has<PartVisual>(e)) reg.add<PartVisual>(e);
        reg.remove<ShownVisual>(e); // its sheets loaded again (a piece's sheet swapped)
    } else if (c.system == kOnePiece && !c.protoMesh.empty()) {
        offSheet();
        reg.add<ProtoMesh>(e, {c.protoMesh});
    } else if (c.system == kOnePiece && !c.visualId.empty()) {
        offProto();
        removeTorsoEntity(scene, e);
        reg.remove<PartVisual>(e);
        setVisual(c.visualId);
    } else {
        offProto();
        offSheet();
        log::error("squadfare: {} wears the visual '{}' with no sheet and no model: nothing is drawn", agentName(reg, e), c.system);
    }
}
} // namespace

const char* actionFor(MoveState state, bool onGround) {
    if (!onGround && state != MoveState::Dodge) return "jump";
    switch (state) {
    case MoveState::Walking: return "walk";
    case MoveState::Running: return "run";
    case MoveState::Dodge: return "dash";
    case MoveState::Lunge: return "attack";
    default: return "idle";
    }
}

void agentVisualSystem(Scene& scene, float dt, const Camera& camera) {
    if (!scene.renderer) return;
    Registry& reg = scene.registry;
    // What each agent wears, first: its VisualConfig (the archetype's visual), put on when new or changed
    // (adding components would move the stores under a loop).
    std::vector<std::pair<EntityId, VisualConfig>> worn;
    reg.each<VisualConfig>([&](EntityId e, VisualConfig& c) {
        if (const std::string key = keyOf(c); key != c.worn) c.worn = key, worn.emplace_back(e, c);
    });
    for (const auto& [e, c] : worn) applyVisualMode(scene, e, c);
    // Then the sheets: the one-piece sheet for its id, or the three-piece system's (an empty id).
    std::vector<std::pair<EntityId, std::string>> changed;
    reg.each<Visual>([&](EntityId e, Visual& v) {
        if (v.id.empty() && !reg.has<PartVisual>(e)) return;
        const ShownVisual* shown = reg.get<ShownVisual>(e);
        if (!shown || shown->id != v.id) changed.emplace_back(e, v.id);
    });
    for (const auto& [e, id] : changed) {
        const VisualConfig* c = reg.get<VisualConfig>(e);
        const bool ok = id.empty() ? c && loadLayeredSprites(scene, e, c->legsSheet, c->torsoSheet)
                                   : loadSingleSprite(scene, e, id, c ? c->visualType : std::string());
        if (!ok) {
            log::error("squadfare: {}: no sheet loads for its visual '{}': nothing is drawn", agentName(reg, e), id.empty() ? kThreePiece : id);
            removeTorsoEntity(scene, e);
            reg.remove<sprites8::Sprite8>(e);
            reg.remove<SpriteVisual>(e);
        } else if (!id.empty()) removeTorsoEntity(scene, e);
        if (ShownVisual* s = reg.get<ShownVisual>(e)) s->id = id; // tried: not again until it changes
        else reg.add<ShownVisual>(e, {id});
    }
    const bool smooth = smoothSpritesOn();
    reg.each<Visual, sprites8::Sprite8>([&](EntityId e, Visual&, sprites8::Sprite8& s) {
        // Every agent on the engine's smooth sprites stage: smooth while it moves, on the texels at rest.
        if (SpriteVisual* sv = reg.get<SpriteVisual>(e)) sv->smooth = smooth;
        const BodyState* body = reg.get<BodyState>(e);
        if (!body) return;
        const glm::vec3& v = body->velocity;
        const Mover* m = reg.get<Mover>(e);
        const MoveState state = m ? m->state : MoveState::Idle;
        if (Torso* torso = reg.get<Torso>(e)) { // the legs: their walk by the move against the aim (legsAction)
            const Jetpack* jet = reg.get<Jetpack>(e);
            const bool moving = state != MoveState::Idle && math::flatLength(v) > kFacingSpeed;
            // Fly whenever off the ground (the source: AirState.AIRBORNE -> LegAction.FLY), not only while jetting.
            const bool flying = !body->onGround || (jet && jet->jetting);
            s.action = legsAction(moving ? math::viewYaw(v) : 0.0f, s.facingYaw, moving, flying, &torso->legsSector);
            return;
        }
        const combat::Health* h = reg.get<combat::Health>(e);
        if ((h && h->dead) || isDead(scene, e)) { // die(): set_action(DEATH), held on its last frame
            s.action = "death";
            return;
        }
        if (math::flatLength(v) > kFacingSpeed) s.facingYaw = math::viewYaw(v);
        s.action = actionFor(state, body->onGround);
    });
    protoMeshSystem(scene);   // placeholder models in place of a sheet (the scout's ghost, the brute)
    torsoFacingSystem(scene); // the mouse turns a two-layer body
    flashSystem(scene, dt);
    sprites8::sprites8System(scene, dt, camera.yaw);
    torsoDrawSystem(scene, camera);
}

} // namespace squadfare
