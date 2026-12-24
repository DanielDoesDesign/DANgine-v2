#include <dangine/camera.h>

#include <glm/gtc/matrix_transform.hpp>

namespace dangine {

glm::mat4 Camera::view() const {
    return glm::lookAtRH(position, position + forward(), up()); // not world up: that degenerates at pitch +-90
}

} // namespace dangine
