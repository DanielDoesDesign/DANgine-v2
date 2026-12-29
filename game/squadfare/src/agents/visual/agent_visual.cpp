#include "agents/visual/agent_visual.h"

#include "agents/visual/characters.h"
#include "agents/visual/proto_mesh.h"
#include "agents/visual/torso.h"
#include "agents/movement/jetpack.h"
#include "agents/respawn/respawn.h"

#include <dangine/agent.h>
#include <dangine/combat/damage.h>
#include <dangine/core_systems.h>
#include <dangine/math.h>
#include <dangine/sprites8/sprites8.h>

#include <cmath>
#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kFacingSpeed = 0.2f; // m/s: slower than this keeps the last facing

// Gives `e` the sheet for `id` (or swaps it). False when no sheet loads.
bool dress(Scene& scene, EntityId e, const std::string& id) {
    Registry& reg = scene.registry;
    const sprites8::Sheet* sheet = characterSheet(*scene.renderer, id);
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
    // New or changed visuals first (adding components would move the stores under a loop).
    std::vector<std::pair<EntityId, std::string>> changed;
    // The player agent type (PartVisual) with no id picked: its own three-piece look ("").
    reg.each<Visual>([&](EntityId e, Visual& v) {
        const std::string want = !v.id.empty() ? v.id : reg.has<PartVisual>(e) ? "" : "Male";
        const ShownVisual* shown = reg.get<ShownVisual>(e);
        if (!shown || shown->id != want || !reg.has<sprites8::Sprite8>(e)) changed.emplace_back(e, want);
    });
    for (const auto& [e, id] : changed) {
        if (id.empty() ? !dressParts(scene, e) : !dress(scene, e, id)) continue;
        if (!id.empty()) undressParts(scene, e);
        if (ShownVisual* s = reg.get<ShownVisual>(e)) s->id = id;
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
            s.action = legsAction(moving ? math::viewYaw(v) : 0.0f, s.facingYaw, moving, jet && jet->jetting,
                                  &torso->legsSector);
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
