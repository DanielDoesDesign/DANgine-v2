#pragma once
// Static collision world of axis-aligned boxes with swept collide-and-slide.
// Movement is resolved one axis at a time against every box, clamping to the first
// contact, so fast movers cannot tunnel through thin walls.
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

struct MoveResult {
    glm::vec3 moved{0.0f};       // actual displacement applied
    bool blocked[3] = {false, false, false}; // per axis x, y, z
};

class CollisionWorld {
public:
    void clear() {
        boxes_.clear();
        tags_.clear();
        terrain_ = nullptr;
    }
    // Optional ground: boxes never sink below it (checked at the box's centre). Not owned.
    void setTerrain(const Heightfield* terrain) { terrain_ = terrain; }
    const Heightfield* terrain() const { return terrain_; }
    // `tag` groups boxes that are rebuilt together (e.g. editable level pieces); 0 = untagged.
    void addBox(const AABB& box, int tag = 0) {
        boxes_.push_back(box);
        tags_.push_back(tag);
    }
    void removeBoxes(int tag); // every box added with this (non-zero) tag
    const std::vector<AABB>& boxes() const { return boxes_; }
    const std::vector<int>& tags() const { return tags_; } // parallel to boxes()
    void moveBox(std::size_t index, const glm::vec3& delta) { boxes_[index] = boxes_[index].translated(delta); }

    bool overlaps(const AABB& box) const;
    // Moves `box` by `delta`: Y first (so landing resolves before sliding), then X, then Z.
    MoveResult move(const AABB& box, const glm::vec3& delta) const;

private:
    std::vector<AABB> boxes_;
    std::vector<int> tags_; // parallel to boxes_
    const Heightfield* terrain_ = nullptr;
};

// Adds a box per solid tile that borders an open tile, plus floor and ceiling slabs.
void addGridMapColliders(CollisionWorld& world, const GridMap& map);

} // namespace dangine
