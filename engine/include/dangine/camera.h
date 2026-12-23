#pragma once
// Backend-neutral first-person camera. Right-handed, +Y up, yaw 0 looks down -Z.
// Angles in radians. The renderer builds the projection for its own clip-space rules.
#include <glm/glm.hpp>

#include <cmath>

namespace dangine {

struct Camera {
    glm::vec3 position{0.0f};
    float yaw = 0.0f;   // + turns left (counter-clockwise seen from above)
    float pitch = 0.0f; // + looks up
    float fovY = glm::radians(75.0f);
    float nearPlane = 0.05f;
    float farPlane = 200.0f;

    glm::vec3 forward() const {
        return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    }
    glm::vec3 right() const { return {std::cos(yaw), 0.0f, -std::sin(yaw)}; }
    glm::mat4 view() const;
};

} // namespace dangine
