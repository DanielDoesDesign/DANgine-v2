#pragma once
// Prefab looks (PrefabRegistry::look, prefabs.h) as meshes ready to draw: what the editor's ghost
// draws under the cursor, and what its thumbnails render (the same list, so a thumbnail is the
// ghost's picture). Nothing is spawned: a look is data, turned straight into meshes and matrices.
#include <dangine/prefabs.h>
#include <dangine/renderer.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <string_view>
#include <vector>

namespace dangine {

struct AssetCache;

// One mesh of a look, in the prefab's own space (yaw 0, its feet at the origin).
struct LookMesh {
    MeshHandle mesh = 0;
    TextureHandle texture = 0; // a model part's or a sprite's (0: its vertex colours)
    glm::vec3 colour{1.0f};    // multiplies it
    glm::mat4 local{1.0f};
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f}; // the mesh's own (before `local`)
};

// The look's meshes: models and textures through `assets` (loaded once), shapes and the game's meshes
// uploaded once, a sprite as an upright textured card (whole texture; left out with `spritesAsCards`
// false, for a view that draws them as sprites: lookSprites), a lamp as a small ball in its colour.
std::vector<LookMesh> lookMeshes(Renderer& r, AssetCache& assets, const PrefabLook& look, bool spritesAsCards = true);

// A look's sprite parts as the game draws them: Renderer::sprites().drawSprite(texture, at + offset,
// size, uv, colour, {facing, lift}).
struct LookSprite {
    TextureHandle texture = 0;
    glm::vec3 offset{0.0f}; // from the feet, in the look's space (yaw 0)
    glm::vec2 size{1.0f};
    glm::vec4 uv{0.0f, 0.0f, 1.0f, 1.0f};
    glm::vec3 colour{1.0f};
    SpriteFacing facing = SpriteFacing::Upright;
    float lift = 0.0f;
    float depthOffset = 0.0f;
};
std::vector<LookSprite> lookSprites(Renderer& r, AssetCache& assets, const PrefabLook& look);
// The prefab's look as meshes; a small box for a prefab that does not say (`said` false then).
std::vector<LookMesh> prefabMeshes(Renderer& r, AssetCache& assets, const PrefabRegistry& prefabs, std::string_view kind, bool* said = nullptr);

} // namespace dangine
