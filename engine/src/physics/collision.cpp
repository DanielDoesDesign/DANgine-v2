#include <dangine/collision.h>
#include <dangine/grid_map.h>
#include <dangine/heightfield.h>
#include <dangine/log.h>
#include <dangine/profiler.h>

#include <Jolt/Jolt.h>

#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollideShape.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/RegisterTypes.h>

#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <cmath>
#include <glm/geometric.hpp>
#include <mutex>

namespace dangine {

// ---- The Jolt world --------------------------------------------------------------------------
// Static bodies only: nothing is simulated (no PhysicsSystem::Update), the world answers queries.
// Two object layers: solids (boxes, brushes) and terrain, so overlaps can leave the ground out.

namespace {

constexpr JPH::ObjectLayer kSolidLayer = 0;
constexpr JPH::ObjectLayer kTerrainLayer = 1;

class OneBroadPhaseLayer final : public JPH::BroadPhaseLayerInterface {
public:
    JPH::uint GetNumBroadPhaseLayers() const override { return 1; }
    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer) const override { return JPH::BroadPhaseLayer(0); }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer) const override { return "static"; }
#endif
};
class AnyVsBroadPhase final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer, JPH::BroadPhaseLayer) const override { return true; }
};
class AnyPair final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer, JPH::ObjectLayer) const override { return true; }
};
class OnlyLayer final : public JPH::ObjectLayerFilter {
public:
    explicit OnlyLayer(JPH::ObjectLayer layer) : layer_(layer) {}
    bool ShouldCollide(JPH::ObjectLayer layer) const override { return layer == layer_; }

private:
    JPH::ObjectLayer layer_;
};

void startJolt() { // once per process
    static std::once_flag once;
    std::call_once(once, [] {
        JPH::RegisterDefaultAllocator();
#ifdef JPH_ENABLE_ASSERTS
        JPH::AssertFailed = [](const char* expr, const char* message, const char* file, JPH::uint line) {
            log::error("jolt: assert {} ({}) at {}:{}", expr, message ? message : "", file, line);
            return false; // logged, not a breakpoint
        };
#endif
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    });
}

JPH::Vec3 toJolt(const glm::vec3& v) { return {v.x, v.y, v.z}; }
glm::vec3 toGlm(JPH::Vec3Arg v) { return {v.GetX(), v.GetY(), v.GetZ()}; }

// The corners of a brush: where three of its planes (its own and its bounds' faces) meet inside all
// of them.
std::vector<glm::vec3> brushCorners(const Brush& b) {
    std::vector<Plane> planes = b.planes;
    for (int axis = 0; axis < 3; ++axis) {
        glm::vec3 n(0.0f);
        n[axis] = 1.0f;
        planes.push_back({n, b.bounds.max[axis]});
        planes.push_back({-n, -b.bounds.min[axis]});
    }
    std::vector<glm::vec3> corners;
    const std::size_t n = planes.size();
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            for (std::size_t k = j + 1; k < n; ++k) {
                const glm::vec3 &a = planes[i].normal, &bn = planes[j].normal, &c = planes[k].normal;
                const float det = glm::dot(a, glm::cross(bn, c));
                if (std::abs(det) < 1e-6f) continue;
                const glm::vec3 p = (glm::cross(bn, c) * planes[i].dist + glm::cross(c, a) * planes[j].dist +
                                     glm::cross(a, bn) * planes[k].dist) / det;
                const bool inside = std::all_of(planes.begin(), planes.end(),
                                                [&](const Plane& q) { return glm::dot(q.normal, p) <= q.dist + 1e-4f; });
                if (!inside) continue;
                const bool dup = std::any_of(corners.begin(), corners.end(),
                                             [&](const glm::vec3& q) { return glm::dot(q - p, q - p) < 1e-8f; });
                if (!dup) corners.push_back(p);
            }
        }
    }
    return corners;
}

} // namespace

// A character's Jolt object, shared by its Character handle and listed by its world.
struct CharacterLink {
    CollisionWorld::Jolt* world = nullptr; // null once the world is gone
    JPH::Ref<JPH::CharacterVirtual> jolt;
    CharacterShape shape;
    float slopeY = kWalkableNormalY; // the slope limit last used (see moveCharacter)
    ~CharacterLink();
};

