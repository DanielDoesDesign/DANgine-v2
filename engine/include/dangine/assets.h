#pragma once
// Shared asset caches: textures, OBJ models, Blockbench rigs and animation libraries, each loaded
// once by path and kept for the session (levels reload; assets stay). A path that failed to load is
// remembered, so it logs one error rather than one per use. Lives in the Scene (scene.h).
#include <dangine/anim.h>
#include <dangine/bbmodel.h>
#include <dangine/model.h>
#include <dangine/renderer.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dangine {

// A loaded model: shared GPU meshes (unlit, for moving instances) plus textures.
struct ModelAsset {
    ObjModel obj;
    std::vector<MeshHandle> meshes;    // per part: a fixed face shading in the vertex colours, lit by a per-draw tint
    std::vector<MeshHandle> litMeshes; // per part: the plain vertex colours, for Renderer::drawMeshLit
    std::vector<TextureHandle> textures;
};

// A loaded Blockbench rig: the parsed Rig (bones, CPU meshes, its clips) plus one GPU mesh per part
// (unlit, tinted per draw like moving models) and one texture per rig texture.
struct RigAsset {
    Rig rig;
    std::vector<MeshHandle> meshes;      // per rig.parts
    std::vector<TextureHandle> textures; // per rig.textures (0 if it failed)
};

// Loads an OBJ model (or a MagicaVoxel .vox, by its extension) and uploads its parts (face-shaded vertex colours for moving instances).
// False (logged) if it fails.
bool loadModelAsset(Renderer& r, const std::string& path, ModelAsset& out);

struct AssetCache {
    // Textures by path, loaded once.
    TextureHandle texture(Renderer& r, const std::string& path);
    std::map<std::string, TextureHandle> textures;
    // Models by path, loaded once and kept (ModelVisual points into the map). nullptr if it fails.
    const ModelAsset* model(Renderer& r, const std::string& path);
    std::map<std::string, ModelAsset> models;
    // Rigs and animation libraries by path (rigs.h loadRig / loadAnimLibrary); an empty entry
    // remembers a path that failed. Shared pointers: copies of the cache share them.
    std::map<std::string, std::shared_ptr<RigAsset>> rigs;
    std::map<std::string, std::shared_ptr<ClipLibrary>> animLibraries;
    // Time spent reading models and textures from disk (and uploading them), all loads so far.
    double diskMs = 0.0;
    int diskLoads = 0;
};

} // namespace dangine
