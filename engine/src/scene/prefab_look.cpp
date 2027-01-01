#include <dangine/prefab_look.h>

#include <dangine/assets.h>
#include <dangine/primitive_prefabs.h>
#include <dangine/primitives.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <map>

namespace dangine {

namespace {

// A part's place in the prefab: moved (lifted), turned, tilted, scaled (Transform's order).
glm::mat4 partMatrix(const PrefabLook::Part& p, float lift, const glm::vec3& scale) {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), p.offset + glm::vec3(0.0f, lift, 0.0f));
    m = glm::rotate(m, glm::radians(p.yawDeg), {0.0f, 1.0f, 0.0f});
    m = glm::rotate(m, glm::radians(p.pitchDeg), {1.0f, 0.0f, 0.0f});
    return glm::scale(m, scale);
}

// An upright card 1 m square standing on y 0, facing +z and -z (both sides drawn), textured whole.
MeshData card() {
    MeshData m;
    const glm::vec2 uv[4] = {{0.0f, 1.0f}, {1.0f, 1.0f}, {1.0f, 0.0f}, {0.0f, 0.0f}};
    const glm::vec3 at[4] = {{-0.5f, 0.0f, 0.0f}, {0.5f, 0.0f, 0.0f}, {0.5f, 1.0f, 0.0f}, {-0.5f, 1.0f, 0.0f}};
    for (const float side : {1.0f, -1.0f})
        for (int i = 0; i < 4; ++i) m.vertices.push_back({at[i], {0.0f, 0.0f, side}, uv[i]});
    m.indices = {0, 1, 2, 0, 2, 3, 4, 6, 5, 4, 7, 6};
    return m;
}

// One upload per renderer of a mesh kept by key (the game's meshes by pointer, which it keeps alive).
const Draw3D& uploadOnce(Renderer& r, const void* key, const MeshData& mesh) {
    static Renderer* uploadedFor = nullptr;
    static std::map<const void*, Draw3D> uploaded;
    if (uploadedFor != &r) uploaded.clear(), uploadedFor = &r;
    auto it = uploaded.find(key);
    if (it == uploaded.end()) it = uploaded.emplace(key, prim::draw3D(r, mesh)).first;
    return it->second;
}

} // namespace

std::vector<LookSprite> lookSprites(Renderer& r, AssetCache& assets, const PrefabLook& look) {
    std::vector<LookSprite> out;
    for (const PrefabLook::Part& p : look.parts) {
        if (p.kind != PrefabLook::Kind::Sprite) continue;
        const TextureHandle tex = p.texture ? p.texture : p.path.empty() ? 0 : assets.texture(r, p.path);
        if (!tex) continue;
        out.push_back({tex, p.offset, {p.size.x, p.size.y}, p.uv, p.colour, p.faceCamera ? SpriteFacing::Camera : SpriteFacing::Upright, p.lift,
                       p.depthOffset});
    }
    return out;
}

std::vector<LookMesh> lookMeshes(Renderer& r, AssetCache& assets, const PrefabLook& look, bool spritesAsCards) {
    std::vector<LookMesh> out;
    for (const PrefabLook::Part& p : look.parts) {
        switch (p.kind) {
        case PrefabLook::Kind::Model: {
            const ModelAsset* m = p.path.empty() ? nullptr : assets.model(r, p.path);
            if (!m) break;
            const float lift = p.ground ? -m->obj.boundsMin.y * p.size.y : p.lift;
            const glm::mat4 local = partMatrix(p, lift, p.size);
            for (std::size_t i = 0; i < m->meshes.size(); ++i)
                out.push_back({m->meshes[i], i < m->textures.size() ? m->textures[i] : 0, p.colour, local, m->obj.boundsMin, m->obj.boundsMax});
            break;
        }
        case PrefabLook::Kind::Shape: {
            const Draw3D d = primitiveShape(r, p.shape, p.size);
            out.push_back({d.mesh, 0, p.colour, partMatrix(p, 0.0f, glm::vec3(1.0f)), d.boundsMin, d.boundsMax});
            break;
        }
        case PrefabLook::Kind::Mesh: {
            if (!p.mesh) break;
            const Draw3D& d = uploadOnce(r, p.mesh.get(), *p.mesh);
            out.push_back({d.mesh, 0, p.colour, partMatrix(p, 0.0f, p.size), d.boundsMin, d.boundsMax});
            break;
        }
        case PrefabLook::Kind::Sprite: {
            if (!spritesAsCards) break;
            static const MeshData unit = card();
            const TextureHandle tex = p.texture ? p.texture : p.path.empty() ? 0 : assets.texture(r, p.path);
            if (!tex) break;
            const Draw3D& d = uploadOnce(r, &unit, unit);
            out.push_back({d.mesh, tex, p.colour, partMatrix(p, p.lift, {p.size.x, p.size.y, 1.0f}), d.boundsMin, d.boundsMax});
            break;
        }
        case PrefabLook::Kind::Lamp: {
            static const MeshData ball = prim::sphere(0.25f, 0.5f);
            const Draw3D& d = uploadOnce(r, &ball, ball);
            out.push_back({d.mesh, 0, glm::min(p.colour, glm::vec3(1.0f)), partMatrix(p, 0.0f, glm::vec3(1.0f)), d.boundsMin, d.boundsMax});
            break;
        }
        }
    }
    return out;
}

std::vector<LookMesh> prefabMeshes(Renderer& r, AssetCache& assets, const PrefabRegistry& prefabs, std::string_view kind, bool* said) {
    std::vector<LookMesh> out = prefabs.look ? lookMeshes(r, assets, prefabs.look(kind)) : std::vector<LookMesh>{};
    if (said) *said = !out.empty();
    if (out.empty()) { // it does not say: a small box on its feet
        const Draw3D d = primitiveShape(r, "box", glm::vec3(0.5f));
        out.push_back({d.mesh, 0, glm::vec3(0.8f), glm::mat4(1.0f), d.boundsMin, d.boundsMax});
    }
    return out;
}

} // namespace dangine
