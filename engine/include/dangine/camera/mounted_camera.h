#pragma once
// A first-person camera mounted on an agent (virtual_camera.h, agent.h): it sits at the agent's eye,
// the mouse looks (in_mouse_sens, in_invert_y), and the agent's body faces the way it looks. The
// agent's controller walks it under moveYaw (the engine's "player" controller does). The view angle
// follows r_fov.
#include <dangine/camera/virtual_camera.h>
#include <dangine/registry.h>

namespace dangine {

struct Scene;

class MountedCamera final : public VirtualCamera {
public:
    MountedCamera() { blendAngles_ = false; }

    bool mouseLook = true;

    void update(float dt, Input& in) override;
    const char* kind() const override { return "mounted"; }
    void aim(float yaw, float pitch, float) override { lookAngles(yaw * 57.29578f, pitch * 57.29578f); }

    // The agent it rides (its character body's eye); kNoEntity: stays where it is.
    void mount(Scene& scene, EntityId agent);
    EntityId mounted() const { return agent_; }
    void lookAngles(float yawDeg, float pitchDeg);

private:
    Scene* scene_ = nullptr;
    EntityId agent_ = kNoEntity;
};

} // namespace dangine
