#include <dangine/pixelcam/pixel_math.h>

#include <dangine/speech_bubble.h>

#include <algorithm>
#include <cmath>

namespace dangine::pixelcam {

int frameTexels(float shown) {
    const int half = static_cast<int>(std::ceil(std::max(shown, 1.0f) * 0.5f - 1e-4f));
    return 2 * half + 2 * kMargin;
}

ZoomSize zoomSize(float zoom, float aspect, const ZoomConfig& config, float resScale) {
    resScale = std::max(resScale, 0.01f);
    const float wanted = config.baseHeight * std::exp2(std::clamp(zoom, -16.0f, 16.0f)) * resScale;
    ZoomSize out;
    out.shown.y = std::clamp(wanted, config.minHeight, std::max(config.maxHeight, config.minHeight));
    // The view is the zoom's whatever the clamp: past it, fewer (or more) texels cover it.
    const float texelsPerMetre = config.texelsPerMetre * resScale * out.shown.y / wanted;
    out.texelsPerMetre = texelsPerMetre;
    out.shown.x = out.shown.y * std::max(aspect, 1e-3f);
    out.internal = {frameTexels(out.shown.x), frameTexels(out.shown.y)};
    out.orthoHeight = static_cast<float>(out.internal.y) / texelsPerMetre;
    out.shownHeight = out.shown.y / texelsPerMetre;
    return out;
}

glm::ivec2 zoomCapacity(float aspect, const ZoomConfig& config) {
    return {frameTexels(config.maxHeight * std::max(aspect, 1e-3f)), frameTexels(config.maxHeight)};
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

glm::vec3 snapPointToTexels(const SnapSpace& space, const glm::vec3& point, float texelSize) {
    if (!space.valid || !(texelSize > 0.0f)) return point;
    const glm::vec3 d = point - space.origin;
    const glm::vec2 p(glm::dot(d, space.right), glm::dot(d, space.up));
    const glm::vec2 move = glm::round(p / texelSize) * texelSize - p;
    return point + space.right * move.x + space.up * move.y;
}

glm::vec4 blitSource(glm::ivec2 internal, glm::vec2 shown, glm::vec2 texelError) {
    const glm::vec2 frame(internal);
    const glm::vec2 margin = (frame - shown) * 0.5f;
    return {margin.x - texelError.x, margin.y - texelError.y, shown.x, shown.y};
}

PixelView pixelView(const Camera& camera, float aspect, SnapSpace& space, const ZoomConfig& config, float resScale, bool snap, bool shift) {
    PixelView v;
    const float height = std::max(camera.orthoHeight, 1e-3f);
    float perMetre = config.texelsPerMetre * std::max(resScale, 0.01f);
    float lines = height * perMetre;
    // Past the resolution cap (or under the floor) the view keeps its size and the texels change.
    if (lines > config.maxHeight) lines = config.maxHeight, perMetre = lines / height;
    if (lines < config.minHeight) lines = config.minHeight, perMetre = lines / height;
    v.shown = {lines * std::max(aspect, 0.01f), lines};
    v.internal = {frameTexels(v.shown.x), frameTexels(v.shown.y)};
    v.texel = 1.0f / perMetre;
    Camera whole = camera;
    whole.ortho = true;
    whole.orthoHeight = static_cast<float>(v.internal.y) * v.texel; // the whole frame, margin and all
    v.window = camera;
    v.window.ortho = true;
    v.window.orthoHeight = lines * v.texel;
    if (snap) {
        v.snap = snapToTexels(space, whole, v.texel);
    } else {
        v.snap.position = whole.position;
        space.valid = false;
    }
    v.source = blitSource(v.internal, v.shown, snap && shift ? v.snap.texelError : glm::vec2(0.0f));
    v.camera = whole;
    v.camera.position = v.snap.position;
    return v;
}

glm::vec2 screenCanvasFor(glm::vec2 shown, float height) {
    return {height * std::max(shown.x, 1.0f) / std::max(shown.y, 1.0f), height};
}

bool projectToScreen(const Camera& unsnapped, glm::ivec2 internal, glm::vec2 shown, glm::vec2 canvas,
                     const glm::vec3& world, glm::vec2& out) {
    // The canvas covers the shown part; the whole frame reaches the margin further on each side,
    // and the camera's projection spans the whole frame.
    const glm::vec2 frame(internal);
    const glm::vec2 k = canvas / glm::max(shown, glm::vec2(1.0f));
    const glm::vec2 margin = (frame - shown) * 0.5f;
    const glm::vec4 rect(-margin.x * k.x, -margin.y * k.y, frame.x * k.x, frame.y * k.y);
    return projectToCanvas(unsnapped, rect, world, out);
}

} // namespace dangine::pixelcam
