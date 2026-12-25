#include "game_context.h"

namespace {

bool loadModel(dangine::Renderer& r, const std::string& path, ModelAsset& out) {
    std::string error;
    if (!dangine::loadObjModel(path, out.obj, error)) {
        dangine::log::error("sandbox: model {}: {}", path, error);
        return false;
    }
    for (const dangine::ModelPart& part : out.obj.parts) {
        // Shared mesh for moving instances: simple face shading (lit by a per-draw tint).
        dangine::MeshData mesh = part.mesh;
        for (dangine::Vertex& v : mesh.vertices) {
            const float s = v.normal.y > 0.5f ? 1.0f : v.normal.y < -0.5f ? 0.5f : std::abs(v.normal.x) > 0.5f ? 0.85f : 0.72f;
            v.color = glm::vec4(s, s, s, 1.0f);
        }
        out.meshes.push_back(r.createMesh(mesh));
        out.textures.push_back(part.texture.empty() ? 0 : dangine::loadTexture(r, part.texture));
    }
    return true;
}

} // namespace

const ModelAsset* SandboxAssets::model(dangine::Renderer& r, const std::string& path) {
    if (auto it = models.find(path); it != models.end()) return it->second.meshes.empty() ? nullptr : &it->second;
    const auto t0 = std::chrono::steady_clock::now();
    ModelAsset& m = models[path];
    if (!loadModel(r, path, m)) m = {}; // remembered as missing: one error, not one per spawn
    diskMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++diskLoads;
    return m.meshes.empty() ? nullptr : &m;
}

dangine::TextureHandle SandboxAssets::texture(dangine::Renderer& r, const std::string& path) {
    auto it = cache.find(path);
    if (it != cache.end()) return it->second;
    const auto t0 = std::chrono::steady_clock::now();
    const dangine::TextureHandle t = dangine::loadTexture(r, path);
    diskMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++diskLoads;
    cache[path] = t;
    return t;
}

bool SandboxAssets::load(dangine::Renderer& r) {
    stairsUp = texture(r, "assets/textures/stairs_up.png");
    grass = texture(r, "assets/textures/grass.png");
    torch = dangine::loadTexture(r, "assets/textures/torch.png");
    const bool models = loadModel(r, "assets/models/bb/chest.obj", chest) &&
                        loadModel(r, "assets/models/bb/chest_open.obj", chestOpen) && loadModel(r, "assets/models/slime.obj", slime) &&
                        loadModel(r, "assets/models/crypt.obj", crypt) && loadModel(r, "assets/models/house.obj", house) &&
                        loadModel(r, "assets/models/well.obj", well) && loadModel(r, "assets/models/stall.obj", stall);
    return torch && stairsUp && grass && models;
}
