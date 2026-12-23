#pragma once
// Static models from Wavefront OBJ (+ MTL), the format Blockbench exports: low-poly cuboids
// with pixel-art textures. Faces are triangulated, one mesh per material. UV v is flipped to
// the engine's convention (v = 0 is the image's top row). Units are whatever the file uses
// (Blockbench: 1 unit = 1 block = 16 model pixels).
#include <dangine/renderer.h>

#include <string>
#include <vector>

namespace dangine {

struct ModelPart {
    MeshData mesh;
    std::string texture; // path from the material's map_Kd, relative to the executable; may be empty
};

struct ObjModel {
    std::vector<ModelPart> parts;
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f};
};

// `objText` / `mtlText`: file contents. `baseDir` is prefixed to texture paths (with a trailing '/').
bool parseObjModel(const std::string& objText, const std::string& mtlText, const std::string& baseDir,
                   ObjModel& out, std::string& error);
// Loads `relativePath` and the first `mtllib` next to it.
bool loadObjModel(const std::string& relativePath, ObjModel& out, std::string& error);

} // namespace dangine
