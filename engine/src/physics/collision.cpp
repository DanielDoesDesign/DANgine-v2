#include <dangine/collision.h>
#include <dangine/grid_map.h>
#include <dangine/heightfield.h>

#include <algorithm>

namespace dangine {

namespace {

// Contact tolerance: a box resting exactly on (or a hair inside) a face still counts as touching.
constexpr float kEpsilon = 1e-4f;

bool overlapsOnOtherAxes(const AABB& a, const AABB& b, int axis) {
    for (int i = 0; i < 3; ++i) {
        if (i == axis) continue;
        if (!(a.min[i] < b.max[i] && a.max[i] > b.min[i])) return false;
    }
    return true;
}

} // namespace

void CollisionWorld::removeBoxes(int tag) {
    if (tag == 0) return;
    std::size_t kept = 0;
    for (std::size_t i = 0; i < boxes_.size(); ++i) {
        if (tags_[i] == tag) continue;
        boxes_[kept] = boxes_[i];
        tags_[kept++] = tags_[i];
    }
    boxes_.resize(kept);
    tags_.resize(kept);
}

bool CollisionWorld::overlaps(const AABB& box) const {
    return std::any_of(boxes_.begin(), boxes_.end(), [&](const AABB& b) { return box.overlaps(b); });
}

MoveResult CollisionWorld::move(const AABB& box, const glm::vec3& delta) const {
    MoveResult result;
    AABB current = box;
    for (int axis : {1, 0, 2}) {
        float d = delta[axis];
        if (d == 0.0f) continue;
        for (const AABB& b : boxes_) {
            if (!overlapsOnOtherAxes(current, b, axis)) continue;
            if (d > 0.0f && current.max[axis] <= b.min[axis] + kEpsilon) {
                const float gap = std::max(b.min[axis] - current.max[axis], 0.0f);
                if (gap < d) {
                    d = gap;
                    result.blocked[axis] = true;
                }
            } else if (d < 0.0f && current.min[axis] >= b.max[axis] - kEpsilon) {
                const float gap = std::min(b.max[axis] - current.min[axis], 0.0f);
                if (gap > d) {
                    d = gap;
                    result.blocked[axis] = true;
                }
            }
        }
        current.min[axis] += d;
        current.max[axis] += d;
        result.moved[axis] = d;
    }
    if (terrain_) { // stand on the terrain: lift out if the move ends below it
        const float ground = terrain_->heightAt((current.min.x + current.max.x) * 0.5f, (current.min.z + current.max.z) * 0.5f);
        if (current.min.y < ground) {
            const float lift = ground - current.min.y;
            result.moved.y += lift;
            if (delta.y <= 0.0f) result.blocked[1] = true;
        }
    }
    return result;
}

void addGridMapColliders(CollisionWorld& world, const GridMap& map) {
    const float s = map.tileSize;
    const float h = map.wallHeight;
    const int w = map.width();
    const int rows = map.height();
    // Include a one-tile border: tiles outside the grid are solid.
    const glm::ivec2 o = map.origin;
    for (int r = o.y - 1; r <= o.y + rows; ++r) {
        for (int c = o.x - 1; c <= o.x + w; ++c) {
            if (map.isOpen(c, r)) continue;
            const bool bordersOpen =
                map.isOpen(c - 1, r) || map.isOpen(c + 1, r) || map.isOpen(c, r - 1) || map.isOpen(c, r + 1);
            if (bordersOpen) {
                world.addBox({{c * s, 0.0f, r * s}, {(c + 1) * s, h, (r + 1) * s}});
            }
        }
    }
    const glm::vec3 lo((o.x - 1) * s, 0.0f, (o.y - 1) * s);
    const glm::vec3 hi((o.x + w + 1) * s, h, (o.y + rows + 1) * s);
    world.addBox({{lo.x, -1.0f, lo.z}, {hi.x, 0.0f, hi.z}});    // floor slab
    world.addBox({{lo.x, h, lo.z}, {hi.x, h + 1.0f, hi.z}});    // ceiling slab
}

} // namespace dangine
