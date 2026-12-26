#include <dangine/camera/mounted_camera.h>

#include <dangine/agent.h>
#include <dangine/cvar.h>
#include <dangine/input.h>

#include <glm/trigonometric.hpp>
#include <algorithm>

namespace dangine {

namespace {
constexpr float kPitchLimit = 1.5533430f; // 89 degrees

// The eye of the agent's character body, when it has one.
bool eyeOf(Scene& scene, EntityId e, glm::vec3& eye) {
    Agent a(scene, e);
    PlayerBody* body = a.valid() ? a.character() : nullptr;
    if (!body) return false;
    eye = body->eye();
    return true;
}
} // namespace

void MountedCamera::mount(Scene& scene, EntityId agent) {
    scene_ = &scene;
    agent_ = agent;
    glm::vec3 eye;
    if (eyeOf(scene, agent, eye)) camera_.position = eye;
    snapView();
}

void MountedCamera::lookAngles(float yawDeg, float pitchDeg) {
    camera_.yaw = wrapYaw(glm::radians(yawDeg));
    camera_.pitch = std::clamp(glm::radians(pitchDeg), -kPitchLimit, kPitchLimit);
}

void MountedCamera::update(float, Input& in) {
    beginTick();
    if (const CVar* fov = cvars().find("r_fov")) camera_.fovY = glm::radians(fov->asFloat());
    const CVar* sens = cvars().find("in_mouse_sens");
    const CVar* invert = cvars().find("in_invert_y");
    const float sensitivity = sens ? sens->asFloat() : 0.0025f;
    const glm::vec2 look = (mouseLook ? in.mouseDelta() : glm::vec2(0.0f)) * sensitivity *
                           glm::vec2(1.0f, invert && invert->asBool() ? -1.0f : 1.0f);
    camera_.yaw = wrapYaw(camera_.yaw - look.x);
    camera_.pitch = std::clamp(camera_.pitch - look.y, -kPitchLimit, kPitchLimit);
    if (!scene_) return;
    glm::vec3 eye;
    if (eyeOf(*scene_, agent_, eye)) camera_.position = eye;
    Agent a(*scene_, agent_);
    if (PlayerBody* body = a.valid() ? a.character() : nullptr) body->setFacing(camera_.yaw);
}

} // namespace dangine
