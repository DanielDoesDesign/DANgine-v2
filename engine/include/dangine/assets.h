#pragma once
// Shared asset caches: textures, OBJ models, Blockbench rigs and animation libraries, each loaded
// once by path and kept for the session (levels reload; assets stay). A path that failed to load is
// remembered, so it logs one error rather than one per use. Lives in the Scene (scene.h).
#include <dangine/anim.h>
#include <dangine/bbmodel.h>
#include <dangine/image.h>
#include <dangine/jobs.h>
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

// A model read from disk but not on the GPU yet: what prepareModel makes on a worker thread.
struct PreparedModel {
    ObjModel obj;
    std::vector<MeshData> shaded;    // per part: the face shading baked into the vertex colours
    std::vector<ImageData> textures; // per part: decoded (empty: none)
    std::string error;               // set when reading failed
    double ms = 0.0;                 // time spent reading
};

// Reads an OBJ model (or a MagicaVoxel .vox, by its extension), shades its parts and decodes their
// textures. Thread-safe: no GL, no logging (the error is in the result).
PreparedModel prepareModel(const std::string& path);
// Main thread: uploads a prepared model's meshes and textures. False (logged) if reading had failed.
bool commitModel(Renderer& r, const std::string& path, PreparedModel& prepared, ModelAsset& out);
// Both on the calling thread: reads and uploads (face-shaded vertex colours for moving instances).
bool loadModelAsset(Renderer& r, const std::string& path, ModelAsset& out);

struct AssetCache {
    // Textures by path, loaded once.
    TextureHandle texture(Renderer& r, const std::string& path);
    std::map<std::string, TextureHandle> textures;
    // Models by path, loaded once and kept (ModelVisual points into the map). nullptr if it fails.
    const ModelAsset* model(Renderer& r, const std::string& path);
    // The same without the wait: the model when it is loaded; else nullptr, and the first call starts
    // it on a worker thread (jobs.h: read and decode there, upload on the main thread in the frame's
    // commit budget). Ask again in later frames. model() on a path still on its way loads it at once.
    // Destroying the cache (a level's Scene going) cancels the loads still on their way.
    const ModelAsset* modelAsync(Renderer& r, const std::string& path);
    // On its way (modelAsync), not in `models` yet.
    bool modelPending(const std::string& path) const { return modelJobs.contains(path); }
    std::map<std::string, ModelAsset> models;
    std::map<std::string, Job> modelJobs; // modelAsync's loads on their way
    AssetCache() = default;
    AssetCache(const AssetCache&) = delete; // its jobs point back at it
    AssetCache& operator=(const AssetCache&) = delete;
    ~AssetCache();
    // Rigs and animation libraries by path (rigs.h loadRig / loadAnimLibrary); an empty entry
    // remembers a path that failed. Shared pointers: copies of the cache share them.
    std::map<std::string, std::shared_ptr<RigAsset>> rigs;
    std::map<std::string, std::shared_ptr<ClipLibrary>> animLibraries;
    // Time spent reading models and textures from disk (and uploading them), all loads so far.
    double diskMs = 0.0;
    int diskLoads = 0;
};

} // namespace dangine
