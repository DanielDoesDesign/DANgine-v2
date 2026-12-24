#pragma once
// Backend-neutral first-person camera. Right-handed, +Y up, yaw 0 looks down -Z.
// Angles in radians. The renderer builds the projection for its own clip-space rules.
// Orthographic cameras (editor views) show `orthoHeight` world units vertically, width from
// the viewport's aspect; fovY is ignored and the renderer turns fog and haze off for them
// (they measure distance from the eye, which means nothing for a top-down plan).
#include <glm/glm.hpp>

#include <cmath>

namespace dangine {

// Where and how the renderer looks: set it each frame with Renderer::setCamera.
struct Camera {
    glm::vec3 position{0.0f};
    float yaw = 0.0f;   // + turns left (counter-clockwise seen from above)
    float pitch = 0.0f; // + looks up
    float fovY = glm::radians(75.0f);
    float nearPlane = 0.05f;
    float farPlane = 200.0f;
    bool ortho = false;
    float orthoHeight = 20.0f;

    // Unit view direction.
    glm::vec3 forward() const {
        return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
    }
    // Unit vector to the camera's right (horizontal).
    glm::vec3 right() const { return {std::cos(yaw), 0.0f, -std::sin(yaw)}; }
    glm::vec3 up() const { return glm::cross(right(), forward()); } // stays valid looking straight up/down
    // World-to-camera matrix.
    glm::mat4 view() const;
};

} // namespace dangine
