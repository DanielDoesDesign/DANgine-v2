#pragma once
// A test of the screen layer's world-anchored sprites (dangine_pixelcam's ScreenSprite): a small
// picture over the player's head at the world's resolution (a pixel a texel). It is not in the world: an
// entity parented to the player (the offset above the head) with a ScreenSprite, drawn on the
// screen layer, growing and shrinking with the zoom. sf_tracker shows or hides it (no key: H is the source's t_down); the HUD says
// which. Watches sf_tracker_on, sf_tracker_x / _y (its anchor on the canvas), sf_tracker_w (width).
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

namespace squadfare {

// The sf_tracker cvar and the watches; once, at init.
void registerPlayerTracker(dangine::Scene& scene, const dangine::pixelcam::PixelCamera& camera);
// With each player: its picture (made once) on an entity under the player.
void spawnPlayerTracker(dangine::Scene& scene, dangine::Renderer& renderer);
// H shows or hides it; once a frame.
void updatePlayerTracker(dangine::Scene& scene);
// Its line on the HUD (screen layer, canvas units).
void drawPlayerTrackerHud(const dangine::Canvas2D& hud, float x, float y);

} // namespace squadfare