struct CollisionWorld::Jolt {
    OneBroadPhaseLayer layers;
    AnyVsBroadPhase layerVsBroadPhase;
    AnyPair pairs;
    JPH::PhysicsSystem system;
    JPH::TempAllocatorImpl temp{1 << 20}; // the characters' scratch memory
    JPH::CharacterVsCharacterCollisionSimple others; // every character, so they block each other
    std::vector<CharacterLink*> characters;

    explicit Jolt(std::uint32_t capacity) {
        system.Init(capacity, 0, 1024, 1024, layers, layerVsBroadPhase, pairs);
    }
    ~Jolt() { // the characters outlive their world: they are remade on their next move
        for (CharacterLink* c : characters) {
            c->jolt = nullptr;
            c->world = nullptr;
        }
    }
    void drop(CharacterLink* c) {
        others.Remove(c->jolt);
        std::erase(characters, c);
    }
    JPH::BodyInterface& bodies() { return system.GetBodyInterfaceNoLock(); }

    // A static body for `shape` at `at`; kNoBody (logged) when the shape cannot be made or the world is full.
    std::uint32_t add(const JPH::ShapeSettings& settings, const glm::vec3& at, JPH::ObjectLayer layer, std::uint64_t user) {
        const JPH::ShapeSettings::ShapeResult shape = settings.Create();
        if (shape.HasError()) {
            log::warn("collision: shape skipped ({})", shape.GetError().c_str());
            return kNoBody;
        }
        return add(shape.Get(), at, layer, user);
    }
    std::uint32_t add(const JPH::RefConst<JPH::Shape>& shape, const glm::vec3& at, JPH::ObjectLayer layer, std::uint64_t user) {
        JPH::BodyCreationSettings body(shape, JPH::RVec3(at.x, at.y, at.z), JPH::Quat::sIdentity(), JPH::EMotionType::Static, layer);
        body.mUserData = user;
        const JPH::BodyID id = bodies().CreateAndAddBody(body, JPH::EActivation::DontActivate);
        if (id.IsInvalid()) {
            log::warn("collision: the Jolt world is full; a solid was skipped");
            return kNoBody;
        }
        return id.GetIndexAndSequenceNumber();
    }
    void remove(std::uint32_t body) {
        if (body == kNoBody) return;
        const JPH::BodyID id(body);
        bodies().RemoveBody(id);
        bodies().DestroyBody(id);
    }
};

CollisionWorld::CollisionWorld(std::uint32_t capacity) : capacity_(capacity) {}
CollisionWorld::~CollisionWorld() = default;
CollisionWorld::CollisionWorld(CollisionWorld&&) noexcept = default;
CollisionWorld& CollisionWorld::operator=(CollisionWorld&&) noexcept = default;

CharacterLink::~CharacterLink() {
    if (world) world->drop(this);
}

CollisionWorld::Jolt& CollisionWorld::jolt() const {
    if (!jolt_) {
        startJolt();
        jolt_ = std::make_unique<Jolt>(capacity_);
    }
    return *jolt_;
}

void CollisionWorld::clear() {
    boxes_.clear();
    brushes_.clear();
    meshes_.clear();
    boundaries_.clear();
    terrainTiles_.clear();
    jolt_.reset(); // every body goes with it; the next add starts a fresh world
}

void CollisionWorld::optimize() {
    if (jolt_) jolt_->system.OptimizeBroadPhase();
}

namespace {

// Contact tolerance: a box resting exactly on (or a hair inside) a face still counts as touching.
constexpr float kEpsilon = 1e-4f;

} // namespace

ColliderId CollisionWorld::addBox(const AABB& box, int tag) {
    const glm::vec3 half = glm::max((box.max - box.min) * 0.5f, glm::vec3(1e-3f));
    const std::uint32_t body = jolt().add(JPH::BoxShapeSettings(toJolt(half), 0.0f), (box.min + box.max) * 0.5f, kSolidLayer, nextId_);
    boxes_.push_back({nextId_, box, tag, body});
    return nextId_++;
}

ColliderId CollisionWorld::addBoundary(const AABB& box, int tag) {
    const ColliderId id = addBox(box, tag);
    boundaries_.push_back(id);
    return id;
}

