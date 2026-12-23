#pragma once
// Everything the sandbox's systems share: the registry, the level, shared assets and the
// player. Systems take this instead of reaching for globals.
#include "components.h"

#include <dangine/dangine.h>

#include <vector>

class Hud;
class Player;

// A loaded model: shared GPU meshes (unlit, for moving instances) plus textures.
struct ModelAsset {
    dangine::ObjModel obj;
    std::vector<dangine::MeshHandle> meshes;
    std::vector<dangine::TextureHandle> textures;
};

struct SandboxAssets {
    dangine::TextureHandle torch = 0, barrel = 0, gem = 0;
    ModelAsset chest, slime;
    bool load(dangine::Renderer& r);
};

struct GameContext {
    dangine::Registry registry;
    dangine::GridMap* map = nullptr;
    dangine::CollisionWorld* collision = nullptr;
    dangine::GridLighting lighting;
    SandboxAssets assets;
    dangine::Renderer* renderer = nullptr;
    Hud* hud = nullptr;
    Player* player = nullptr;
    dangine::Entity playerEntity = dangine::kNoEntity;
};
