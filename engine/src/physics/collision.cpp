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

ColliderId CollisionWorld::addBox(const AABB& box, int tag) {
    boxes_.push_back({nextId_, box, tag});
    return nextId_++;
}

ColliderId CollisionWorld::addBrush(const Brush& brush, int tag) {
    brushes_.push_back({nextId_, brush, tag});
    return nextId_++;
}

void CollisionWorld::removeTagged(int tag) {
    if (tag == 0) return;
    std::erase_if(boxes_, [tag](const BoxSolid& b) { return b.tag == tag; });
    std::erase_if(brushes_, [tag](const BrushSolid& b) { return b.tag == tag; });
}

std::vector<ColliderInfo> CollisionWorld::colliders() const {
    std::vector<ColliderInfo> out;
    out.reserve(colliderCount());
    for (const BoxSolid& b : boxes_) out.push_back({b.id, b.box, b.tag, false});
    for (const BrushSolid& b : brushes_) out.push_back({b.id, b.brush.bounds, b.tag, true});
    return out;
}

void CollisionWorld::setTag(ColliderId id, int tag) {
    for (BoxSolid& b : boxes_) {
        if (b.id == id) b.tag = tag;
    }
    for (BrushSolid& b : brushes_) {
        if (b.id == id) b.tag = tag;
    }
}

void CollisionWorld::moveCollider(ColliderId id, const glm::vec3& delta) {
    for (BoxSolid& b : boxes_) {
        if (b.id == id) b.box = b.box.translated(delta);
    }
    for (BrushSolid& b : brushes_) {
        if (b.id != id) continue;
        b.brush.bounds = b.brush.bounds.translated(delta);
        for (Plane& p : b.brush.planes) p.dist += glm::dot(p.normal, delta);
    }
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

namespace {

// A 3D sweep stops this far short of the plane it hits, so the next sweep starts outside it.
constexpr float kSkin = 1e-4f;
// Movement into a plane smaller than this (dot(normal, delta)) counts as parallel to it.
constexpr float kParallel = 1e-7f;

// First contact of one sweep.
struct Trace {
    float fraction = 1.0f; // of the delta travelled before the contact
    glm::vec3 normal{0.0f};
    bool hit = false;
};

// Clips the sweep of a box (centre c, half extents h) by d against one convex solid: `planes`
// (may be null) plus the six faces of `bounds` (a box's own faces, or a brush's axial bevels),
// each pushed out by the box's extents. A box that starts inside the solid is not stopped by it.
void clipConvex(const std::vector<Plane>* planes, const AABB& bounds, const glm::vec3& c, const glm::vec3& h,
                const glm::vec3& d, float skin, Trace& tr) {
    float enter = -1e30f, exit = 1e30f, enterS = 0.0f, enterDn = 0.0f;
    glm::vec3 enterN(0.0f);
    bool outside = false;
    const auto test = [&](const glm::vec3& n, float dist) { // false: the sweep misses the solid
        const float offset = dist + std::abs(n.x) * h.x + std::abs(n.y) * h.y + std::abs(n.z) * h.z;
        const float s = glm::dot(n, c) - offset; // > 0: in front of the plane
        const float dn = glm::dot(n, d);
        if (s > -kEpsilon) { // in front of (or touching) this plane at the start
            outside = true;
            if (dn >= -kParallel) return false; // stays in front: never inside the solid
            const float f = s / -dn;
            if (f > enter) enter = f, enterS = s, enterDn = dn, enterN = n;
        } else if (dn > 0.0f) {
            exit = std::min(exit, s / -dn);
        }
        return true;
    };
    if (planes) {
        for (const Plane& p : *planes) {
            if (!test(p.normal, p.dist)) return;
        }
    }
    for (int axis = 0; axis < 3; ++axis) {
        glm::vec3 n(0.0f);
        n[axis] = 1.0f;
        if (!test(n, bounds.max[axis]) || !test(-n, -bounds.min[axis])) return;
    }
    if (!outside || enter > 1.0f || enter >= exit) return;
    const float f = std::clamp((enterS - skin) / -enterDn, 0.0f, 1.0f);
    if (!tr.hit || f < tr.fraction) tr = {f, enterN, true};
}

// Is the box (centre c, half extents h) inside the expanded solid, deeper than the contact tolerance?
bool insideConvex(const std::vector<Plane>& planes, const AABB& bounds, const glm::vec3& c, const glm::vec3& h) {
    const auto inside = [&](const glm::vec3& n, float dist) {
        return glm::dot(n, c) - dist - std::abs(n.x) * h.x - std::abs(n.y) * h.y - std::abs(n.z) * h.z < -kEpsilon;
    };
    for (const Plane& p : planes) {
        if (!inside(p.normal, p.dist)) return false;
    }
    for (int axis = 0; axis < 3; ++axis) {
        glm::vec3 n(0.0f);
        n[axis] = 1.0f;
        if (!inside(n, bounds.max[axis]) || !inside(-n, -bounds.min[axis])) return false;
    }
    return true;
}

bool touches(const AABB& a, const AABB& b) { // overlap or touch, with the contact tolerance
    for (int i = 0; i < 3; ++i) {
        if (a.min[i] > b.max[i] + kEpsilon || a.max[i] < b.min[i] - kEpsilon) return false;
    }
    return true;
}

void addContact(MoveResult& r, const glm::vec3& n) {
    if (r.contactCount < MoveResult::kMaxContacts) r.contactNormals[r.contactCount++] = n;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(n[axis]) >= 0.5f) r.blocked[axis] = true;
    }
    if (n.y >= kWalkableNormalY && n.y > r.groundNormal.y) r.groundNormal = n;
}

} // namespace

