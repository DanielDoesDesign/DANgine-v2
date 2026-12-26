#pragma once
// The occupancy grid (docs/engine/occupancy.md): square cells (0.5 m by default) over a rectangle
// of the ground, each held by at most one entity. A cheap reservation, not physics: movers claim the
// cell they stand in and do not step into one another holds, so hundreds of them never stack on one
// spot. Pure data over entity ids: it knows nothing of the registry (occupancy.h joins the two).
//
//   OccupancyGrid g;
//   g.reset({0, 0}, {40, 40});              // 80 x 80 cells of 0.5 m
//   g.claim(g.cellAt(pos), e);              // false if another entity holds it
//   if (auto c = g.nearestFree(g.cellAt(pos))) pos = g.centre(*c);
//
// Cells are (x, z) indices from the rectangle's min corner; cell (x, z) covers
// [min + x * size, min + (x + 1) * size) on each axis.
#include <dangine/registry.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace dangine {

inline constexpr float kOccCellSize = 0.5f; // Squadfare's OCC_SCALE 2: two cells per 1 m tile
inline constexpr glm::ivec2 kNoCell{-1, -1};

class OccupancyGrid {
public:
    // Covers [min, max] on x / z (whole cells, rounded up) and frees every cell.
    void reset(glm::vec2 min, glm::vec2 max, float cellSize = kOccCellSize);
    // Frees every cell; the size stays.
    void clear();

    glm::ivec2 size() const { return size_; } // cells across x and z
    float cellSize() const { return cell_; }
    glm::vec2 min() const { return min_; }
    glm::vec2 max() const { return min_ + glm::vec2(size_) * cell_; }

    // The cell under a world position (x / z; may be outside the grid).
    glm::ivec2 cellAt(const glm::vec3& p) const;
    // The nearest cell inside the grid.
    glm::ivec2 clampCell(glm::ivec2 c) const;
    // The world centre of a cell, at height y.
    glm::vec3 centre(glm::ivec2 c, float y = 0.0f) const;
    bool inside(glm::ivec2 c) const { return c.x >= 0 && c.y >= 0 && c.x < size_.x && c.y < size_.y; }

    // Who holds a cell (kNoEntity: free, or outside the grid).
    EntityId occupant(glm::ivec2 c) const { return inside(c) ? cells_[index(c)] : kNoEntity; }
    // Inside the grid and held by no one.
    bool isFree(glm::ivec2 c) const { return inside(c) && cells_[index(c)] == kNoEntity; }
    // Register: e holds the cell. False when it is outside or another entity holds it; true (no
    // change) when e holds it already.
    bool claim(glm::ivec2 c, EntityId e);
    // Unregister: frees the cell if e holds it (another holder is left alone).
    void release(glm::ivec2 c, EntityId e);

    // The nearest free cell to `start` (clamped into the grid) by breadth-first search over the 8
    // neighbours, as Squadfare's find_closest_free_occ: `start` itself if free, else the first free
    // cell met, neighbours taken in the order NW, N, NE, W, E, SW, S, SE (north = -z). Empty when
    // every cell is held.
    std::optional<glm::ivec2> nearestFree(glm::ivec2 start) const;

    std::size_t count() const { return count_; } // cells held

    // fn(cell, entity) for every held cell, row by row.
    template <class Fn> void eachHeld(Fn&& fn) const {
        for (int z = 0; z < size_.y; ++z)
            for (int x = 0; x < size_.x; ++x)
                if (const EntityId e = cells_[index({x, z})]; e != kNoEntity) fn(glm::ivec2(x, z), e);
    }

private:
    std::size_t index(glm::ivec2 c) const { return static_cast<std::size_t>(c.y) * size_.x + c.x; }

    glm::vec2 min_{0.0f};
    glm::ivec2 size_{0};
    float cell_ = kOccCellSize;
    std::vector<EntityId> cells_;
    std::size_t count_ = 0;
    // Scratch for nearestFree (no allocation per search once grown).
    mutable std::vector<std::uint32_t> seen_;
    mutable std::uint32_t stamp_ = 0;
    mutable std::vector<glm::ivec2> queue_;
};

} // namespace dangine
