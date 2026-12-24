#include <dangine/collision.h>
#include <dangine/grid_map.h>
#include <dangine/heightfield.h>

#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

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
    kept = 0;
    for (std::size_t i = 0; i < brushes_.size(); ++i) {
        if (brushTags_[i] == tag) continue;
        brushes_[kept] = std::move(brushes_[i]);
        brushTags_[kept++] = brushTags_[i];
    }
    brushes_.resize(kept);
    brushTags_.resize(kept);
}

Brush boxBrush(const AABB& box) {
    Brush b;
    b.bounds = box;
    for (int axis = 0; axis < 3; ++axis) {
        glm::vec3 n(0.0f);
        n[axis] = 1.0f;
        b.planes.push_back({n, box.max[axis]});
        b.planes.push_back({-n, -box.min[axis]});
    }
    return b;
}

Brush brushFromPoints(const std::vector<glm::vec3>& points) {
    // Brute force over point triples: fine for the handful of corners a brush has.
    Brush b;
    if (points.empty()) return b;
    b.bounds = {points[0], points[0]};
    for (const glm::vec3& p : points) {
        b.bounds.min = glm::min(b.bounds.min, p);
        b.bounds.max = glm::max(b.bounds.max, p);
    }
    constexpr float kEps = 1e-4f;
    const std::size_t n = points.size();
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            for (std::size_t k = j + 1; k < n; ++k) {
                glm::vec3 normal = glm::cross(points[j] - points[i], points[k] - points[i]);
                const float len = glm::length(normal);
                if (len < 1e-6f) continue;
                normal /= len;
                float dist = glm::dot(normal, points[i]);
                bool front = false, back = false;
                for (const glm::vec3& p : points) {
                    const float s = glm::dot(normal, p) - dist;
                    front |= s > kEps;
                    back |= s < -kEps;
                }
                if (front && back) continue;
                if (front) { // every point is in front: flip so they are behind
                    normal = -normal;
                    dist = -dist;
                }
                const bool dup = std::any_of(b.planes.begin(), b.planes.end(), [&](const Plane& q) {
                    return glm::dot(q.normal, normal) > 1.0f - 1e-5f && std::abs(q.dist - dist) < kEps;
                });
                if (!dup) b.planes.push_back({normal, dist});
            }
        }
    }
    return b;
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

namespace {

bool planar(const std::array<float, 4>& h) { return std::abs(h[0] + h[2] - h[1] - h[3]) < 1e-4f; }
bool flat(const std::array<float, 4>& h) { return h[0] == h[1] && h[1] == h[2] && h[2] == h[3]; }

// The solid of one tile between two height surfaces (corner heights NW, NE, SE, SW): a box when
// both are flat, one brush when both are planes, else two wedge brushes split NW-SE (the same
// triangles as the mesh and gridCornerLerp).
void addColumnSolid(CollisionWorld& world, float x0, float z0, float s, const std::array<float, 4>& bottom,
                    const std::array<float, 4>& top) {
    bool any = false;
    for (int k = 0; k < 4; ++k) any |= top[k] > bottom[k] + 1e-4f;
    if (!any) return;
    if (flat(bottom) && flat(top)) {
        world.addBox({{x0, bottom[0], z0}, {x0 + s, top[0], z0 + s}});
        return;
    }
    const glm::vec2 corner[4] = {{x0, z0}, {x0 + s, z0}, {x0 + s, z0 + s}, {x0, z0 + s}};
    const auto prism = [&](std::initializer_list<int> ks) {
        std::vector<glm::vec3> pts;
        for (int k : ks) {
            pts.push_back({corner[k].x, bottom[k], corner[k].y});
            if (top[k] > bottom[k] + 1e-4f) pts.push_back({corner[k].x, top[k], corner[k].y});
        }
        world.addBrush(brushFromPoints(pts));
    };
    if (planar(bottom) && planar(top)) {
        prism({0, 1, 2, 3});
    } else {
        prism({0, 1, 2});
        prism({0, 2, 3});
    }
}

} // namespace