ColliderId CollisionWorld::addBrush(const Brush& brush, int tag) {
    Jolt& j = jolt(); // first: Jolt's containers need its allocator
    const glm::vec3 centre = (brush.bounds.min + brush.bounds.max) * 0.5f;
    JPH::Array<JPH::Vec3> points;
    for (const glm::vec3& p : brushCorners(brush)) points.push_back(toJolt(p - centre));
    std::uint32_t body = kNoBody;
    if (points.size() >= 4) body = j.add(JPH::ConvexHullShapeSettings(points, 0.0f), centre, kSolidLayer, nextId_);
    brushes_.push_back({nextId_, brush, tag, body});
    return nextId_++;
}

namespace {
struct CornerHash {
    std::size_t operator()(const glm::vec3& p) const {
        std::uint32_t u[3];
        std::memcpy(u, &p, sizeof(u));
        return (u[0] * 73856093u) ^ (u[1] * 19349663u) ^ (u[2] * 83492791u);
    }
};
} // namespace

PreparedTriangleMesh prepareTriangleMesh(const std::vector<glm::vec3>& corners) {
    PreparedTriangleMesh out;
    if (corners.size() < 3) return out;
    startJolt(); // first: Jolt's containers need its allocator
    AABB bounds{corners.front(), corners.front()};
    for (const glm::vec3& c : corners) bounds.min = glm::min(bounds.min, c), bounds.max = glm::max(bounds.max, c);
    const glm::vec3 centre = (bounds.min + bounds.max) * 0.5f; // the body's origin: vertices stay small floats
    // Shared corners welded here (exact matches), so Jolt gets an indexed mesh and skips its own indexing.
    JPH::VertexList verts;
    JPH::IndexedTriangleList tris;
    tris.reserve(corners.size() / 3);
    std::unordered_map<glm::vec3, JPH::uint32, CornerHash> index;
    index.reserve(corners.size());
    const auto vertex = [&](const glm::vec3& p) {
        const auto [it, added] = index.try_emplace(p, static_cast<JPH::uint32>(verts.size()));
        if (added) verts.push_back(JPH::Float3(p.x - centre.x, p.y - centre.y, p.z - centre.z));
        return it->second;
    };
    for (std::size_t i = 0; i + 2 < corners.size(); i += 3) tris.push_back(JPH::IndexedTriangle(vertex(corners[i]), vertex(corners[i + 1]), vertex(corners[i + 2])));
    out.bounds = bounds;
    out.centre = centre;
    const JPH::ShapeSettings::ShapeResult shape = JPH::MeshShapeSettings(std::move(verts), std::move(tris)).Create();
    if (shape.HasError()) {
        log::warn("collision: triangle mesh skipped ({})", shape.GetError().c_str());
        return out;
    }
    out.shape = std::make_shared<const JPH::RefConst<JPH::Shape>>(shape.Get());
    return out;
}

ColliderId CollisionWorld::addTriangleMesh(const std::vector<glm::vec3>& corners, int area, int tag) {
    if (corners.size() < 3) return 0;
    const PreparedTriangleMesh mesh = prepareTriangleMesh(corners);
    if (!mesh.shape) { // as before: the solid is listed, with no body
        meshes_.push_back({nextId_, mesh.bounds, area, tag, kNoBody});
        return nextId_++;
    }
    return addTriangleMesh(mesh, area, tag);
}

ColliderId CollisionWorld::addTriangleMesh(const PreparedTriangleMesh& mesh, int area, int tag) {
    if (!mesh.shape) return 0;
    const auto& shape = *static_cast<const JPH::RefConst<JPH::Shape>*>(mesh.shape.get());
    const std::uint32_t body = jolt().add(shape, mesh.centre, kSolidLayer, nextId_);
    meshes_.push_back({nextId_, mesh.bounds, area, tag, body});
    return nextId_++;
}

void CollisionWorld::removeTagged(int tag) {
    if (tag == 0) return;
    for (const BoxSolid& b : boxes_) {
        if (b.tag == tag) jolt_->remove(b.body);
    }
    for (const BrushSolid& b : brushes_) {
        if (b.tag == tag) jolt_->remove(b.body);
    }
    for (const MeshSolid& m : meshes_) {
        if (m.tag == tag) jolt_->remove(m.body);
    }
    std::erase_if(boxes_, [tag](const BoxSolid& b) { return b.tag == tag; });
    std::erase_if(brushes_, [tag](const BrushSolid& b) { return b.tag == tag; });
    std::erase_if(meshes_, [tag](const MeshSolid& m) { return m.tag == tag; });
}