bool CollisionWorld::overlaps(const AABB& box) const {
    if (std::any_of(boxes_.begin(), boxes_.end(), [&](const BoxSolid& b) { return box.overlaps(b.box); })) return true;
    const glm::vec3 c = (box.min + box.max) * 0.5f, h = (box.max - box.min) * 0.5f;
    return std::any_of(brushes_.begin(), brushes_.end(), [&](const BrushSolid& s) {
        const Brush& b = s.brush;
        return box.overlaps(b.bounds) && insideConvex(b.planes, b.bounds, c, h);
    });
}

MoveResult CollisionWorld::move(const AABB& box, const glm::vec3& delta, bool walking) const {
    MoveResult result;
    AABB current = box;
    const AABB swept{glm::min(box.min, box.min + delta), glm::max(box.max, box.max + delta)};
    const bool nearBrush =
        std::any_of(brushes_.begin(), brushes_.end(), [&](const BrushSolid& b) { return touches(swept, b.brush.bounds); });
    if (!nearBrush) { // boxes only: one axis at a time
        for (int axis : {1, 0, 2}) {
            float d = delta[axis];
            if (d == 0.0f) continue;
            bool hit = false;
            for (const BoxSolid& solid : boxes_) {
                const AABB& b = solid.box;
                if (!overlapsOnOtherAxes(current, b, axis)) continue;
                if (d > 0.0f && current.max[axis] <= b.min[axis] + kEpsilon) {
                    const float gap = std::max(b.min[axis] - current.max[axis], 0.0f);
                    if (gap < d) d = gap, hit = true;
                } else if (d < 0.0f && current.min[axis] >= b.max[axis] - kEpsilon) {
                    const float gap = std::min(b.max[axis] - current.min[axis], 0.0f);
                    if (gap > d) d = gap, hit = true;
                }
            }
            if (hit) {
                glm::vec3 n(0.0f);
                n[axis] = delta[axis] > 0.0f ? -1.0f : 1.0f;
                addContact(result, n);
            }
            current.min[axis] += d;
            current.max[axis] += d;
            result.moved[axis] = d;
        }
    } else { // 3D trace and slide against boxes and brushes
        const glm::vec3 h = (box.max - box.min) * 0.5f;
        glm::vec3 rest = delta;
        glm::vec3 planes[MoveResult::kMaxContacts];
        int planeCount = 0;
        for (int bump = 0; bump < MoveResult::kMaxContacts && glm::dot(rest, rest) > 1e-12f; ++bump) {
            const AABB reach{glm::min(current.min, current.min + rest), glm::max(current.max, current.max + rest)};
            const glm::vec3 c = (current.min + current.max) * 0.5f;
            Trace tr;
            for (const BoxSolid& b : boxes_) {
                if (touches(reach, b.box)) clipConvex(nullptr, b.box, c, h, rest, kSkin, tr);
            }
            for (const BrushSolid& s : brushes_) {
                if (touches(reach, s.brush.bounds)) clipConvex(&s.brush.planes, s.brush.bounds, c, h, rest, kSkin, tr);
            }
            const glm::vec3 step = rest * tr.fraction;
            current = current.translated(step);
            result.moved += step;
            if (!tr.hit) break;
            addContact(result, tr.normal);
            rest *= 1.0f - tr.fraction;

            glm::vec3 n = tr.normal;
            if (walking && n.y > 0.0f && n.y < kWalkableNormalY) { // too steep to climb: an upright wall
                const glm::vec3 flat(n.x, 0.0f, n.z);
                if (glm::dot(flat, flat) > 1e-8f) n = glm::normalize(flat);
            }
            planes[planeCount++] = n;
            if (walking && n.y >= kWalkableNormalY) { // onto ground: go on along it, same horizontal course
                rest.y = -(n.x * rest.x + n.z * rest.z) / n.y;
            } else {
                rest -= n * std::min(glm::dot(rest, n), 0.0f); // slide along the plane
            }
            for (int j = 0; j + 1 < planeCount; ++j) {
                if (glm::dot(rest, planes[j]) >= -kParallel) continue;
                // Into an earlier plane too: follow the crease of the two, or stop in a corner.
                glm::vec3 dir = glm::cross(planes[j], n);
                const float len = glm::length(dir);
                rest = len < 1e-4f ? glm::vec3(0.0f) : dir / len * glm::dot(dir / len, rest);
                for (int k = 0; k + 1 < planeCount; ++k) {
                    if (k != j && glm::dot(rest, planes[k]) < -kParallel) rest = glm::vec3(0.0f);
                }
                break;
            }
            if (glm::dot(rest, delta) <= 0.0f) break; // never turn back against the move
        }
    }
    float ground = 0.0f; // stand on the terrain: lift out if the move ends below it
    if (groundHeight((current.min.x + current.max.x) * 0.5f, (current.min.z + current.max.z) * 0.5f, ground)) {
        if (current.min.y < ground) {
            const float lift = ground - current.min.y;
            result.moved.y += lift;
            if (delta.y <= 0.0f) addContact(result, {0.0f, 1.0f, 0.0f});
        }
    }
    return result;
}

