#include <dangine/camera/virtual_camera.h>

#include <dangine/app.h>

#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>
#include <cmath>

namespace dangine {

float wrapYaw(float a) {
    a = std::remainder(a, glm::two_pi<float>());
    return a <= -glm::pi<float>() + 1e-5f ? a + glm::two_pi<float>() : a;
}

Camera VirtualCamera::viewCamera() const {
    const float k = frameAlpha();
    Camera c = camera_;
    c.position = glm::mix(prev_.position, camera_.position, k);
    c.orthoHeight = glm::mix(prev_.orthoHeight, camera_.orthoHeight, k);
    if (blendAngles_) {
        c.yaw = wrapYaw(prev_.yaw + wrapYaw(camera_.yaw - prev_.yaw) * k);
        c.pitch = glm::mix(prev_.pitch, camera_.pitch, k);
    }
    return c;
}

} // namespace dangine