std::vector<ColliderInfo> CollisionWorld::colliders() const {
    std::vector<ColliderInfo> out;
    out.reserve(colliderCount());
    for (const BoxSolid& b : boxes_) out.push_back({b.id, b.box, b.tag, false});
    for (const BrushSolid& b : brushes_) out.push_back({b.id, b.brush.bounds, b.tag, true});
    for (const MeshSolid& m : meshes_) out.push_back({m.id, m.bounds, m.tag, false, true});
    return out;
}

void CollisionWorld::setTag(ColliderId id, int tag) {
    for (BoxSolid& b : boxes_) {
        if (b.id == id) b.tag = tag;
    }
    for (BrushSolid& b : brushes_) {
        if (b.id == id) b.tag = tag;
    }
    for (MeshSolid& m : meshes_) {
        if (m.id == id) m.tag = tag;
    }
}

void CollisionWorld::moveCollider(ColliderId id, const glm::vec3& delta) {
    const auto shift = [&](std::uint32_t body, const AABB& now) {
        if (body == kNoBody) return;
        const glm::vec3 c = (now.min + now.max) * 0.5f;
        jolt_->bodies().SetPosition(JPH::BodyID(body), JPH::RVec3(c.x, c.y, c.z), JPH::EActivation::DontActivate);
    };
    for (BoxSolid& b : boxes_) {
        if (b.id != id) continue;
        b.box = b.box.translated(delta);
        shift(b.body, b.box);
    }
    for (BrushSolid& b : brushes_) {
        if (b.id != id) continue;
        b.brush.bounds = b.brush.bounds.translated(delta);
        for (Plane& p : b.brush.planes) p.dist += glm::dot(p.normal, delta);
        shift(b.body, b.brush.bounds);
    }
    for (MeshSolid& m : meshes_) {
        if (m.id != id) continue;
        m.bounds = m.bounds.translated(delta);
        shift(m.body, m.bounds);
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

// The swept box is this much smaller than the moving box on every side, and stops this far short of
// what it hits: the moving box ends flush against it, and the next cast starts with a gap (a cast
// that starts touching gets no reliable contact normal from Jolt).
constexpr float kSkin = 1e-3f;
// Movement into a surface smaller than this (dot(normal, delta)) counts as parallel to it.
constexpr float kParallel = 1e-7f;
// A cast that starts deeper than this in a solid ignores it (a box that starts inside can get out).
constexpr float kStartedInside = 1e-2f;

void addContact(MoveResult& r, const glm::vec3& n, bool walkable) {
    if (r.contactCount < MoveResult::kMaxContacts) {
        r.contactWalkable[r.contactCount] = walkable;
        r.contactNormals[r.contactCount++] = n;
    }
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(n[axis]) >= 0.5f) r.blocked[axis] = true;
    }
    if (walkable && n.y > r.groundNormal.y) r.groundNormal = n;
}

// The first surface a box cast moves into: hits it starts deep inside, or only slides along or
// leaves, are skipped. The contact normal is the hit face's (Jolt's contact axis is unreliable when
// the cast starts close to a surface); where that face does not face the move (an edge or a corner
// was hit), the contact axis.
class FirstHit final : public JPH::CastShapeCollector {
public:
    FirstHit(const JPH::BodyLockInterface& locks, const glm::vec3& dir) : locks_(locks), dir_(dir) {}
    void AddHit(const JPH::ShapeCastResult& r) override {
        if (r.mFraction > fraction) return;
        if (r.mFraction <= 0.0f && r.mPenetrationDepth > kStartedInside) return;
        glm::vec3 n(0.0f);
        {
            JPH::BodyLockRead lock(locks_, r.mBodyID2);
            if (lock.Succeeded()) n = toGlm(lock.GetBody().GetWorldSpaceSurfaceNormal(r.mSubShapeID2, r.mContactPointOn2));
        }
        if (glm::dot(n, dir_) >= -kParallel) {
            const JPH::Vec3 axis = r.mPenetrationAxis;
            if (axis.LengthSq() < 1e-12f) return;
            n = -toGlm(axis.Normalized()); // out of the solid
            if (glm::dot(n, dir_) >= -kParallel) return;
        }
        fraction = r.mFraction;
        normal = n;
        terrain = r.mBodyID2 != JPH::BodyID() && terrainBody(r.mBodyID2);
        hit = true;
        UpdateEarlyOutFraction(r.mFraction);
    }
    float fraction = 1.0f;
    glm::vec3 normal{0.0f};
    bool terrain = false; // the hit is a terrain tile's
    bool hit = false;

private:
    bool terrainBody(JPH::BodyID id) const {
        JPH::BodyLockRead lock(locks_, id);
        return lock.Succeeded() && lock.GetBody().GetObjectLayer() == kTerrainLayer;
    }
    const JPH::BodyLockInterface& locks_;
    glm::vec3 dir_;
};

} // namespace

