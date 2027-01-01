#pragma once
// Reference looks (docs/editor/mockup.md): what a game's things look like at their in-game size, for
// things that are not prefabs (its agents' sprite sheets, its projectiles), as PrefabLooks (prefabs.h).
// The studio's Mockup tab sets them beside a design for comparison, with the prefabs' own looks. The
// game registers them (its onInit); the engine draws them and knows nothing of what they are.
//
//   registerLookReference("Projectiles", "bullet", [](Renderer& r) { PrefabLook l; ...; return l; });
//
// A reference that lives (an agent turning to the camera) also gives `spawn`: the Mockup then makes it
// a real entity in its own little Scene, and the game's tick (setLookReferenceTick) runs that scene's
// systems each frame of the view; its look still sizes its place in the row.
#include <dangine/entity.h>
#include <dangine/prefabs.h>

#include <glm/vec3.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

class Renderer;
struct Camera;
struct Scene;

// Makes the reference's entity in `scene` (scene.renderer is set) standing at `at`, turned `yawDeg`;
// kNoEntity when it cannot. Destroying the entity it returns removes all it made.
using LookSpawn = std::function<EntityId(Scene& scene, glm::vec3 at, float yawDeg)>;
// The game's systems over what its spawns made (animation, facing the camera), once a frame before the
// scene is drawn through `camera`.
using LookTick = std::function<void(Scene& scene, float dt, const Camera& camera)>;
// What the Mockup changed on a reference brought in as a part: the part's scale, which started as the
// look's model part's `size` (a gun's scale, say).
struct LookEdit {
    glm::vec3 scale{1.0f};
};
// Writes the edit into the game's data, in the game's `scene`; `message` says what changed or why not.
using LookApply = std::function<bool(Scene& game, const LookEdit& edit, std::string& message)>;

struct LookReference {
    std::string folder; // the Mockup's References list groups by it ("Agents", "Projectiles")
    std::string name;
    std::function<PrefabLook(Renderer&)> look; // asked each time it is drawn: follows the game's data
    LookSpawn spawn;                           // empty: drawn from its look, still
    LookApply apply;                           // empty: the Mockup cannot send changes back
};

// Adds one, or replaces the one of the same folder and name.
void registerLookReference(std::string folder, std::string name, std::function<PrefabLook(Renderer&)> look, LookSpawn spawn = {});
// Gives the registered reference `folder`/`name` its apply; false when there is none such.
bool setLookReferenceApply(std::string_view folder, std::string_view name, LookApply apply);
void setLookReferenceTick(LookTick tick);
const LookTick& lookReferenceTick();
// Drops every reference in `folder` (a game re-registering a list that changed).
void clearLookReferences(std::string_view folder);
const std::vector<LookReference>& lookReferences();
const LookReference* findLookReference(std::string_view folder, std::string_view name);

} // namespace dangine
