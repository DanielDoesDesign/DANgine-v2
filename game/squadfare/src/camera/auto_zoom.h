#pragma once
// The play camera's auto zoom (TexelatedCamera._compute_auto_zoom), on with sf_auto_zoom (the View
// panel's "Auto zoom"; off by default, as the source's auto_zoom_enabled). Two pulls, the larger wins:
//   - speed: the possessed agent's flat speed pulls the zoom back, up to auto_zoom_max_pullback (1
//     level) at auto_zoom_speed_scale (4 m/s);
//   - the aim: its aim spot (agents/weapon/aim_controller.h) is kept inside auto_zoom_padding (0.85) of
//     the half frame, so a gun with a long aim radius zooms out further (the source's secondary_target).
// The result snaps to auto_zoom_step (0.5 levels) and goes into pc_zoom; the pixel camera eases there.
// The zoom keys and the wheel keep working: they move the zoom underneath (manual_zoom_level), and the
// pulls are added on top of it. Turned off, the zoom goes back to that.
namespace dangine {
struct Scene;
class CVar;
}
namespace dangine::pixelcam {
class PixelCamera;
}

namespace squadfare {

class AutoZoom {
public:
    void init(); // sf_auto_zoom, the watch sf_auto_zoom_manual
    // Once a frame in play, after the zoom keys. `possessed`: someone is played (not the background
    // camera): else it lets go without touching pc_zoom.
    void update(dangine::Scene& scene, dangine::pixelcam::PixelCamera& camera, float dt, bool possessed);

private:
    dangine::CVar* on_ = nullptr;
    bool active_ = false;
    float manual_ = 0.0f;  // the zoom the keys set, under the pulls
    float written_ = 0.0f; // pc_zoom as this last set it (a change since: the keys, the wheel, the editor)
};

} // namespace squadfare
