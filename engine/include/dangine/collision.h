#pragma once
// Static collision world of axis-aligned boxes, convex brushes, triangle meshes (caves) and terrain
// tiles. The solids live in a Jolt Physics world (static bodies: boxes, convex hulls, triangle meshes), which
// answers every query. Movement is swept collide-and-slide on Jolt's shape casts: the moving box is
// cast along the move, stops just short of the first surface it would enter (so fast movers cannot
// tunnel through thin walls), and the rest of the move slides along that surface (and along the
// crease of two). The swept box is 1 mm smaller than the moving box on every side, so a box ends
// flush against what it hits (on a slope, up to a millimetre into it). Contacts are reported as
// normals (the hit face's), so a caller can tell a floor it can stand on (normal.y >=
// the move's SlopeLimits) from a wall. Terrain is a surface like any other, with its own slope
// limit: a box stands on the highest point of the ground under it.
#include <glm/vec3.hpp>

#include <cstdint>
#include <memory>
#include <vector>

namespace dangine {

struct GridMap;
struct Heightfield;

struct AABB {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};

    bool overlaps(const AABB& o) const {
        return min.x < o.max.x && max.x > o.min.x && min.y < o.max.y && max.y > o.min.y && min.z < o.max.z &&
               max.z > o.min.z;
    }
    AABB translated(const glm::vec3& d) const { return {min + d, max + d}; }
};

// A plane: points p with dot(normal, p) <= dist are behind it (inside). `normal` is unit length
// and points out of the solid.
struct Plane {
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float dist = 0.0f;
};

// A convex solid bounded by planes (Quake's brushes): ramps, sloped floors, chamfered (diagonal)
// walls. `bounds` encloses it (a quick reject). Boxes stay AABBs; use brushes for the rest.
struct Brush {
    std::vector<Plane> planes;
    AABB bounds;
};

// The six planes of a box.
Brush boxBrush(const AABB& box);
// Convex hull of `points` (corners of a wedge, a prism...): planes of its faces, bounds of the points.
// Points must not all lie in one plane.
Brush brushFromPoints(const std::vector<glm::vec3>& points);

// A surface whose normal has at least this much up (Y) is ground one can stand and walk on (about
// 45 degrees, like Quake's 0.7); steeper ones are walls. The default for SlopeLimits.
inline constexpr float kWalkableNormalY = 0.7f;

// The steepest ground a mover can stand and walk on, as the least up (Y) its normal may have:
// solids (boxes, brushes) and terrain apart. A walker's come from PlayerMoveSettings.
struct SlopeLimits {
    float solid = kWalkableNormalY;
    float terrain = kWalkableNormalY;
};
// A slope limit in degrees from level as a normal's least Y (capped at 87 degrees: a wall is never ground).
float slopeLimitY(float degrees);

struct MoveResult {
    static constexpr int kMaxContacts = 4;
    glm::vec3 moved{0.0f};       // actual displacement applied
    // Per axis x, y, z: a contact pushed back along it (on a slope: each axis its normal has at
    // least 0.5 of, so a 45 degree wall blocks x and z and a ramp y and z).
    bool blocked[3] = {false, false, false};
    // Normals (out of the solid) of the surfaces the move ran into, in order (the hit face's), and
    // whether each is ground one can stand on (within the move's SlopeLimits).
    glm::vec3 contactNormals[kMaxContacts];
    bool contactWalkable[kMaxContacts] = {};
    int contactCount = 0;
    // The most upward walkable contact normal, else zero.
    glm::vec3 groundNormal{0.0f};
};

// Where a ray first meets a solid (see CollisionWorld::raycast).
struct RayHit {
    float distance = 0.0f; // along the ray, from its origin
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f}; // of the surface hit, out of the solid
    std::uint32_t collider = 0; // the ColliderId hit; 0 for terrain
    int area = -1;              // a triangle mesh's area (addTriangleMesh); -1 for anything else
};

// A solid in a CollisionWorld, from addBox / addBrush. Ids are never reused.
using ColliderId = std::uint32_t;

// What colliders() reports about one solid.
struct ColliderInfo {
    ColliderId id = 0;
    AABB bounds;       // the box, or the brush's or mesh's bounds
    int tag = 0;
    bool brush = false;
    bool mesh = false; // a triangle mesh (addTriangleMesh)
};

