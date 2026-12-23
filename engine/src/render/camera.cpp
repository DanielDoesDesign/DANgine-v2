#include <dangine/camera.h>

#include <glm/gtc/matrix_transform.hpp>

namespace dangine {

glm::mat4 Camera::view() const {
    return glm::lookAtRH(position, position + forward(), glm::vec3(0.0f, 1.0f, 0.0f));
}

} // namespace dangine
