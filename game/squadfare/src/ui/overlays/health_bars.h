#pragma once
// Health bars over things (Game/UI/Overlays: OverlayManager, overlay_base.gd, healthbar_overlay.gd,
// fed by each scene's HealthBarBroadcaster). The bar sits at the thing's HealthOverlayPosition
// marker (`lift` metres over its origin), always visible, on the screen layer at a world texel a
// pixel (overlay_base's scale_with_zoom), unsnapped (as unproject_unsnapped_position). It goes with
// the thing's death (health_removed).
//
// Three looks, the source's overlay scenes (bar and label offsets in texels from the marker):
//   Health    HealthOverlay.tscn: a 100 x 4 bar over the marker, "v / max" above its left part
//   Building  BuildingHealthOverlay.tscn: a 160 x 16 bar over the marker, "v / max" across it
//   Wave      WaveHealthOverlay.tscn: a 20 x 1 green bar on black, centred on the marker, no text
// Who has which: the mobs Wave (mob_visual_system.tscn, 0.5645 m); the buildings from their prefab files
// (assets/prefabs/buildings: HealthBar). The player and the AI agents have none (concept_player_visual
// has no broadcaster). Health and Building use Godot's default ProgressBar look (no theme set).
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <optional>
#include <string_view>

namespace squadfare {

enum class HealthBarStyle { Health, Building, Wave };
struct HealthBar {
    HealthBarStyle style = HealthBarStyle::Health;
    float lift = 0.0f; // metres over the origin (the HealthOverlayPosition marker)
};

// "health", "building", "wave"; nothing for anything else (no bar).
std::optional<HealthBarStyle> healthBarStyle(std::string_view name);

// Every living, shown HealthBar with a combat Health, onto the screen layer (between the pixel
// camera's beginScreenUI and endScreenUI), under the HUD; those off the canvas are skipped. Watch sf_health_bars: how many drew.
void registerHealthBars();
void drawHealthBars(const dangine::Canvas2D& r, dangine::Scene& scene, const dangine::pixelcam::PixelCamera& camera);

} // namespace squadfare