// A static triangle mesh's Jolt shape built ahead of time: prepareTriangleMesh (the slow part, safe on any
// thread, e.g. a job's prepare), then CollisionWorld::addTriangleMesh(prepared) on the world's thread.
struct PreparedTriangleMesh {
    std::shared_ptr<const void> shape; // the Jolt shape (collision.cpp); null: no triangles, or the shape failed (logged)
    AABB bounds;
    glm::vec3 centre{0.0f}; // the body's origin
};
// The shape addTriangleMesh(corners) would build (same rules: three corners per triangle, world space, front
// faces collide).
PreparedTriangleMesh prepareTriangleMesh(const std::vector<glm::vec3>& corners);

// A character: a capsule that walks through a CollisionWorld on Jolt's character controller
// (CharacterVirtual), which handles stairs, sticking to the floor, ground detection and other
// characters in the way. Characters are not solids: raycast, overlaps and move() do not see them.
struct CharacterShape {
    float radius = 0.3f;      // the capsule's
    float height = 1.75f;     // feet to the top
    float stepHeight = 0.25f; // stairs walked up and ledges followed down, while walking
    SlopeLimits slopes;
};
struct CharacterState {
    glm::vec3 position{0.0f}; // feet
    bool onGround = false;    // standing on walkable ground
    glm::vec3 groundNormal{0.0f, 1.0f, 0.0f};
};
struct CharacterLink; // collision.cpp
// One character's place in a CollisionWorld, made by its first moveCharacter. A copy starts empty
// (it gets its own character when moved); the character leaves the world when this is destroyed,
// and is gone (and remade on the next move) when the world is cleared.
class Character {
public:
    Character() = default;
    Character(const Character&) {}
    Character& operator=(const Character&) {
        link_.reset();
        return *this;
    }
    Character(Character&&) noexcept = default;
    Character& operator=(Character&&) noexcept = default;

private:
    friend class CollisionWorld;
    std::shared_ptr<CharacterLink> link_;
};

class CollisionWorld {
public:
    // At most `capacity` solids and terrain tiles at once (the Jolt world is sized once, on first use).
    explicit CollisionWorld(std::uint32_t capacity = 65536);
    ~CollisionWorld();
    CollisionWorld(const CollisionWorld&) = delete;
    CollisionWorld& operator=(const CollisionWorld&) = delete;
    CollisionWorld(CollisionWorld&&) noexcept;
    CollisionWorld& operator=(CollisionWorld&&) noexcept;

    void clear();
    // Rebuilds the broadphase for fast queries; call after adding many solids at once (a level load).
    void optimize();
    // Ground over the whole level. Not owned. Clears every terrain tile and adds this one (null:
    // none). Unlike addTerrainTile, groundHeight has no extent: past its edges the edge heights carry
    // on (the heightfield's clamping). Collision ends at its edges.
    void setTerrain(const Heightfield* terrain);
    // The setTerrain heightfield (else the first tile), or null.
    const Heightfield* terrain() const { return terrainTiles_.empty() ? nullptr : terrainTiles_.front().field; }
    // Streamed ground: a tile covers its heightfield's extent (origin to origin + width/depth in X/Z).
    // Ground queries and raycasts use the tile containing the point (on a shared edge, the first
    // added); outside every tile there is no terrain. Not owned. Returns an id for removeTerrainTile.
    int addTerrainTile(const Heightfield* tile);
    void removeTerrainTile(int id);
    std::size_t terrainTileCount() const { return terrainTiles_.size(); }
    // Terrain height under (x, z); false when no tile covers it.
    bool groundHeight(float x, float z, float& height) const;
    // `tag` groups solids that are removed together (e.g. editable level pieces, an entity's); 0 = untagged.
    ColliderId addBox(const AABB& box, int tag = 0);
    // An invisible wall at the edge of a level: a box like addBox for bodies, characters and
    // projectiles, which a raycast can pass through (`boundaries` false): the cursor's ray from a camera
    // outside the level reaches the ground instead of the wall's outside.
    ColliderId addBoundary(const AABB& box, int tag = 0);
    // A convex solid (see Brush); `tag` as for boxes.
    ColliderId addBrush(const Brush& brush, int tag = 0);
    // A static triangle mesh (a Blender cave's rock): three corners per triangle, world space. Only
    // the front faces (counter-clockwise seen from outside the rock, the side one walks on) collide, so
    // a cave's inward-facing shell holds whoever is inside. `area` comes back in RayHit::area (the
    // scene level's area of these triangles; -1 none); `tag` as for boxes. Fewer than one triangle
    // adds nothing (and returns 0).
    ColliderId addTriangleMesh(const std::vector<glm::vec3>& corners, int area = -1, int tag = 0);
    // The same, from a shape built ahead (prepareTriangleMesh): only the body is made here. 0 for an empty one.
    ColliderId addTriangleMesh(const PreparedTriangleMesh& mesh, int area = -1, int tag = 0);
    void removeTagged(int tag); // every solid with this (non-zero) tag
    // Every solid: boxes, brushes, then meshes, each kind in the order added.
    std::vector<ColliderInfo> colliders() const;
    std::size_t colliderCount() const { return boxes_.size() + brushes_.size() + meshes_.size(); }
    // The id the next add will get: solids added after this call have ids >= it.
    ColliderId nextId() const { return nextId_; }
    // Regroups one solid (e.g. a streamed entity's, so removeTagged takes it away with its entity).
    void setTag(ColliderId id, int tag);
    void moveCollider(ColliderId id, const glm::vec3& delta);

