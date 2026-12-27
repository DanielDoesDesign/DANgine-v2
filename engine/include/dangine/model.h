#pragma once
// Static models from Wavefront OBJ (+ MTL), the format Blockbench exports: low-poly cuboids
// with pixel-art textures. Faces are triangulated, one mesh per material. UV v is flipped to
// the engine's convention (v = 0 is the image's top row). Units are whatever the file uses
// (Blockbench: 1 unit = 1 block = 16 model pixels). MagicaVoxel .vox files load too (parseVoxModel).
// Thread-safe: parsing and loading touch no GL and no shared state, so they can run in a job's
// prepare on a worker (see jobs.h); upload the parts on the main thread.
#include <dangine/renderer.h>

#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// One material's mesh and its texture path.
struct ModelPart {
    MeshData mesh;
    std::string texture; // path from the material's map_Kd, relative to the executable; may be empty
};

// Bounds of one `o`/`g` object (Blockbench writes one per cube): handy as colliders.
struct ObjObject {
    std::string name;
    glm::vec3 boundsMin{1e30f}, boundsMax{-1e30f};
};

// A loaded model: parts per material, per-object bounds, overall bounds. Upload the parts with
// Renderer::createMesh.
struct ObjModel {
    std::vector<ModelPart> parts;
    std::vector<ObjObject> objects; // in file order; faces before any `o` go to an unnamed one
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};
};

// `objText` / `mtlText`: file contents. `baseDir` is prefixed to texture paths (with a trailing '/').
bool parseObjModel(const std::string& objText, const std::string& mtlText, const std::string& baseDir,
                   ObjModel& out, std::string& error);
// Loads `relativePath` and the first `mtllib` next to it.
bool loadObjModel(const std::string& relativePath, ObjModel& out, std::string& error);

// MagicaVoxel .vox (format 150/200): the first model's voxels, meshed with greedy faces (only the
// faces open to air, merged per colour), coloured by its palette (RGBA chunk; grey without one) in
// the vertex colours, no texture. Z-up becomes Y-up; the model stands on y = 0, centred on x and z,
// `voxelSize` metres a voxel (0.1: the size MagicaVoxel's own OBJ export gives).
inline constexpr float kVoxelSize = 0.1f;
bool parseVoxModel(std::string_view bytes, ObjModel& out, std::string& error, float voxelSize = kVoxelSize);
bool loadVoxModel(const std::string& relativePath, ObjModel& out, std::string& error, float voxelSize = kVoxelSize);

} // namespace dangine
