#include <dangine/pixelcam/pixel_math.h>

#include <dangine/speech_bubble.h>

#include <algorithm>
#include <cmath>

namespace dangine::pixelcam {

ZoomSize zoomSize(float zoom, float aspect, const ZoomConfig& config, float resScale) {
    zoom = std::clamp(zoom, config.zoomMin, config.zoomMax);
    const float height = config.baseHeight * std::exp2(zoom);
    const float clamped = std::clamp(height * std::max(resScale, 0.01f), config.minHeight, config.maxHeight);
    ZoomSize out;
    out.internal.y = static_cast<int>(clamped); // whole texels, truncated as the source's Vector2i
    out.internal.x = std::max(1, static_cast<int>(clamped * std::max(aspect, 1e-3f)));
    out.orthoHeight = height / config.texelsPerMetre;
    return out;
}

glm::ivec2 zoomCapacity(float aspect, const ZoomConfig& config) {
    return {std::max(1, static_cast<int>(config.maxHeight * std::max(aspect, 1e-3f))), static_cast<int>(config.maxHeight)};
}

Snap snapToTexels(SnapSpace& space, const Camera& camera, float texelSize) {
    Snap out;
    if (!space.valid || camera.yaw != space.yaw || camera.pitch != space.pitch) {
        space = {camera.position, camera.right(), camera.up(), camera.yaw, camera.pitch, true};
        out.reset = true;
    }
    out.position = camera.position;
    if (!(texelSize > 0.0f)) return out;
    const glm::vec3 d = camera.position - space.origin;
    const glm::vec2 p(glm::dot(d, space.right), glm::dot(d, space.up)); // in the snap plane
    const glm::vec2 snapped = glm::round(p / texelSize) * texelSize;
    out.error = snapped - p;
    out.position += space.right * out.error.x + space.up * out.error.y;
    out.texelError = glm::vec2(out.error.x, -out.error.y) / texelSize;
    return out;
}

glm::vec4 blitSource(glm::ivec2 internal, glm::vec2 texelError, int border) {
    const float b = static_cast<float>(border);
    return {b - texelError.x, b - texelError.y, static_cast<float>(internal.x) - 2.0f * b,
            static_cast<float>(internal.y) - 2.0f * b};
}

glm::vec2 screenCanvasFor(glm::ivec2 internal, int border, float height) {
    const float w = static_cast<float>(std::max(internal.x - 2 * border, 1));
    const float h = static_cast<float>(std::max(internal.y - 2 * border, 1));
    return {height * w / h, height};
}

bool projectToScreen(const Camera& unsnapped, glm::ivec2 internal, int border, glm::vec2 canvas,
                     const glm::vec3& world, glm::vec2& out) {
    // The canvas covers the shown part (the frame less its border); the whole frame reaches a border
    // further on each side, and the camera's projection spans the whole frame.
    const float kx = canvas.x / static_cast<float>(std::max(internal.x - 2 * border, 1));
    const float ky = canvas.y / static_cast<float>(std::max(internal.y - 2 * border, 1));
    const glm::vec4 rect(-static_cast<float>(border) * kx, -static_cast<float>(border) * ky,
                         static_cast<float>(internal.x) * kx, static_cast<float>(internal.y) * ky);
    return projectToCanvas(unsnapped, rect, world, out);
}

} // namespace dangine::pixelcam
