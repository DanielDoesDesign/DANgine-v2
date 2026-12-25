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

// Mirrors scene.player into its entity (position, yaw) each update.
void playerSyncSystem(Scene& scene);

// Bodies move with character physics against the static collision world, kept out of the player's
// space by hand. A Squash stretches one by its vertical speed. Asleep ones hold still.
void bodySystem(Scene& scene, float dt);

// Walking into a Portal requests travel (scene.travel; the game applies it between updates). A
// Sealed portal refuses until its flag is in scene.flags, and says why (scene.say).
void portalSystem(Scene& scene, float dt);

// Sprites, models and rigs. The editor's marks (scene.highlight, scene.selectedEntity) tint their
// entity; scene.flashRed tints one red. With `cull` (area_cull.h), entities whose InArea it does not
// show are skipped. The nearest few lights make the haze glow.
void renderSystem(Scene& scene, Renderer& r, double time, const AreaCull* cull = nullptr);

// The editor's mark on a draw tint: `selected` warms it towards gold, `hovered` brightens it with a
// slow pulse. Neither: `c` exactly, so normal play looks the same.
glm::vec3 markTint(glm::vec3 c, bool selected, bool hovered, double time);

} // namespace dangine
