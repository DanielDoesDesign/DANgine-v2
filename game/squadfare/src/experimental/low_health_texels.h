#pragma once
// EXPERIMENTAL (kept apart to integrate later): low health makes the world chunkier.
//
// From 60% of the player's health (sf_lowhp_start) down to 0%, the world's shown lines fall from what
// Y / H set to sf_lowhp_lines (20) on a curve (t^2: the first hits show most), through the pixel
// camera's density (pc_res_scale), instantly on each hit; on the same curve the contrast (the engine's
// r_contrast, world and smooth sprites) rises from 1 to sf_lowhp_contrast (4). Above 60% it is untouched. Y / H keep working: they set the density the effect multiplies. Only the
// world frame changes; the smooth sprites stage (the player and the agents) keeps its sprite texels.
// sf_lowhp_texels 0 turns it off (the density back to what Y / H set). Watch: sf_lowhp_k.

namespace dangine { struct Scene; }
namespace dangine::pixelcam { class PixelCamera; }

namespace squadfare {

// Also the console command sf_hp <percent> (sets the player's health, to try it).
void registerLowHealthTexels(dangine::Scene& scene);
// Once a frame in play, after the zoom keys.
void lowHealthTexels(dangine::Scene& scene, const dangine::pixelcam::PixelCamera& camera);

} // namespace squadfare
