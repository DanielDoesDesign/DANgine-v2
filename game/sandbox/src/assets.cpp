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

bool SandboxAssets::load(dangine::Renderer& r) {
    torch = dangine::loadTexture(r, "assets/textures/torch.png");
    barrel = dangine::loadTexture(r, "assets/textures/barrel.png");
    gem = dangine::loadTexture(r, "assets/textures/gem.png");
    const bool models = loadModel(r, "assets/models/chest.obj", chest) && loadModel(r, "assets/models/slime.obj", slime);
    return torch && barrel && gem && models;
}
