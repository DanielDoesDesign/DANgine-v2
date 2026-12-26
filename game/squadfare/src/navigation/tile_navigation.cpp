#include "navigation/tile_navigation.h"

#include <dangine/ai/navigation.h>
#include <dangine/components.h>
#include <dangine/flowfield/terrain.h>
#include <dangine/tiles/tile_level.h>

#include <glm/geometric.hpp>
#include <memory>

namespace squadfare {

using namespace dangine;
namespace ff = dangine::flowfield;
namespace tl = dangine::tiles;

namespace {
constexpr float kRebuildEvery = 0.5f; // seconds at least between "player" field rebuilds
constexpr float kRebuildMoved = 1.0f; // metres the player must have moved
constexpr float kMaxStepUp = 0.3f;    // a probed body's highest step (a tile level is 0.5 m)

// The tile map's tops as the flow fields read them (copied before a build: FlowFields does it).
class TileTerrain final : public ff::TerrainSource {
public:
    explicit TileTerrain(const tl::TileMap& map) : map_(map) {}
    glm::ivec2 size() const override { return {map_.width, map_.height}; }
    ff::TileTop top(int x, int z) const override {
        const auto c = tl::tileTopCorners(map_, x, z); // TL, TR, BR, BL = north-west, clockwise
        return {{c[0].y, c[1].y, c[2].y, c[3].y}, tl::tileTopCentre(map_, x, z).y, true};
    }

private:
    const tl::TileMap& map_;
};

float tileHeight(float x, float z) {
    const tl::TileMap* map = tl::currentTileMap();
    return map ? tl::tileHeightAt(*map, x, z) : 0.0f;
}
} // namespace

void TileNavigation::attach(Scene& scene, ff::FlowFields& flow, Occupancy& occ) {
    flow_ = &flow;
    // The occupancy grid over the tile map: its bounds, its height, a step too high is a wall.
    occ.boundsHook = [](glm::vec2& min, glm::vec2& max) {
        if (const tl::TileMap* map = tl::currentTileMap()) {
            min = glm::vec2(0.0f);
            max = glm::vec2(static_cast<float>(map->width), static_cast<float>(map->height)) * tl::kTileSize;
        }
    };
    occ.heightHook = [](float x, float z) { return tileHeight(x, z); };
    occ.blockedHook = [](const glm::vec3& from, const glm::vec3& to) {
        return tl::currentTileMap() && tileHeight(to.x, to.z) - tileHeight(from.x, from.z) > kMaxStepUp;
    };
    // Each level: the flow fields' terrain from its tiles (none on other levels).
    scene.levelHooks.finish = [this, prev = std::move(scene.levelHooks.finish)](Scene& s, const nlohmann::json& level) {
        if (prev) prev(s, level);
        flow_->clear();
        hasTarget_ = false;
        const tl::TileMap* map = tl::currentTileMap();
        tiles_ = map != nullptr;
        if (map) flow_->setTerrain(TileTerrain(*map), tl::kTileSize);
    };
    setNavigator([this](Scene&, const std::string& target, const glm::vec3& at) { return flow_->smoothAt(target, at); });
}

void TileNavigation::tick(Scene& scene, float dt) {
    if (!tiles_ || !flow_) return;
    sinceRebuild_ += dt;
    const Transform* player = scene.registry.get<Transform>(scene.playerEntity);
    if (!player) return;
    const bool moved = !hasTarget_ || glm::distance(player->position, lastTarget_) >= kRebuildMoved;
    if (moved && sinceRebuild_ >= kRebuildEvery) targetPlayer(player->position);
}

void TileNavigation::ensureField(Scene& scene) {
    if (!tiles_ || !flow_ || hasTarget_) return;
    if (const Transform* player = scene.registry.get<Transform>(scene.playerEntity)) targetPlayer(player->position);
}

void TileNavigation::targetPlayer(const glm::vec3& at) {
    flow_->setTarget(kPlayerField, at);
    lastTarget_ = at;
    hasTarget_ = true;
    sinceRebuild_ = 0.0f;
}

} // namespace squadfare
