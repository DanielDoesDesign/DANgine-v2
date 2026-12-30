#include "ui/overlays/overlay_zoom.h"

#include "ui/ui_tuning.h"

#include <dangine/cvar.h>

#include <algorithm>
#include <cmath>

namespace squadfare {

using namespace dangine;

namespace {
CVar* g_zoom = nullptr;

// The view's scale over zoom 0's: below 1 zoomed out.
float zoomRatio(const pixelcam::PixelCamera& camera) {
    const float base = camera.anchor(glm::vec3(0.0f), 1.0f, false).scale, now = camera.anchor(glm::vec3(0.0f), 1.0f, true).scale;
    return base > 0.0f ? now / base : 1.0f;
}
} // namespace

void registerOverlayZoom() {
    if (g_zoom) return;
    g_zoom = cvars().add("sf_overlay_zoom", "1",
                         "Squadfare: the world's overlays (health bars, prompts, damage numbers, the tracker) scale with the camera's zoom, text too; 0 keeps their zoom-0 size");
}

float overlayFade(const pixelcam::PixelCamera& camera) {
    const float full = uiTuning("overlay_fade_full", 0.65f), gone = uiTuning("overlay_fade_gone", 0.5f); // ui/ui_tuning.h
    const float ratio = zoomRatio(camera);
    if (full <= gone) return ratio >= full ? 1.0f : 0.0f;
    return std::clamp((ratio - gone) / (full - gone), 0.0f, 1.0f);
}

bool overlayZoom() { return !g_zoom || g_zoom->asBool(); }

pixelcam::ScreenAnchor overlayAnchor(const pixelcam::PixelCamera& camera, const glm::vec3& world, float density) {
    return camera.anchor(world, density, overlayZoom());
}

float overlayZoomScale(const pixelcam::PixelCamera& camera, const pixelcam::ScreenAnchor& a, float density) {
    if (!overlayZoom()) return 1.0f;
    const float base = camera.anchor(glm::vec3(0.0f), density, false).scale; // the scale at zoom 0 (the same anywhere)
    return base > 0.0f ? a.scale / base : 1.0f;
}

float overlayTextScale(const pixelcam::PixelCamera& camera, const pixelcam::ScreenAnchor& a, float density) {
    if (!overlayZoom()) return 1.0f;
    return std::max(std::round(overlayZoomScale(camera, a, density) * 2.0f) * 0.5f, 0.5f);
}

} // namespace squadfare
