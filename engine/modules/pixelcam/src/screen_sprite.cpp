#include <dangine/pixelcam/screen_sprite.h>

#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

namespace dangine::pixelcam {

glm::vec3 screenSpriteAnchor(const Scene& scene, const PixelCamera& camera, EntityId e, bool snap) {
    const Registry& reg = scene.registry;
    const Transform* t = reg.get<Transform>(e);
    if (!t) return glm::vec3(0.0f);
    const glm::vec3 world = shownTransform(reg, e, *t).position; // where it is drawn this frame
    if (!snap) return world;
    const EntityId parent = parentOf(scene, e);
    const Transform* pt = parent != kNoEntity ? reg.get<Transform>(parent) : nullptr;
    if (!pt) return camera.snapPoint(world);
    const glm::vec3 base = shownTransform(reg, parent, *pt).position;
    // The parent's snapped point is on the grid, so snapping again only rounds the offset, the same
    // way every frame.
    return camera.snapPoint(camera.snapPoint(base) + (world - base));
}

int drawScreenSprites(Scene& scene, const PixelCamera& camera, const Canvas2D& renderer) {
    int drawn = 0;
    Registry& reg = scene.registry;
    reg.each<ScreenSprite, Transform>([&](EntityId e, ScreenSprite& s, Transform&) {
        if (!s.visible) return;
        const ScreenAnchor a = camera.anchor(screenSpriteAnchor(scene, camera, e, s.snap), s.density, s.scaleWithZoom);
        if (!a.inFront) return;
        const glm::vec2 size = s.size * a.scale;
        const glm::vec2 at = a.at - s.pivot * size;
        if (s.texture) renderer.drawImage(s.texture, at.x, at.y, size.x, size.y, {0.0f, 0.0f, 1.0f, 1.0f}, s.colour);
        else renderer.drawRect(at.x, at.y, size.x, size.y, s.colour);
        ++drawn;
    });
    return drawn;
}

} // namespace dangine::pixelcam
