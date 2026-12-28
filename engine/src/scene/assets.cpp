#include <dangine/assets.h>

#include <dangine/log.h>

#include <chrono>
#include <cmath>

namespace dangine {

bool loadModelAsset(Renderer& r, const std::string& path, ModelAsset& out) {
    std::string error;
    const bool vox = path.size() > 4 && path.compare(path.size() - 4, 4, ".vox") == 0;
    if (!(vox ? loadVoxModel(path, out.obj, error) : loadObjModel(path, out.obj, error))) {
        log::error("model {}: {}", path, error);
        return false;
    }
    for (const ModelPart& part : out.obj.parts) {
        // Shared mesh for moving instances: simple face shading (lit by a per-draw tint).
        MeshData mesh = part.mesh;
        for (Vertex& v : mesh.vertices) {
            const float s = v.normal.y > 0.5f ? 1.0f : v.normal.y < -0.5f ? 0.5f : std::abs(v.normal.x) > 0.5f ? 0.85f : 0.72f;
            v.color *= glm::vec4(s, s, s, 1.0f); // on the vertex colour (a .vox's palette; white from an OBJ)
        }
        out.meshes.push_back(r.createMesh(mesh));
        out.litMeshes.push_back(r.createMesh(part.mesh)); // lit by the renderer: the sun on its normals
        out.textures.push_back(part.texture.empty() ? 0 : loadTexture(r, part.texture));
    }
    return true;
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