namespace {

// Contacts deeper than the contact tolerance (touching is not an overlap).
class DeepContact final : public JPH::CollideShapeCollector {
public:
    void AddHit(const JPH::CollideShapeResult& r) override {
        if (r.mPenetrationDepth <= kEpsilon) return;
        hit = true;
        ForceEarlyOut();
    }
    bool hit = false;
};

} // namespace

bool CollisionWorld::overlaps(const AABB& box) const {
    if (!jolt_) return false;
    const glm::vec3 half = (box.max - box.min) * 0.5f;
    if (half.x <= 0.0f || half.y <= 0.0f || half.z <= 0.0f) return false;
    JPH::BoxShape shape(toJolt(glm::max(half - kSkin, glm::vec3(kSkin))), 0.0f); // the box move() sweeps
    shape.SetEmbedded();
    const glm::vec3 c = (box.min + box.max) * 0.5f;
    JPH::CollideShapeSettings settings;
    DeepContact contact;
    jolt_->system.GetNarrowPhaseQueryNoLock().CollideShape(&shape, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(JPH::RVec3(c.x, c.y, c.z)),
                                                         settings, JPH::RVec3::sZero(), contact, {}, OnlyLayer(kSolidLayer));
    return contact.hit;
}

float slopeLimitY(float degrees) { return std::cos(glm::radians(std::clamp(degrees, 0.0f, 87.0f))); }