void addGridMapColliders(CollisionWorld& world, const GridMap& map) {
    const float s = map.tileSize;
    glm::ivec2 lo, hi;
    map.tileBounds(lo, hi);
    // The open heights span [yMin, yMax]; everything else in that range is rock.
    float yMin = 1e30f, yMax = -1e30f;
    for (int r = lo.y; r < hi.y; ++r) {
        for (int c = lo.x; c < hi.x; ++c) {
            for (const GridSpan& span : gridColumn(map, c, r)) {
                for (int k = 0; k < 4; ++k) {
                    yMin = std::min(yMin, span.shape.floor[k]);
                    yMax = std::max(yMax, span.shape.ceiling[k]);
                }
            }
        }
    }
    if (yMin > yMax) yMin = 0.0f, yMax = map.wallHeight;
    const std::array<float, 4> floorOfWorld{yMin, yMin, yMin, yMin}, roofOfWorld{yMax, yMax, yMax, yMax};
    const auto anyOpen = [&](int c, int r) {
        for (int st = 0; st < map.storeyCount(); ++st) {
            if (map.isOpen(c, r, st)) return true;
        }
        return false;
    };
    // Include a one-tile border: tiles outside the grid are solid.
    for (int r = lo.y - 1; r <= hi.y; ++r) {
        for (int c = lo.x - 1; c <= hi.x; ++c) {
            const std::vector<GridSpan> spans = gridColumn(map, c, r);
            if (spans.empty()) {
                if (anyOpen(c - 1, r) || anyOpen(c + 1, r) || anyOpen(c, r - 1) || anyOpen(c, r + 1)) {
                    world.addBox({{c * s, yMin, r * s}, {(c + 1) * s, yMax, (r + 1) * s}});
                }
                continue;
            }
            // Rock under the lowest floor, between storeys, over the highest ceiling.
            const std::array<float, 4>* below = &floorOfWorld;
            for (const GridSpan& span : spans) {
                addColumnSolid(world, c * s, r * s, s, *below, span.shape.floor);
                below = &span.shape.ceiling;
            }
            addColumnSolid(world, c * s, r * s, s, *below, roofOfWorld);
            // Chamfer cuts: a triangular prism over the span's height.
            for (const GridSpan& span : spans) {
                const int k = span.shape.chamfer;
                if (k < 0 || k > 3) continue;
                static constexpr glm::vec2 kCorner[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
                const glm::vec2 prev = kCorner[(k + 3) % 4], at = kCorner[k], next = kCorner[(k + 1) % 4];
                const glm::vec2 tri[3] = {span.shape.chamferFull ? prev : (prev + at) * 0.5f, at,
                                          span.shape.chamferFull ? next : (at + next) * 0.5f};
                const float y0 = *std::min_element(span.shape.floor.begin(), span.shape.floor.end());
                const float y1 = *std::max_element(span.shape.ceiling.begin(), span.shape.ceiling.end());
                std::vector<glm::vec3> pts;
                for (const glm::vec2& p : tri) {
                    const glm::vec2 w = (glm::vec2(c, r) + p) * s;
                    pts.push_back({w.x, y0, w.y});
                    pts.push_back({w.x, y1, w.y});
                }
                world.addBrush(brushFromPoints(pts));
            }
        }
    }
    const glm::vec3 a((lo.x - 1) * s, 0.0f, (lo.y - 1) * s);
    const glm::vec3 b((hi.x + 1) * s, 0.0f, (hi.y + 1) * s);
    world.addBox({{a.x, yMin - 1.0f, a.z}, {b.x, yMin, b.z}}); // floor slab
    world.addBox({{a.x, yMax, a.z}, {b.x, yMax + 1.0f, b.z}}); // ceiling slab
}

} // namespace dangine
