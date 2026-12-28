#pragma once
// The engine's systems over the core components (components.h): free functions over a Scene.
#include <dangine/components.h>
#include <dangine/scene.h>

#include <glm/mat4x4.hpp>

namespace dangine {

struct AreaCull;
class Renderer;

// A Transform as a model matrix: translate, yaw (about +y), pitch (x), roll (z), then scale.
glm::mat4 modelMatrix(const Transform& t);

// Collects LightSource entities into scene.world.lighting (ambient from the map; the sun the level
// set is kept) and bakes it onto static sprites (LitTint) and static models (per-instance meshes).
// Anything with a Body moves, so it is left to sample its light as it goes.
void lightingSystem(Scene& scene);

// At the start of each tick, before anything moves: every entity with a Body or a PrevPose (a camera
// moved in ticks) notes where it stands, so frames between ticks draw it part way (frameAlpha). The
// engine's game host calls it.
void poseSnapshotSystem(Scene& scene);

// The Transform as drawn this frame, in the world: blended from its PrevPose by frameAlpha() (unchanged
// without one); for a parented entity (scene_node.h), composed with its parents' shown poses.
Transform shownTransform(const Registry& reg, EntityId e, const Transform& t);

// Mirrors scene.player into its entity (position, yaw) each update.
void playerSyncSystem(Scene& scene);

// Bodies move with character physics against the static collision world, kept out of the player's
// space by hand. A Squash stretches one by its vertical speed. Asleep ones hold still.
void bodySystem(Scene& scene, float dt);

// Puts the audio listener (audio().setListener) at the first AudioListener entity, else at the drawn
// camera. The game host calls it each frame after the scene is drawn (scene.drawnCamera is this frame's).
void audioListenerSystem(Scene& scene);

// Walking into a Portal requests travel (scene.travel; the game applies it between updates). A
// Sealed portal refuses until its flag is in scene.flags, and says why (scene.say).
void portalSystem(Scene& scene, float dt);

// Starts a hit flash on `e`: drawn white for `seconds` (adds a Flash, or restarts it).
void flash(Scene& scene, EntityId e, float seconds = 0.15f);
// Counts every Flash down; a finished one stays at 0 (drawn normally).
void flashSystem(Scene& scene, float dt);

// Sprites, models and rigs. The editor's marks (scene.highlight, scene.selectedEntity) tint their
// entity; scene.flashRed tints one red; a Flash draws a sprite white; a BlobShadow puts a dark
// disc on the ground under its entity. With `cull` (area_cull.h), entities whose InArea it does not
// show are skipped. The nearest few lights make the haze glow.
void renderSystem(Scene& scene, Renderer& r, double time, const AreaCull* cull = nullptr);

// The whole level from `camera`: sky, fog (r_haze off: distance fog only), the level meshes (minus
// areas out of sight, and with r_cull those outside the view; the editor's block marks tinted) and
// renderSystem. `cull` gets this frame's area culling (off while `editing`: the editor
// sees every area). Returns the meshes drawn and skipped outside the view (also kept in the Scene).
struct LevelDrawStats {
    int drawn = 0, culled = 0;
};
LevelDrawStats drawLevel(Scene& scene, Renderer& r, const Camera& camera, double time, AreaCull& cull, bool editing);

// The editor's mark on a draw tint: `selected` warms it towards gold, `hovered` brightens it with a
// slow pulse. Neither: `c` exactly, so normal play looks the same.
glm::vec3 markTint(glm::vec3 c, bool selected, bool hovered, double time);

} // namespace dangine
