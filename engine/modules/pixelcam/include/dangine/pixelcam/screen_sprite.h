#pragma once
// Things drawn on the screen layer at a point in the world (docs/engine/pixelcam.md): a bar over a
// head, a speech bubble, a marker. They are not in the world (not in the low-res frame, never
// upscaled) but follow it: their place comes from the world through the pixel camera, on its texel
// grid so they step with the world's sprites, and they grow and shrink with the zoom like the
// world's pixel art, at their own resolution.
//
// An entity with a ScreenSprite and a Transform is drawn by drawScreenSprites where its Transform
// is shown this frame (blended between ticks, through its parents): parent it to what it follows
// (scene_node.h), its Transform the offset (above the head). Drawing by hand: PixelCamera::anchor.
#include <dangine/registry.h>
#include <dangine/renderer.h>

#include <glm/glm.hpp>

namespace dangine {
struct Scene;
}

namespace dangine::pixelcam {

class PixelCamera;

struct ScreenSprite {
    TextureHandle texture = 0;   // 0: a filled rectangle in `colour`
    glm::vec2 size{16.0f, 16.0f}; // in its own pixels (the texture's, for a picture)
    float density = 1.0f;        // its pixels per world texel: 2 is twice the world's resolution
    bool scaleWithZoom = true;   // false: always the size it has at zoom 0
    glm::vec2 pivot{0.5f, 1.0f}; // which point of it sits on the anchor (0..1 from the top left): bottom centre
    glm::vec4 colour{1.0f};      // the rectangle's colour, or the picture's tint
    bool snap = true;            // on the camera's texel grid, stepping with its parent's sprite (screenSpriteAnchor)
    bool visible = true;
};

// Every visible ScreenSprite, onto the screen layer: call between PixelCamera::beginScreenUI and
// endScreenUI, after this frame's view(). Returns how many were drawn.
int drawScreenSprites(Scene& scene, const PixelCamera& camera, Renderer& renderer);

// The world point a ScreenSprite on `e` is drawn at this frame. Snapping, it is the parent's drawn
// point on the texel grid (PixelCamera::snapPoint, as its sprite is drawn) plus the offset rounded to
// whole texels: it moves one texel of the picture at a time, always with its parent, never a texel
// off it.
glm::vec3 screenSpriteAnchor(const Scene& scene, const PixelCamera& camera, EntityId e, bool snap = true);

} // namespace dangine::pixelcam
