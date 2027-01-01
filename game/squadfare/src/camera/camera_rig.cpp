#include "camera/camera_rig.h"
#include "agents/input/game_keys.h"

#include <dangine/input_commands.h>

#include <dangine/agent.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/tiles/tile_level.h>
#include <dangine/tiles/tile_map.h>
#include <dangine/components.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/math.h>
#include <dangine/scene_node.h>

#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <algorithm>
#include <cmath>
#include <optional>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kSlice = glm::quarter_pi<float>(); // 45 degrees
// The source camera (ThirdPersonCamera.gd): its size, distance, pitch and start direction.
constexpr float kOrthoHeight = 10.129f; // in play the pixel camera's zoom sizes the view
constexpr float kDistance = 50.0f;
constexpr float kBackDistance = 200.0f; // the background camera's (the lens's far plane is 400)
constexpr float kPitch = -30.0f;
constexpr int kStartDirection = 7; // north-west

CVar* g_follow = nullptr; // sf_cam_follow

using math::wrapAngle;
float wrapDeg(float d) { return math::wrapAngleDeg(d); } // (-180, 180]
float yawDegOf(int dir) { return glm::degrees(yawOfDirection(dir)); }
float smoothstep01(float t) { return glm::smoothstep(0.0f, 1.0f, t); }

// Faces `dir` (eased, or at once), the short way round.
void setDirection(Transform& t, CameraRig& rig, int dir, bool instant) {
    rig.targetDir = dir;
    rig.fromYaw = t.yawDeg;
    rig.toYaw = t.yawDeg + wrapDeg(yawDegOf(dir) - t.yawDeg);
    rig.turnT = 0.0f;
    rig.turning = !instant;
    if (instant) t.yawDeg = wrapDeg(rig.toYaw);
}

struct Rig {
    EntityId e;
    Transform& t;
    CameraRig& r;
};
std::optional<Rig> rig(Scene& scene) {
    const EntityId e = cameraRig(scene);
    Transform* t = scene.registry.get<Transform>(e);
    CameraRig* r = scene.registry.get<CameraRig>(e);
    if (!t || !r) return std::nullopt;
    return Rig{e, *t, *r};
}
} // namespace

int directionFromYaw(float yaw) {
    const long d = std::lround(-wrapAngle(yaw) / kSlice);
    return static_cast<int>(((d % 8) + 8) % 8);
}

float yawOfDirection(int dir) { return wrapAngle(-static_cast<float>(((dir % 8) + 8) % 8) * kSlice); }

EntityId spawnCameraRig(Scene& scene, const glm::vec3& focus) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    const Transform pose{focus, yawDegOf(kStartDirection)};
    reg.add<Name>(e, {"camera_rig"});
    reg.add<Transform>(e, pose);
    reg.add<PrevPose>(e, {pose.position, pose.yawDeg}); // moved in game ticks, drawn blended
    reg.add<CameraRig>(e, {kStartDirection});

    IsoSettings s;
    s.pitchDeg = kPitch;
    s.distance = kDistance;
    s.lens.orthoHeight = kOrthoHeight;
    s.smooth = true;
    IsoCamera* cam = spawnIsoCamera(scene, s);
    cam->attach(e, cam->transform()); // round the rig's origin
    reg.get<CameraRig>(e)->camera = cam->id();
    scene.activeCamera = cam->id();
    return e;
}

glm::vec3 backgroundFocus(const Scene& scene) {
    if (const tiles::TileMap* map = tiles::currentTileMap(); map && map->width > 0 && map->height > 0) {
        const float x = map->width * tiles::kTileSize * 0.5f, z = map->height * tiles::kTileSize * 0.5f;
        return {x, tiles::tileHeightAt(*map, x, z), z};
    }
    const auto start = scene.world.spawns.find("start");
    return start != scene.world.spawns.end() ? start->second.position : glm::vec3(0.0f);
}

glm::vec3 rigFocus(const Scene& scene) {
    Scene& s = const_cast<Scene&>(scene);
    if (Agent a = controlledAgent(s); a.valid()) return a.transform().position;
    return backgroundFocus(scene);
}

void rigPullBack(Scene& scene, bool back) {
    if (IsoCamera* cam = rigCamera(scene)) cam->setDistance(back ? kBackDistance : kDistance);
}

EntityId cameraRig(const Scene& scene) {
    EntityId found = kNoEntity;
    const_cast<Registry&>(scene.registry).each<CameraRig>([&](EntityId e, CameraRig&) { found = found ? found : e; });
    return found;
}

IsoCamera* rigCamera(Scene& scene) {
    const CameraRig* r = scene.registry.get<CameraRig>(cameraRig(scene));
    return r ? cameraAs<IsoCamera>(scene, r->camera) : nullptr;
}

int rigDirection(const Scene& scene) {
    const Transform* t = scene.registry.get<Transform>(cameraRig(scene));
    return t ? directionFromYaw(glm::radians(t->yawDeg)) : 0;
}

int rigHeading(const Scene& scene) {
    const CameraRig* r = scene.registry.get<CameraRig>(cameraRig(scene));
    return r ? ((r->targetDir % 8) + 8) % 8 : 0;
}

float rigHeadingYaw(const Scene& scene) { return yawOfDirection(rigHeading(scene)); }

