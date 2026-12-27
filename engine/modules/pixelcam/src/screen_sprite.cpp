#include <dangine/pixelcam/screen_sprite.h>

#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/scene.h>

namespace dangine::pixelcam {

int drawScreenSprites(Scene& scene, const PixelCamera& camera, Renderer& renderer) {
    int drawn = 0;
    Registry& reg = scene.registry;
    reg.each<ScreenSprite, Transform>([&](EntityId e, ScreenSprite& s, Transform& t) {
        if (!s.visible) return;
        const glm::vec3 world = shownTransform(reg, e, t).position; // where it is drawn this frame
        const ScreenAnchor a = camera.anchor(world, s.density, s.scaleWithZoom);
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
