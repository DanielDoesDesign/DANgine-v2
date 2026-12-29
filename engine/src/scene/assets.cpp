#include <dangine/assets.h>

#include <dangine/jobs.h>
#include <dangine/log.h>

#include <chrono>
#include <cmath>

namespace dangine {

PreparedModel prepareModel(const std::string& path) {
    const auto t0 = std::chrono::steady_clock::now();
    PreparedModel p;
    const bool vox = path.size() > 4 && path.compare(path.size() - 4, 4, ".vox") == 0;
    if (!(vox ? loadVoxModel(path, p.obj, p.error) : loadObjModel(path, p.obj, p.error))) {
        if (p.error.empty()) p.error = "could not be read";
        return p;
    }
    for (const ModelPart& part : p.obj.parts) {
        // Shared mesh for moving instances: simple face shading (lit by a per-draw tint).
        MeshData mesh = part.mesh;
        for (Vertex& v : mesh.vertices) {
            const float s = v.normal.y > 0.5f ? 1.0f : v.normal.y < -0.5f ? 0.5f : std::abs(v.normal.x) > 0.5f ? 0.85f : 0.72f;
            v.color *= glm::vec4(s, s, s, 1.0f); // on the vertex colour (a .vox's palette; white from an OBJ)
        }
        p.shaded.push_back(std::move(mesh));
        p.textures.push_back(part.texture.empty() ? ImageData{} : decodeImage(part.texture));
    }
    p.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return p;
}

bool commitModel(Renderer& r, const std::string& path, PreparedModel& p, ModelAsset& out) {
    if (!p.error.empty()) {
        log::error("model {}: {}", path, p.error);
        return false;
    }
    out.obj = std::move(p.obj);
    for (std::size_t i = 0; i < out.obj.parts.size(); ++i) {
        out.meshes.push_back(r.createMesh(p.shaded[i]));
        out.litMeshes.push_back(r.createMesh(out.obj.parts[i].mesh)); // lit by the renderer: the sun on its normals
        out.textures.push_back(p.textures[i].valid() ? uploadImage(r, p.textures[i], out.obj.parts[i].texture) : 0);
    }
    return true;
}

bool loadModelAsset(Renderer& r, const std::string& path, ModelAsset& out) {
    PreparedModel p = prepareModel(path);
    return commitModel(r, path, p, out);
}


const ModelAsset* AssetCache::model(Renderer& r, const std::string& path) {
    if (auto it = models.find(path); it != models.end()) return it->second.meshes.empty() ? nullptr : &it->second;
    const auto t0 = std::chrono::steady_clock::now();
    ModelAsset& m = models[path];
    if (!loadModelAsset(r, path, m)) m = {}; // remembered as missing: one error, not one per spawn
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (!m.meshes.empty()) log::Channel{"assets"}.info("model {} ({} parts) in {:.1f} ms", path, m.meshes.size(), ms);
    diskMs += ms;
    ++diskLoads;
    return m.meshes.empty() ? nullptr : &m;
}

AssetCache::~AssetCache() {
    for (auto& [path, job] : modelJobs) job.cancel(); // their commits would write into this cache
}

const ModelAsset* AssetCache::modelAsync(Renderer& r, const std::string& path) {
    if (auto it = models.find(path); it != models.end()) return it->second.meshes.empty() ? nullptr : &it->second;
    if (modelJobs.contains(path)) return nullptr; // on its way
    modelJobs[path] = jobs().submit(0.0f, [path] { return prepareModel(path); },
                  [this, &r, path](PreparedModel& p) {
                      modelJobs.erase(path);
                      if (models.contains(path)) return; // model() loaded it meanwhile
                      const auto t0 = std::chrono::steady_clock::now();
                      ModelAsset& m = models[path];
                      if (!commitModel(r, path, p, m)) m = {};
                      const double upload = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                      if (!m.meshes.empty())
                          log::Channel{"assets"}.info("model {} ({} parts) read in {:.1f} ms on a worker, uploaded in {:.1f} ms", path,
                                                      m.meshes.size(), p.ms, upload);
                      diskMs += upload;
                      ++diskLoads;
                  });
    return nullptr;
}

TextureHandle AssetCache::texture(Renderer& r, const std::string& path) {
    auto it = textures.find(path);
    if (it != textures.end()) return it->second;
    const auto t0 = std::chrono::steady_clock::now();
    const TextureHandle t = loadTexture(r, path);
    diskMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++diskLoads;
    textures[path] = t;
    return t;
}

} // namespace dangine
