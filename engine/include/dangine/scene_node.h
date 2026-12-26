#pragma once
// The scene graph: entities parented to entities. DANgine v1's SceneNode, on v2's entities: the
// node data is a component (SceneNode, registry.h) and systems still loop over components.
//
//   attachChild(scene, pivot, camera);        // the camera now moves with the pivot
//   worldPosition(scene, camera);             // its Transform is local to the pivot
//   detachChild(scene, pivot, camera);        // a root again; its Transform unchanged
//   scene.registry.destroy(pivot);            // destroys the camera too: the parent owns its children
//
// As in v1:
//   - attaching does not touch the child's Transform (it becomes relative to the new parent);
//   - the world transform is the parent's world transform times the local one, up to the root;
//   - a command reaches every node in a subtree whose category matches (onCommand);
//   - printSceneGraph shows the tree (the console's scene_graph command).
// Not from v1: per-node update and draw (systems do that), tree-walk collision (Jolt does that),
// removeWrecks (Registry::destroy is already deferred during each()).
#include <dangine/components.h>
#include <dangine/registry.h>

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace dangine {

struct Scene;
class Entity;

// Parents `child` to `parent` (detaching it from its old parent first). Its Transform is kept and is
// now relative to `parent`. Refused (false) if it would make a loop or either entity is not alive.
bool attachChild(Scene& scene, EntityId parent, EntityId child);
// Detaches `child` from `parent` and returns it, a root now; kNoEntity if it was not a child of parent.
EntityId detachChild(Scene& scene, EntityId parent, EntityId child);

// kNoEntity for a root.
EntityId parentOf(const Scene& scene, EntityId e);
// Empty for an entity without children.
const std::vector<EntityId>& childrenOf(const Scene& scene, EntityId e);
// Every entity with no parent, in creation order.
std::vector<EntityId> roots(const Scene& scene);

// The local transform (modelMatrix of its Transform; identity without one) times every parent's,
// up to the root.
glm::mat4 worldTransform(const Scene& scene, EntityId e);
glm::mat4 worldTransform(const Registry& reg, EntityId e);
glm::vec3 worldPosition(const Scene& scene, EntityId e);
// Its world pose as a Transform (position, yaw / pitch / roll, scale): the Transform itself for a root.
Transform worldPose(const Registry& reg, EntityId e);
// A matrix made by modelMatrix (translate, yaw, pitch, roll, scale) back into a Transform. Shears
// (non-uniform scale under a turned child) are not kept.
Transform poseFromMatrix(const glm::mat4& m);

unsigned categoryOf(const Scene& scene, EntityId e);
void setCategory(Scene& scene, EntityId e, unsigned category);

// v1's Command for nodes: `action` runs on every node of a subtree whose category has a bit of
// `category`.
struct NodeCommand {
    std::function<void(Entity, float dt)> action;
    unsigned category = 0;
};
// Runs `command` on `node` (if it matches) and on its children, depth first.
void onCommand(Scene& scene, EntityId node, const NodeCommand& command, float dt);
// The same over every root.
void onCommand(Scene& scene, const NodeCommand& command, float dt);

// The tree, one line per entity, indented by depth: id, kind (Name), category, local position.
std::string printSceneGraph(const Scene& scene);

} // namespace dangine
