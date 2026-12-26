#pragma once
// The cost grid every flow field of a level shares: one node per tile, at the tile's centre, and a
// link to each of its eight neighbours with the height step a mover takes where it crosses into that
// neighbour (the edge between them, or the shared corner for a diagonal) and the link's length.
// Built once per terrain (on a worker, by FlowFields); fields read it, never change it.
//
// A link is missing when the neighbour is off the map or either tile is impassable. Whether a step
// is too high to climb or too deep to drop is a field's choice (FieldSettings), so movers with other
// legs can share one map.
#include <dangine/flowfield/terrain.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <vector>

namespace dangine::flowfield {

struct CostMap {
    int width = 0, height = 0;
    float tileSize = 1.0f;    // metres a tile spans in x and z
    glm::vec2 origin{0.0f};   // world (x, z) of tile (0, 0)'s north-west corner
    std::vector<TileTop> tops;
    std::vector<float> step;   // [tile * 8 + dir]: height change crossing into that neighbour, m (+ up); NaN: no link
    std::vector<float> length; // [tile * 8 + dir]: distance between the two centres, m (with the height)

    static CostMap build(const TerrainSource& source, float tileSize = 1.0f, glm::vec2 origin = glm::vec2(0.0f));

    int tileCount() const { return width * height; }
    bool inside(int x, int z) const { return x >= 0 && z >= 0 && x < width && z < height; }
    int index(int x, int z) const { return z * width + x; }
    glm::ivec2 coords(int i) const { return {i % width, i / width}; }
    bool linked(int i, int d) const { return !std::isnan(step[static_cast<size_t>(i * kDirCount + d)]); }
    bool passable(int i) const { return tops[static_cast<size_t>(i)].passable; }

    // The tile under a world point (may be outside the map: check inside()).
    glm::ivec2 tileAt(float worldX, float worldZ) const;
    // A tile's centre node in the world.
    glm::vec3 centre(int i) const;
    // The ground height at a world point, from the tile's corners (bilinear); 0 off the map.
    float heightAt(float worldX, float worldZ) const;
};

} // namespace dangine::flowfield
