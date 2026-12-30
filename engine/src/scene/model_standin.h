#pragma once
// A model drawn as a smooth sprite (ModelVisual::smooth), for renderSystem: its baked stand-in sheet's
// frame while it stands upright and the camera looks down at the sheet's angle, else the model rendered
// live into a small picture of its own (a sub-viewport, A) at the world's texel size and drawn as a
// sprite. Either way the sprite goes to the smooth sprites stage (B2): where the model is while it
// moves, on the texels at rest (Scene::drawSnap), as the agents' sprites.
//
// Cvars: r_standin_tilt (degrees of pitch or roll past which the sheet gives way to the live picture),
// r_standin_debug (a tag over each: green SHEET, orange LIVE, white for half a second after it switched).
// Watches: r_standin_sheet, r_standin_live (models drawn each way last frame).
#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <functional>

namespace dangine {

// Draws model entity `e` (ModelVisual::smooth) as a smooth sprite. `shown` is where it is drawn this
// frame, `tint` the colour a sheet frame takes (the model's light), `moving` whether it moved since the
// last tick, and `drawModel` draws the model with a model matrix as renderSystem would (the live picture
// uses it). False: drawn neither way (no picture to put a smooth sprite on); draw the model as usual.
bool drawModelSmooth(Scene& scene, Renderer& r, EntityId e, const ModelVisual& m, const Transform& shown, const glm::vec4& tint,
                     bool moving, const std::function<void(const glm::mat4&)>& drawModel);

// Once a frame, before renderSystem's models (`time` its clock, seconds): counts reset, and the live
// pictures of models no longer drawn freed.
void beginModelStandIns(Renderer& r, double time);

} // namespace dangine
