#pragma once
// Static scenes from glTF 2.0, the format Blender exports cave levels in (docs/design/BLENDER.md): a node
// tree whose meshes, materials and embedded base-colour images are loaded into CPU data. Built on cgltf.
// Reads `.glb` and `.gltf` (a `.gltf`'s buffers may be data URIs or files next to it; images must be
// embedded in buffer views, as in a `.glb`). Skins, animations, cameras and lights are ignored: Blockbench
// stays the rig path and the level editor owns lights. A file that requires an extension fails, naming it.
//
// Mesh parts are baked into scene space (each node's world transform applied, normals included), one
// part per material. The callers merge a level's geometry per area, build collision from it and cull it
// against portals, all in scene space, so baking here saves each of them a pass; this matches the OBJ
// loader, whose parts are in the file's own space. The node's local and world matrices stay available.
// Units and axes are the file's: Blender exports metres with +Y up, the engine's convention. glTF's UV
// origin is the image's top-left, which is also the engine's, so UVs are not flipped.
//
// Thread-safe: parsing and loading touch no GL and no shared state, so they can run in a job's prepare
// on a worker (see jobs.h); upload the parts and images on the main thread.
#include <dangine/image.h>
#include <dangine/renderer.h>

#include <glm/mat4x4.hpp>
#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace dangine {

// The base-colour image, decoded to RGBA (stb_image: PNG, TGA or BMP).
struct GltfImage {
    std::string name;
    ImageData pixels;
};

struct GltfMaterial {
    std::string name;
    glm::vec4 baseColor{1.0f}; // base-colour factor, multiplied with the image and the vertex colours
    int image = -1;            // index into GltfModel::images; -1 for none
};

// One material's triangles of a node's mesh, in scene space. Vertex colours (COLOR_0) are copied into
// Vertex::color; without them the colour is white.
struct GltfPart {
    MeshData mesh;
    int material = -1; // index into GltfModel::materials; -1 for none
};

struct GltfNode {
    std::string name;
    int parent = -1; // index into GltfModel::nodes; -1 for a root
    std::vector<int> children;
    glm::mat4 local{1.0f}, world{1.0f};
    int mesh = -1;         // the glTF mesh index (shared meshes keep one index); -1 for none
    nlohmann::json extras; // the node's extras (an empty object when it has none), e.g. {"dg_area": "hall"}
    std::vector<GltfPart> parts; // the mesh's triangles, baked with `world`
};

// A loaded scene: nodes, materials and images in file order (a parent may come after its children).
// The bounds cover every node's parts.
struct GltfModel {
    std::vector<GltfNode> nodes;
    std::vector<GltfMaterial> materials;
    std::vector<GltfImage> images;
    int meshCount = 0; // glTF meshes in the file
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};

    int find(const std::string& nodeName) const; // node index by name, -1 if absent
    std::size_t triangleCount() const;           // over every node's parts (portals and collision included)
};

// `bytes`: the file's contents (`.glb` or `.gltf`). `path` locates a `.gltf`'s external buffers (may be
// empty for a `.glb`).
bool parseGltfModel(const std::string& bytes, const std::string& path, GltfModel& out, std::string& error);
// Loads `relativePath` (relative to the executable).
bool loadGltfModel(const std::string& relativePath, GltfModel& out, std::string& error);

} // namespace dangine
