#pragma once
// Blockout shapes for prototyping levels: plain textured boxes and ramps listed in the level
// JSON (key "blocks"), drawn as level statics with colliders. Works in grid and terrain levels.
//
//   "blocks": [ { "shape": "box" | "ramp",
//                 "pos":  [x, y, z],   centre of the base, metres, world space
//                 "size": [w, h, d],   along the block's local x, y, z
//                 "yaw":  degrees,     optional (0); turns the block like an entity (+ = towards -X)
//                 "pitch", "roll": degrees, optional (0); tilts it after the yaw, about its local x then z
//                 "tex":  "wall" | "floor" | "ceiling" | "assets/textures/....png" } ]
//                                       optional; default the blockout dev texture. The surface names
//                                       pick the grid level's texture at the block's tile.
//
// Ramp convention: at yaw 0 a ramp rises towards -Z (north, the yaw-0 forward). Its low edge
// (height 0) is the +Z face, its high edge (height h) is the -Z face, which is a full-height
// vertical back wall; the sides are right triangles. So "walk forward up the ramp" = the
// ramp's yaw is your view yaw.
#include <dangine/scene.h>

#include <nlohmann/json_fwd.hpp>

namespace dangine {

// Replaces the level's blocks (meshes in scene.world.view.statics flagged `block`, colliders tagged in
// scene.world.collision) with `blocks`, leaving the rest of the level alone: the level loader calls it
// once the geometry and lighting exist, the editor after each edit. clearLevel frees them with
// the other statics.
void rebuildBlocks(Scene& scene, const nlohmann::json& blocks);

// The first of `blocks` that the ray origin + t * dir (dir unit length, t <= maxDist) meets, by its
// exact solid (a ramp by its slope, a turned box by its turned faces): its index, with `hit` set;
// -1 when none. Blocks the origin is inside are skipped.
int raycastBlocks(const nlohmann::json& blocks, const glm::vec3& origin, const glm::vec3& dir, float maxDist,
                  RayHit& hit);

} // namespace dangine
