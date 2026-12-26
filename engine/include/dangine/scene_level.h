#pragma once
// Scene levels: a level whose geometry is a Blender export (a `.glb`, docs/design/BLENDER.md). These are
// the pure parts: reading the export's contract (areas, portals, collision meshes) out of a GltfModel,
// its collision, its area graph and where a point is in it. Loading such a level (levels.h, a level file
// with "scene") builds on them.
//
// The contract, as the exporter writes it:
//   - areas: nodes with extras {"dg_area": "<id>"} (named AREA_<id>); everything under one is its;
//   - portals: meshes with extras {"dg_portal": ["a", "b"]}: one planar convex polygon each, not drawn,
//     no collision;
//   - collision: meshes with extras {"dg_collision": true} (named <name>_col), not drawn. An area with
//     none collides with its drawn meshes, less those with the custom property dg_nocollide.
#include <dangine/areas.h>
#include <dangine/gltf_model.h>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace dangine {

class CollisionWorld;

struct SceneArea {
    std::string id;              // from dg_area ("hall")
    int node = -1;               // its node in the model
    std::vector<int> render;     // nodes with triangles that are drawn
    std::vector<int> collision;  // nodes it collides with: its _col meshes, else its drawn ones (less dg_nocollide)
    bool collisionMeshes = false; // it has _col meshes
    nlohmann::json extras;       // the area node's extras (dg_area, dg_ambient, ...)
    AreaBounds bounds;           // over its drawn and collision triangles
};

struct ScenePortal {
    int node = -1;
    int areas[2] = {-1, -1};        // indices into SceneLayout::areas, in the name's order
    std::vector<glm::vec3> polygon; // its outline: the mesh's corners, in order around its centre
};

struct SceneLayout {
    std::vector<SceneArea> areas;     // in node order
    std::vector<ScenePortal> portals; // those joining two known areas
    std::vector<std::string> warnings; // what was left out and why (a portal to an unknown area, a mesh in no area)
    int find(const std::string& id) const; // area index by id, -1 if absent
};

// Reads the areas, portals and collision meshes of an exported scene.
SceneLayout readSceneLayout(const GltfModel& model);

// Every area's collision as one triangle mesh (CollisionWorld::addTriangleMesh) with its area index
// (RayHit::area). `tag` as for boxes. Returns the triangles added.
std::size_t addSceneCollision(CollisionWorld& world, const GltfModel& model, const SceneLayout& layout, int tag = 0);

// The area graph of a scene level: one area per SceneArea (same index, no tiles, its bounds) and the
// portals between them. Its `locate` is left empty: set it to a sceneAreaAt over the level's collision.
AreaGraph sceneAreaGraph(const SceneLayout& layout);

// The area holding `position` in a scene level: the area of the first collision triangle straight below
// it (from 0.5 m above, through solids that belong to no area) when the point is no higher than that area's
// top, else the smallest area whose bounds hold it. -1 if none.
int sceneAreaAt(const CollisionWorld& world, const AreaGraph& graph, const glm::vec3& position);

} // namespace dangine
