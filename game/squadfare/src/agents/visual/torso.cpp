#include "agents/visual/torso.h"

#include <dangine/agent.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/math.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/sprites8/sprites8.h>

#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cmath>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
constexpr const char* kLegsSheet = "assets/sprites/player/legs.json";   // tools/player_sprites/AI version/pack_sheet.py
constexpr const char* kTorsoSheet = "assets/sprites/player/torso.json";
constexpr float kTorsoAbove = 0.48409855f - 0.25f; // the source's torso quad over the legs quad, metres (world up)
constexpr float kAimDeadzone = 0.05f;               // metres: an aim closer than this keeps the facing
constexpr float kInFront = 0.01f;                   // the torso over the legs on the same point
constexpr float kSector = glm::quarter_pi<float>();
CVar* g_playerLayer = nullptr; // sf_player_layer

// The walks by sector, to the left from forward. The rig has one side of each (Walk_Strafe,
// Walk_Diagonal_Forward, Walk_Diagonal_Back_Left); the other side is one of them played backwards
// (pack_sheet.py --reverse): back-left run backwards walks forward-right, and so on.
constexpr const char* kWalkBySector[8] = {
    "walk_forward",               // 0 forward
    "walk_diag_forward",          // 1 forward-left
    "walk_strafe",                // 2 left
    "walk_diag_backward",         // 3 back-left
    "walk_backward",              // 4 back
    "walk_diag_forward_reverse",  // 5 back-right
    "walk_strafe_reverse",        // 6 right
    "walk_diag_backward_reverse", // 7 forward-right
};

} // namespace

const char* legsAction(float moveYaw, float facingYaw, bool moving, bool jetting, int* sector) {
    if (sector) *sector = -1;
    if (!moving) return jetting ? "fly_forward" : "idle";
    const float rel = math::angleDelta(facingYaw, moveYaw); // + to the left
    const int s = (static_cast<int>(std::lround(rel / kSector)) % 8 + 8) % 8;
    if (sector) *sector = s;
    if (jetting) return (s <= 1 || s == 7) ? "fly_forward" : "fly_backward";
    return kWalkBySector[s];
}

void undressParts(Scene& scene, EntityId e) {
    Registry& reg = scene.registry;
    if (const Torso* t = reg.get<Torso>(e)) {
        if (reg.alive(t->sprite)) reg.destroy(t->sprite);
        reg.remove<Torso>(e);
    }
}

bool dressParts(Scene& scene, EntityId e) {
    Registry& reg = scene.registry;
    if (!scene.renderer) return false;
    const sprites8::Sheet* legs = sprites8::loadSheet(*scene.renderer, kLegsSheet);
    const sprites8::Sheet* sheet = sprites8::loadSheet(*scene.renderer, kTorsoSheet);
    if (!legs || !sheet) return false;
    if (sprites8::Sprite8* s = reg.get<sprites8::Sprite8>(e)) {
        s->sheet = legs;
        s->playing.clear();
    } else {
        reg.add<sprites8::Sprite8>(e, {.sheet = legs, .facingYaw = 3.14159265f}); // facing south, at the camera
        reg.add<SpriteVisual>(e, {.facing = SpriteFacing::Camera, .depthOffset = 0.3f});
        reg.add<BlobShadow>(e, {.radius = 0.12f});
    }
    if (Torso* t = reg.get<Torso>(e); t && reg.alive(t->sprite)) {
        t->sheet = sheet;
        return true;
    }
    const EntityId sprite = reg.create();
    reg.add<Name>(sprite, {"torso"});
    reg.add<Transform>(sprite, {}); // on the agent's own point: the same texel as the legs
    reg.add<SpriteVisual>(sprite, {.texture = sheet->texture, .facing = SpriteFacing::Camera});
    attachChild(scene, e, sprite);
    reg.add<Torso>(e, {sprite, sheet});
    return true;
}

void torsoFacingSystem(Scene& scene) {
    Registry& reg = scene.registry;
    reg.each<Torso, sprites8::Sprite8, Transform>([&](EntityId e, Torso&, sprites8::Sprite8& s, Transform& t) {
        const Intent* in = reg.get<Intent>(e);
        if (!in || !in->hasAim) return;
        const glm::vec3 d = in->aim - t.position;
        if (math::flatLength(d) < kAimDeadzone) return;
        s.facingYaw = std::round(math::viewYaw(d) / kSector) * kSector; // the body's 8-way snap
    });
}

void torsoDrawSystem(Scene& scene, const Camera& camera) {
    Registry& reg = scene.registry;
    // Whole texels along the camera's up: the source's offset as its camera showed it.
    const float texel = 1.0f / 64.0f;
    const float lift = std::round(kTorsoAbove * std::cos(camera.pitch) / texel) * texel;
    reg.each<Torso, sprites8::Sprite8>([&](EntityId e, Torso& torso, sprites8::Sprite8& s) {
        SpriteVisual* legs = reg.get<SpriteVisual>(e);
        SpriteVisual* v = reg.get<SpriteVisual>(torso.sprite);
        if (!legs || !v || !torso.sheet) return;
        const sprites8::Action* aim = torso.sheet->find("aim");
        const int row = aim ? aim->clips[static_cast<std::size_t>(s.dir)].row : -1;
        if (row < 0) return;
        v->texture = torso.sheet->texture;
        v->uvRect = torso.sheet->uv(row, std::clamp(torso.pitch, 0, kPitchLevels - 1));
        v->size = torso.sheet->size();
        v->lift = torso.sheet->lift() + lift;
        v->frames = 1;
        v->depthOffset = legs->depthOffset + kInFront;
        // The player layer (the engine's own pass at window resolution): legs and torso move smoothly,
        // never snapped to the world's texels. Off: drawn in the world frame as before.
        const bool layer = !g_playerLayer || g_playerLayer->asBool();
        legs->playerLayer = v->playerLayer = layer;
        v->minLight = legs->minLight;
        // The hit flash on the whole body.
        if (const Flash* f = reg.get<Flash>(e)) {
            if (Flash* mine = reg.get<Flash>(torso.sprite)) *mine = *f;
            else reg.add<Flash>(torso.sprite, *f);
        }
    });
}

void registerTorso(Scene& scene) {
    g_playerLayer = cvars().add("sf_player_layer", "1",
                                "Squadfare: the player's legs and torso on the player layer (their own pass at window resolution, smooth); 0 in the world frame, snapped to its texels");
    Scene* sc = &scene;
    const auto player = [sc]() -> Torso* { return sc->registry.get<Torso>(sc->playerEntity); };
    watch("sf_torso_pitch", [player] { const Torso* t = player(); return t ? t->pitch : -1; },
          "Squadfare: the player's torso column, arm pitch 0..6 (3 flat; -1 no torso)");
    watch("sf_legs_sector", [player] { const Torso* t = player(); return t ? t->legsSector : -1; },
          "Squadfare: the player's move against the aim, 0..7 to the left from forward (-1 standing; legsAction)");
    watch("sf_torso_lift", [sc, player] {
        const Torso* t = player();
        const SpriteVisual* v = t ? sc->registry.get<SpriteVisual>(t->sprite) : nullptr;
        return v ? v->lift * 64.0f : 0.0f;
    }, "Squadfare: the player's torso lift over its cell, texels");
}

} // namespace squadfare
