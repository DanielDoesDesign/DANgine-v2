#include "game_context.h"

bool SandboxAssets::load(dangine::Renderer& r, dangine::AssetCache& cache) {
    stairsUp = cache.texture(r, "assets/textures/stairs_up.png");
    grass = cache.texture(r, "assets/textures/grass.png");
    torch = dangine::loadTexture(r, "assets/textures/torch.png");
    const bool models = dangine::loadModelAsset(r, "assets/models/bb/chest.obj", chest) &&
                        dangine::loadModelAsset(r, "assets/models/bb/chest_open.obj", chestOpen) && dangine::loadModelAsset(r, "assets/models/slime.obj", slime) &&
                        dangine::loadModelAsset(r, "assets/models/crypt.obj", crypt) && dangine::loadModelAsset(r, "assets/models/house.obj", house) &&
                        dangine::loadModelAsset(r, "assets/models/well.obj", well) && dangine::loadModelAsset(r, "assets/models/stall.obj", stall);
    return torch && stairsUp && grass && models;
}
