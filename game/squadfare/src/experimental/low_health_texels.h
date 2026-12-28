#pragma once
// EXPERIMENTAL (kept apart to integrate later): low health makes the world chunkier.
//
// From 50% of the player's health down to 0%, the pixel camera's density (pc_res_scale, what Y / H
// set) is multiplied from 1 down to sf_lowhp_floor (0.25: texels 4x bigger), instantly on each hit.
// Above 50% it is untouched. Y / H keep working: they set the density the effect multiplies. Only the
// world frame changes; the actor layer (the player and the agents) keeps its sprite texels.
// sf_lowhp_texels 0 turns it off (the density back to what Y / H set). Watch: sf_lowhp_k.

namespace dangine { struct Scene; }

namespace squadfare {

// Also the console command sf_hp <percent> (sets the player's health, to try it).
void registerLowHealthTexels(dangine::Scene& scene);
// Once a frame in play, after the zoom keys.
void lowHealthTexels(dangine::Scene& scene);

} // namespace squadfare