    // Does `box` overlap a box or a brush? Resting on or touching a face is not an overlap, nor is
    // reaching less than the sweep's millimetre into one (where move() can leave a box on a slope).
    bool overlaps(const AABB& box) const;
    // Moves `box` by `delta` and slides along what it hits (see the top of this file), at most four
    // surfaces per move. A box that starts more than a centimetre inside a solid is not stopped by it
    // (it can get out). Walkable means within `slopes`. `walking`: slopes too steep to stand on act as
    // upright walls (the box slides along them horizontally instead of being pushed up them), and
    // ground it runs into (walkable) is followed keeping the move's horizontal course, without
    // sliding down it (a straight-down move stops on it).
    MoveResult move(const AABB& box, const glm::vec3& delta, bool walking = false, const SlopeLimits& slopes = {}) const;
    // First solid (box, brush or terrain) along the ray origin + t * dir, t in [0, maxDist]; `dir`
    // unit length. Solids the origin is inside are skipped. False when nothing is hit. `boundaries`
    // false: through addBoundary's walls (a view ray: what the cursor is over).
    bool raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, RayHit& hit, bool boundaries = true) const;
    // Moves a character from `position` (its feet; a move elsewhere since the last call is a
    // teleport) with `velocity` for dt, sliding along what it hits and blocked by other characters.
    // `walking`: on the ground, so stairs are walked up and the floor is followed down. Gravity is the
    // caller's (part of `velocity`). Which slope limit applies comes from the surfaces it touched last:
    // the strictest among the sloped ones (solids or terrain), else the last one used.
    CharacterState moveCharacter(Character& character, const CharacterShape& shape, const glm::vec3& position,
                                 const glm::vec3& velocity, float dt, bool walking) const;
    std::size_t characterCount() const;
    // The triangles of the Jolt shapes inside `region` (r_show_collision): three corners each, in
    // world space; `terrain` gets one flag per triangle (true: a terrain tile's).
    void debugTriangles(const AABB& region, std::vector<glm::vec3>& corners, std::vector<bool>& terrain) const;

private:
    static constexpr std::uint32_t kNoBody = 0xffffffffu; // a JPH::BodyID's raw value
    struct BoxSolid {
        ColliderId id;
        AABB box;
        int tag;
        std::uint32_t body;
    };
    struct BrushSolid {
        ColliderId id;
        Brush brush;
        int tag;
        std::uint32_t body;
    };
    struct MeshSolid {
        ColliderId id;
        AABB bounds;
        int area;
        int tag;
        std::uint32_t body;
    };
    std::vector<BoxSolid> boxes_;
    std::vector<BrushSolid> brushes_;
    std::vector<MeshSolid> meshes_;
    std::vector<ColliderId> boundaries_; // addBoundary's boxes (ids are never reused)
    ColliderId nextId_ = 1;
    struct TerrainTile {
        int id = 0;
        const Heightfield* field = nullptr;
        bool unbounded = false; // setTerrain's: covers every point (in the Jolt world: its extent only)
        std::uint32_t body = kNoBody;
    };
    const TerrainTile* tileAt(float x, float z) const;
    std::vector<TerrainTile> terrainTiles_;
    int nextTerrainTileId_ = 1;
    struct Jolt; // the Jolt bodies and characters (collision.cpp)
    friend struct CharacterLink;
    Jolt& jolt() const; // created on first use (characters move in a const world: no solid changes)
    mutable std::unique_ptr<Jolt> jolt_;
    std::uint32_t capacity_;
};

// Adds the grid map's rock: a box per solid tile that borders an open tile (from the lowest
// floor to the highest ceiling), the rock under raised floors, over lowered ceilings and between
// storeys (boxes where flat, brushes where sloped), a brush per chamfer cut, plus floor and
// ceiling slabs.
void addGridMapColliders(CollisionWorld& world, const GridMap& map);

} // namespace dangine