void CollisionWorld::setTerrain(const Heightfield* terrain) {
    terrainTiles_.clear();
    if (terrain) terrainTiles_.push_back({nextTerrainTileId_++, terrain, true});
}

int CollisionWorld::addTerrainTile(const Heightfield* tile) {
    const int id = nextTerrainTileId_++;
    terrainTiles_.push_back({id, tile, false});
    return id;
}

void CollisionWorld::removeTerrainTile(int id) {
    std::erase_if(terrainTiles_, [id](const TerrainTile& t) { return t.id == id; });
}

const CollisionWorld::TerrainTile* CollisionWorld::tileAt(float x, float z) const {
    for (const TerrainTile& t : terrainTiles_) {
        if (t.unbounded) return &t;
        const Heightfield& f = *t.field;
        if (x >= f.origin.x && x <= f.origin.x + f.width() && z >= f.origin.z && z <= f.origin.z + f.depth()) return &t;
    }
    return nullptr;
}

bool CollisionWorld::groundHeight(float x, float z, float& height) const {
    const TerrainTile* t = tileAt(x, z);
    if (!t) return false;
    height = t->field->heightAt(x, z);
    return true;
}

bool CollisionWorld::raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, RayHit& hit) const {
    const glm::vec3 d = dir * maxDist, zero(0.0f);
    const AABB reach{glm::min(origin, origin + d), glm::max(origin, origin + d)};
    Trace tr;
    for (const BoxSolid& b : boxes_) {
        if (touches(reach, b.box)) clipConvex(nullptr, b.box, origin, zero, d, 0.0f, tr);
    }
    for (const BrushSolid& s : brushes_) {
        if (touches(reach, s.brush.bounds)) clipConvex(&s.brush.planes, s.brush.bounds, origin, zero, d, 0.0f, tr);
    }
    float best = tr.hit ? tr.fraction * maxDist : maxDist;
    glm::vec3 normal = tr.normal;
    bool any = tr.hit;
    float startGround = 0.0f;
    const bool startCovered = groundHeight(origin.x, origin.z, startGround);
    // March, then bisect; the tile under each sample point, so the ray crosses tiles. An origin
    // below the ground skips the terrain; one off every tile can still come down onto one.
    if (!terrainTiles_.empty() && (!startCovered || origin.y > startGround)) {
        const auto below = [&](float t) {
            const glm::vec3 p = origin + dir * t;
            float g = 0.0f;
            return groundHeight(p.x, p.z, g) && p.y <= g;
        };
        constexpr float kMarch = 0.25f;
        for (float t = kMarch; t < best + kMarch; t += kMarch) {
            const float end = std::min(t, best);
            if (!below(end)) continue;
            float lo = end - kMarch, hi = end;
            for (int i = 0; i < 20; ++i) (below((lo + hi) * 0.5f) ? hi : lo) = (lo + hi) * 0.5f;
            const glm::vec3 p = origin + dir * hi;
            best = hi;
            const TerrainTile* tile = tileAt(p.x, p.z);
            normal = tile ? tile->field->normalAt(p.x, p.z) : glm::vec3(0.0f, 1.0f, 0.0f);
            any = true;
            break;
        }
    }
    if (!any) return false;
    hit = {best, origin + dir * best, normal};
    return true;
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