float rigOrthoHeight() { return kOrthoHeight; }

void turnRig(Scene& scene, int steps) {
    if (auto g = rig(scene)) setDirection(g->t, g->r, g->r.targetDir + steps, false);
}

namespace {
// Where the target was on the last follow: a jump of more than kTeleport metres between two follows
// is a teleport (respawn, level load, player_teleport). The camera's own lag is not: a fast climb or
// fall leaves the eased camera far behind, and it keeps easing (the source always lerps).
constexpr float kTeleport = 4.0f;
glm::vec3 g_lastTarget{0.0f};
bool g_hasLast = false;
} // namespace

void cameraRigKeys(Scene& scene, Input& in, float dt) {
    // The source's camera_rotate (TexelatedCamera.handle_direction_keys): hold Q, then A or D turns
    // 45 degrees. Its A lowers the yaw a step, which is our next direction (ours count the other way).
    const ActionState& player = playerActions(0); // the player's own (game_keys.h), not its agent's
    if (player.held(gameActions().turnCamera)) {
        if (player.hit(Act::Left)) turnRig(scene, +1);
        if (player.hit(Act::Right)) turnRig(scene, -1);
    }
    // ThirdPersonCamera: Up / Down (KEY_UP, KEY_DOWN) pitch the camera.
    auto g = rig(scene);
    IsoCamera* cam = rigCamera(scene);
    if (!g || !cam || parentOf(scene, cam->id()) != g->e) return; // on the editor's rig: not ours
    const float step = glm::degrees(g->r.pitchSpeed * dt);
    const Transform t = cam->transform();
    if (in.down(Key::Up)) cam->setAngles(t.yawDeg, t.pitchDeg - step);   // steeper
    if (in.down(Key::Down)) cam->setAngles(t.yawDeg, t.pitchDeg + step); // flatter
}

void cameraRigFollow(Scene& scene, Input& in, const glm::vec3& target, float dt) {
    auto g = rig(scene);
    if (!g) return;
    IsoCamera* cam = rigCamera(scene);
    // Aimed from outside (cam_look, player_look turn the camera): the rig takes the turn and settles on
    // the nearest direction.
    if (cam && parentOf(scene, cam->id()) == g->e && std::abs(cam->transform().yawDeg) > 0.01f) {
        const float aimed = wrapDeg(g->t.yawDeg + cam->transform().yawDeg);
        const bool wasTurning = g->r.turning;
        g->t.yawDeg = aimed;
        cam->setAngles(0.0f, cam->transform().pitchDeg);
        setDirection(g->t, g->r, directionFromYaw(glm::radians(aimed)), !wasTurning);
    }
    if (g->r.turning) {
        g->r.turnT += dt;
        const float k = smoothstep01(g->r.turnT / g->r.turnSeconds);
        g->t.yawDeg = wrapDeg(g->r.fromYaw + (g->r.toYaw - g->r.fromYaw) * k);
        if (g->r.turnT >= g->r.turnSeconds) g->r.turning = false;
    }
    if (g_follow) g->r.followRate = g_follow->asFloat();
    const glm::vec3 d = target - g->t.position;
    const bool teleported = !g_hasLast || glm::length(target - g_lastTarget) > kTeleport;
    g_lastTarget = target, g_hasLast = true;
    if (g->r.followRate <= 0.0f) { // locked: the player is the dead centre, blended with it
        g->t.position = target;
    } else if (teleported) { // there at once
        g->t.position = target;
        snapPose(scene, g->e);
    } else {
        g->t.position += d * (1.0f - std::exp(-g->r.followRate * dt));
    }
    cameraSystem(scene, in, dt);
    if (cam) scene.activeCamera = cam->id();
}

void registerCameraRig(Scene& scene) {
    Scene* s = &scene;
    g_follow = cvars().add("sf_cam_follow", "2", "Squadfare: the camera's follow rate toward the player, 1/s (the source's 2: eased; 0: locked on the player)");
    const auto pose = [s]() -> const Transform* { return s->registry.get<Transform>(cameraRig(*s)); };
    watch("rig_dir", [s] { return rigDirection(*s); },
          "camera rig: the direction it faces, 0 north (-Z) .. 7, clockwise in 45-degree steps");
    watch("rig_heading", [s] { return rigHeading(*s); }, "camera rig: the direction it turns to (steady through a turn)");
    watch("rig_yaw", [pose] { const Transform* t = pose(); return t ? t->yawDeg : 0.0f; }, "camera rig: yaw, degrees (Camera::yaw: + turns left)");
    watch("rig_pitch", [s] { IsoCamera* c = rigCamera(*s); return c ? c->transform().pitchDeg : 0.0f; }, "camera rig: the camera's pitch, degrees (- looks down)");
    watch("rig_turning", [s] { const CameraRig* r = s->registry.get<CameraRig>(cameraRig(*s)); return r && r->turning ? 1.0 : 0.0; }, "camera rig: 1 during an eased turn");
    watch("rig_x", [pose] { const Transform* t = pose(); return t ? t->position.x : 0.0f; }, "camera rig: the point it looks at, x");
    watch("rig_z", [pose] { const Transform* t = pose(); return t ? t->position.z : 0.0f; }, "camera rig: the point it looks at, z");
}

} // namespace squadfare