MoveResult CollisionWorld::move(const AABB& box, const glm::vec3& delta, bool walking, const SlopeLimits& slopes) const {
    MoveResult result;
    const glm::vec3 half = (box.max - box.min) * 0.5f;
    if (!jolt_ || half.x <= 0.0f || half.y <= 0.0f || half.z <= 0.0f) {
        result.moved = delta;
        return result;
    }
    JPH::BoxShape shape(toJolt(glm::max(half - kSkin, glm::vec3(kSkin))), 0.0f);
    shape.SetEmbedded();
    JPH::ShapeCastSettings settings;
    settings.mActiveEdgeMode = JPH::EActiveEdgeMode::CollideOnlyWithActive; // no snags on mesh seams
    settings.mReturnDeepestPoint = true; // a cast that starts touching still gets its contact normal
    const JPH::NarrowPhaseQuery& query = jolt_->system.GetNarrowPhaseQueryNoLock();
    glm::vec3 centre = (box.min + box.max) * 0.5f;
    glm::vec3 rest = delta;
    glm::vec3 planes[MoveResult::kMaxContacts];
    int planeCount = 0;
    for (int bump = 0; bump < MoveResult::kMaxContacts && glm::dot(rest, rest) > 1e-12f; ++bump) {
        const float length = glm::length(rest);
        settings.mActiveEdgeMovementDirection = toJolt(rest);
        const JPH::RShapeCast cast(&shape, JPH::Vec3::sReplicate(1.0f), JPH::RMat44::sTranslation(JPH::RVec3(centre.x, centre.y, centre.z)), toJolt(rest));
        FirstHit first(jolt_->system.GetBodyLockInterfaceNoLock(), rest / length);
        query.CastShape(cast, settings, JPH::RVec3::sZero(), first);
        // Stop kSkin out from the surface (not along the move: a glancing hit would end touching it).
        const float into = first.hit ? std::max(-glm::dot(first.normal, rest / length), 0.05f) : 1.0f;
        const float fraction = first.hit ? std::clamp(first.fraction - kSkin / (into * length), 0.0f, 1.0f) : 1.0f;
        const glm::vec3 step = rest * fraction;
        centre += step;
        result.moved += step;
        if (!first.hit) break;
        const bool walkable = first.normal.y >= (first.terrain ? slopes.terrain : slopes.solid);
        addContact(result, first.normal, walkable);
        rest *= 1.0f - fraction;

        glm::vec3 n = first.normal;
        if (walking && n.y > 0.0f && !walkable) { // too steep to climb: an upright wall
            const glm::vec3 flat(n.x, 0.0f, n.z);
            if (glm::dot(flat, flat) > 1e-8f) n = glm::normalize(flat);
        }
        planes[planeCount++] = n;
        if (walking && walkable) { // onto ground: go on along it, same horizontal course
            rest.y = -(n.x * rest.x + n.z * rest.z) / n.y;
        } else {
            rest -= n * std::min(glm::dot(rest, n), 0.0f); // slide along the surface
        }
        for (int j = 0; j + 1 < planeCount; ++j) {
            if (glm::dot(rest, planes[j]) >= -kParallel) continue;
            // Into an earlier surface too: follow the crease of the two, or stop in a corner.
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
    return result;
}

namespace {

// The capsule, standing on the character's position (its feet).
JPH::RefConst<JPH::Shape> characterShape(const CharacterShape& s) {
    const float radius = std::clamp(s.radius, 0.05f, s.height * 0.5f - 0.01f);
    const float halfCylinder = std::max(s.height * 0.5f - radius, 0.01f);
    return JPH::RotatedTranslatedShapeSettings(JPH::Vec3(0.0f, s.height * 0.5f, 0.0f), JPH::Quat::sIdentity(),
                                               new JPH::CapsuleShape(halfCylinder, radius))
        .Create()
        .Get();
}

} // namespace

std::size_t CollisionWorld::characterCount() const { return jolt_ ? jolt_->characters.size() : 0; }

CharacterState CollisionWorld::moveCharacter(Character& character, const CharacterShape& shape, const glm::vec3& position,
                                             const glm::vec3& velocity, float dt, bool walking) const {
    Jolt& j = jolt();
    CharacterLink* link = character.link_.get();
    if (!link || link->world != &j || link->shape.radius != shape.radius || link->shape.height != shape.height) {
        JPH::CharacterVirtualSettings settings;
        settings.mShape = characterShape(shape);
        settings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -shape.radius); // contacts below the capsule's lower sphere carry it
        settings.mMaxSlopeAngle = std::acos(std::min(shape.slopes.solid, shape.slopes.terrain));
        settings.mCharacterPadding = 0.005f;  // how far it keeps from walls (Jolt's default is 2 cm)
        settings.mEnhancedInternalEdgeRemoval = true; // no bumps on the seams of terrain triangles
        auto made = std::make_shared<CharacterLink>();
        made->world = &j;
        made->shape = shape;
        made->slopeY = std::max(shape.slopes.solid, shape.slopes.terrain); // the stricter until it touches something
        made->jolt = new JPH::CharacterVirtual(&settings, JPH::RVec3(position.x, position.y, position.z), JPH::Quat::sIdentity(), &j.system);
        made->jolt->SetCharacterVsCharacterCollision(&j.others);
        j.others.Add(made->jolt);
        j.characters.push_back(made.get());
        character.link_ = std::move(made);
        link = character.link_.get();
    }
    link->shape = shape;
    JPH::CharacterVirtual& ch = *link->jolt;
    const glm::vec3 at = toGlm(ch.GetPosition());
    if (glm::dot(at - position, at - position) > 1e-8f) ch.SetPosition(JPH::RVec3(position.x, position.y, position.z));

    // The slope limit: the strictest of the sloped surfaces it touches (solids and terrain have their
    // own), else the one used last. Jolt's character has a single limit, set before each move.
    float slopeY = -1.0f;
    const JPH::BodyLockInterface& locks = j.system.GetBodyLockInterfaceNoLock();
    for (const JPH::CharacterContact& c : ch.GetActiveContacts()) {
        const float ny = c.mSurfaceNormal.GetY();
        if (!c.mCharacterIDB.IsInvalid() || ny <= 0.05f || ny >= 0.999f) continue; // characters, walls and flat ground decide nothing
        bool terrain = false;
        if (JPH::BodyLockRead lock(locks, c.mBodyB); lock.Succeeded()) terrain = lock.GetBody().GetObjectLayer() == kTerrainLayer;
        slopeY = std::max(slopeY, terrain ? shape.slopes.terrain : shape.slopes.solid);
    }
    if (slopeY > 0.0f) link->slopeY = slopeY;
    ch.SetMaxSlopeAngle(std::acos(std::clamp(link->slopeY, 0.0f, 1.0f)));

    // Jolt's ExtendedUpdate, except that a walker always sticks to the floor when it leaves it (Jolt's
    // only does when not moving up: a walker following a ramp up leaves it at the crest).
    const JPH::Vec3 desired = toJolt(velocity);
    ch.SetLinearVelocity(ch.CancelVelocityTowardsSteepSlopes(desired));
    const JPH::RVec3 before = ch.GetPosition();
    const JPH::BroadPhaseLayerFilter anyBroad;
    const JPH::ObjectLayerFilter anyLayer;
    const JPH::BodyFilter anyBody;
    const JPH::ShapeFilter anyShape;
    ch.Update(dt, JPH::Vec3(0.0f, -9.81f, 0.0f), anyBroad, anyLayer, anyBody, anyShape, j.temp);
    if (walking) {
        if (ch.GetGroundState() != JPH::CharacterBase::EGroundState::OnGround)
            ch.StickToFloor(JPH::Vec3(0.0f, -shape.stepHeight, 0.0f), anyBroad, anyLayer, anyBody, anyShape, j.temp);
        // Stairs: blocked short of the horizontal step it wanted, try it a step higher.
        JPH::Vec3 want = desired * dt;
        want.SetY(0.0f);
        JPH::Vec3 got = JPH::Vec3(ch.GetPosition() - before);
        got.SetY(0.0f);
        const float wantLen = want.Length(), gotLen = got.Length();
        if (wantLen > 0.0f && gotLen + 1e-4f < wantLen && ch.CanWalkStairs(desired)) {
            const JPH::Vec3 ahead = want / wantLen;
            ch.WalkStairs(dt, JPH::Vec3(0.0f, shape.stepHeight, 0.0f), ahead * std::max(wantLen - gotLen, 0.02f), ahead * 0.15f,
                          JPH::Vec3::sZero(), anyBroad, anyLayer, anyBody, anyShape, j.temp);
        }
    }

    CharacterState out;
    out.position = toGlm(ch.GetPosition());
    out.onGround = ch.GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
    if (out.onGround) out.groundNormal = toGlm(ch.GetGroundNormal());
    return out;
}

void CollisionWorld::debugTriangles(const AABB& region, std::vector<glm::vec3>& corners, std::vector<bool>& terrain) const {
    if (!jolt_) return;
    const JPH::AABox box(toJolt(region.min), toJolt(region.max));
    JPH::AllHitCollisionCollector<JPH::TransformedShapeCollector> shapes;
    jolt_->system.GetNarrowPhaseQueryNoLock().CollectTransformedShapes(box, shapes);
    constexpr int kBatch = JPH::Shape::cGetTrianglesMinTrianglesRequested;
    JPH::Float3 verts[kBatch * 3];
    for (const JPH::TransformedShape& shape : shapes.mHits) {
        const bool ground = jolt_->bodies().GetObjectLayer(shape.mBodyID) == kTerrainLayer;
        JPH::Shape::GetTrianglesContext context;
        shape.GetTrianglesStart(context, box, JPH::RVec3::sZero());
        for (int n; (n = shape.GetTrianglesNext(context, kBatch, verts)) > 0;) {
            for (int k = 0; k < n * 3; ++k) corners.push_back({verts[k].x, verts[k].y, verts[k].z});
            terrain.insert(terrain.end(), static_cast<std::size_t>(n), ground);
        }
    }
}

namespace {

// The heightfield's triangles (split as Heightfield::heightAt and its mesh), relative to its origin.
JPH::MeshShapeSettings terrainShape(const Heightfield& f) {
    JPH::VertexList verts;
    verts.reserve(static_cast<std::size_t>(f.cols) * f.rows);
    for (int r = 0; r < f.rows; ++r) {
        for (int c = 0; c < f.cols; ++c) verts.push_back(JPH::Float3(c * f.cellSize, f.at(c, r), r * f.cellSize));
    }
    JPH::IndexedTriangleList tris;
    for (int r = 0; r + 1 < f.rows; ++r) {
        for (int c = 0; c + 1 < f.cols; ++c) {
            const JPH::uint32 i00 = static_cast<JPH::uint32>(r * f.cols + c), i10 = i00 + 1;
            const JPH::uint32 i01 = i00 + static_cast<JPH::uint32>(f.cols), i11 = i01 + 1;
            tris.push_back(JPH::IndexedTriangle(i00, i01, i11)); // both face up
            tris.push_back(JPH::IndexedTriangle(i00, i11, i10));
        }
    }
    return JPH::MeshShapeSettings(std::move(verts), std::move(tris));
}

} // namespace

void CollisionWorld::setTerrain(const Heightfield* terrain) {
    for (const TerrainTile& t : terrainTiles_) jolt_->remove(t.body);
    terrainTiles_.clear();
    if (!terrain) return;
    Jolt& j = jolt(); // first: Jolt's containers need its allocator
    const std::uint32_t body = terrain->cols >= 2 && terrain->rows >= 2 ? j.add(terrainShape(*terrain), terrain->origin, kTerrainLayer, 0) : kNoBody;
    terrainTiles_.push_back({nextTerrainTileId_++, terrain, true, body});
}

int CollisionWorld::addTerrainTile(const Heightfield* tile) {
    const int id = nextTerrainTileId_++;
    Jolt& j = jolt(); // first: Jolt's containers need its allocator
    const std::uint32_t body = tile->cols >= 2 && tile->rows >= 2 ? j.add(terrainShape(*tile), tile->origin, kTerrainLayer, 0) : kNoBody;
    terrainTiles_.push_back({id, tile, false, body});
    return id;
}

void CollisionWorld::removeTerrainTile(int id) {
    for (const TerrainTile& t : terrainTiles_) {
        if (t.id == id) jolt_->remove(t.body);
    }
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

namespace {
// Bodies whose collider id (their user data) is in `ids` are passed through.
class SkipColliders final : public JPH::BodyFilter {
public:
    explicit SkipColliders(const std::vector<ColliderId>& ids) : ids_(ids) {}
    bool ShouldCollideLocked(const JPH::Body& body) const override {
        return std::find(ids_.begin(), ids_.end(), static_cast<ColliderId>(body.GetUserData())) == ids_.end();
    }

private:
    const std::vector<ColliderId>& ids_;
};
} // namespace

bool CollisionWorld::raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, RayHit& hit, bool boundaries) const {
    if (!jolt_ || maxDist <= 0.0f) return false;
    DANGINE_ZONE("raycast");
    DANGINE_ZONE("collision ray"); // which ray, under the "raycast" all ray queries share
    const JPH::RRayCast ray{JPH::RVec3(origin.x, origin.y, origin.z), toJolt(dir * maxDist)};
    JPH::RayCastSettings settings;
    settings.SetBackFaceMode(JPH::EBackFaceMode::IgnoreBackFaces); // leaving a solid (or the ground from below) is no hit
    settings.mTreatConvexAsSolid = false;                           // so a ray from inside a solid passes out of it
    JPH::ClosestHitCollisionCollector<JPH::CastRayCollector> closest;
    if (boundaries || boundaries_.empty()) jolt_->system.GetNarrowPhaseQueryNoLock().CastRay(ray, settings, closest);
    else jolt_->system.GetNarrowPhaseQueryNoLock().CastRay(ray, settings, closest, {}, {}, SkipColliders(boundaries_));
    if (!closest.HadHit()) return false;
    const float t = closest.mHit.mFraction * maxDist;
    const glm::vec3 point = origin + dir * t;
    JPH::BodyLockRead lock(jolt_->system.GetBodyLockInterfaceNoLock(), closest.mHit.mBodyID);
    if (!lock.Succeeded()) return false;
    const JPH::Body& body = lock.GetBody();
    const glm::vec3 normal = toGlm(body.GetWorldSpaceSurfaceNormal(closest.mHit.mSubShapeID2, JPH::RVec3(point.x, point.y, point.z)));
    hit = {t, point, normal, static_cast<std::uint32_t>(body.GetUserData())};
    for (const MeshSolid& m : meshes_) {
        if (m.id == hit.collider) hit.area = m.area;
    }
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
