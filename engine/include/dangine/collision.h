#pragma once
// Static collision world of axis-aligned boxes and convex brushes, with swept collide-and-slide.
// Away from brushes, movement is resolved one axis at a time against every box (Y, then X, then Z),
// clamping to the first contact, so fast movers cannot tunnel through thin walls. A move whose
// sweep reaches a brush is traced in 3D instead, Quake style: each solid is expanded by the moving
// box's half extents (brush planes pushed out by |n.x|hx + |n.y|hy + |n.z|hz, plus axial bevel
// planes from its bounds so corners don't snag), the box stops at the first plane it enters and the
// rest of the move slides along that plane (and along the crease of two planes). Contacts are
// reported as normals, so a caller can tell a floor it can stand on (normal.y >= kWalkableNormalY)
// from a wall.
#include <glm/vec3.hpp>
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
// 45 degrees, like Quake's 0.7); steeper ones are walls.
inline constexpr float kWalkableNormalY = 0.7f;

struct MoveResult {
    static constexpr int kMaxContacts = 4;
    glm::vec3 moved{0.0f};       // actual displacement applied
    // Per axis x, y, z: a contact pushed back along it (on a slope: each axis its normal has at
    // least 0.5 of, so a 45 degree wall blocks x and z and a ramp y and z).
    bool blocked[3] = {false, false, false};
    // Normals (out of the solid) of the surfaces the move ran into, in order; box faces give axis
    // normals, the terrain (0, 1, 0).
    glm::vec3 contactNormals[kMaxContacts];
    int contactCount = 0;
    // The most upward contact normal that is walkable (y >= kWalkableNormalY), else zero.
    glm::vec3 groundNormal{0.0f};
};

// Where a ray first meets a solid (see CollisionWorld::raycast).
struct RayHit {
    float distance = 0.0f; // along the ray, from its origin
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f}; // of the surface hit, out of the solid
};

class CollisionWorld {
public:
    void clear() {
        boxes_.clear();
        tags_.clear();
        brushes_.clear();
        brushTags_.clear();
        terrainTiles_.clear();
    }
    // Optional ground: boxes never sink below it (checked at the box's centre). Not owned.
    // Clears every terrain tile and adds this one (null: none). Unlike addTerrainTile it has no
    // extent: past its edges the edge heights carry on (the heightfield's clamping).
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
    // `tag` groups boxes that are rebuilt together (e.g. editable level pieces); 0 = untagged.
    void addBox(const AABB& box, int tag = 0) {
        boxes_.push_back(box);
        tags_.push_back(tag);
    }
    void removeBoxes(int tag); // every box (and brush) added with this (non-zero) tag
    // A convex solid (see Brush); `tag` as for boxes.
    void addBrush(const Brush& brush, int tag = 0) {
        brushes_.push_back(brush);
        brushTags_.push_back(tag);
    }
    const std::vector<Brush>& brushes() const { return brushes_; }
    const std::vector<AABB>& boxes() const { return boxes_; }
    const std::vector<int>& tags() const { return tags_; } // parallel to boxes()
    void moveBox(std::size_t index, const glm::vec3& delta) { boxes_[index] = boxes_[index].translated(delta); }
    // Regroups one box (e.g. a streamed entity's, so removeBoxes takes it away with its entity).
    void setBoxTag(std::size_t index, int tag) { tags_[index] = tag; }

    // Does `box` overlap a box or a brush? Resting on or touching a face is not an overlap.
    bool overlaps(const AABB& box) const;
    // Moves `box` by `delta` and slides along what it hits (see the top of this file). Away from
    // brushes: Y first (so landing resolves before sliding), then X, then Z. A box that starts inside
    // a solid is not stopped by it (it can get out). `walking`: slopes too steep to stand on act as
    // upright walls (the box slides along them horizontally instead of being pushed up them), and
    // ground it runs into (walkable) is followed keeping the move's horizontal course, without
    // sliding down it (a straight-down move stops on it).
    MoveResult move(const AABB& box, const glm::vec3& delta, bool walking = false) const;
    // First solid (box, brush or terrain) along the ray origin + t * dir, t in [0, maxDist]; `dir`
    // unit length. Solids the origin is inside are skipped. False when nothing is hit.
    bool raycast(const glm::vec3& origin, const glm::vec3& dir, float maxDist, RayHit& hit) const;

private:
    std::vector<AABB> boxes_;
    std::vector<int> tags_; // parallel to boxes_
    std::vector<Brush> brushes_;
    std::vector<int> brushTags_; // parallel to brushes_
    struct TerrainTile {
        int id = 0;
        const Heightfield* field = nullptr;
        bool unbounded = false; // setTerrain's: covers every point
    };
    const TerrainTile* tileAt(float x, float z) const;
    std::vector<TerrainTile> terrainTiles_;
    int nextTerrainTileId_ = 1;
};

// Adds the grid map's rock: a box per solid tile that borders an open tile (from the lowest
// floor to the highest ceiling), the rock under raised floors, over lowered ceilings and between
// storeys (boxes where flat, brushes where sloped), a brush per chamfer cut, plus floor and
// ceiling slabs.
void addGridMapColliders(CollisionWorld& world, const GridMap& map);

} // namespace dangine
