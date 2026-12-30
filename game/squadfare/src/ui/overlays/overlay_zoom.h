#pragma once
// sf_overlay_zoom: whether the world's overlays (health bars, the interaction prompt, damage numbers,
// the player tracker: everything drawn on the overlays stage, under the HUD) grow and shrink with the
// camera's zoom, text included (on, the source's overlay_base scale_with_zoom), or keep the size they
// have at zoom 0 (off). A View panel toggle (editor/squadfare_editor.cpp).
//
// Zoomed far out they fade (whichever the toggle): fully shown while the view's scale is at least
// overlay_fade_full of zoom 0's, gone at overlay_fade_gone, linear between (the ui_tuning table: ui/ui_tuning.h).
#include <dangine/pixelcam/pixel_camera.h>

#include <glm/vec3.hpp>

namespace squadfare {

void registerOverlayZoom(); // the cvars; once, at init
bool overlayZoom();
// 1 shown .. 0 gone: the zoom-out fade, this frame.
float overlayFade(const dangine::pixelcam::PixelCamera& camera);

// The overlay's anchor at `world`, scaled as sf_overlay_zoom says.
dangine::pixelcam::ScreenAnchor overlayAnchor(const dangine::pixelcam::PixelCamera& camera, const glm::vec3& world, float density = 1.0f);
// How much bigger than at zoom 0 an overlay at `a` is drawn: 1 with sf_overlay_zoom off (a UI panel's scale).
float overlayZoomScale(const dangine::pixelcam::PixelCamera& camera, const dangine::pixelcam::ScreenAnchor& a, float density = 1.0f);
// The text size that goes with `a`: 1 at zoom 0 (or with sf_overlay_zoom off), in half steps so the
// pixel font stays crisp, never under a half.
float overlayTextScale(const dangine::pixelcam::PixelCamera& camera, const dangine::pixelcam::ScreenAnchor& a, float density = 1.0f);

} // namespace squadfare
