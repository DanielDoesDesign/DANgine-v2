#pragma once
// The source's zoom keys (TexelatedCamera.gd, project.godot), held:
//  - zoom_in T, zoom_out G: zoom_level_step (2) levels a second on pc_zoom (270 x 2^zoom lines, -2..1);
//  - t_up Y, t_down H: the internal resolution one line fewer / more a frame (pc_res_scale), the view
//    the same: chunkier or finer texels.
// Keys are bindings (sf_key_zoom_in, sf_key_zoom_out, sf_key_res_up, sf_key_res_down: game_keys.h).

namespace dangine::pixelcam {
class PixelCamera;
}

namespace squadfare {

void registerZoomKeys();
// padTaken: the controller's zoom buttons are another's this frame (a building's quick menu has the
// D-pad); the keyboard keys still zoom.
void zoomKeys(dangine::pixelcam::PixelCamera& camera, float dt, bool padTaken = false);

} // namespace squadfare
