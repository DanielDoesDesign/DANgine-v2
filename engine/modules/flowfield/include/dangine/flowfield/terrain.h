#pragma once
// The ground a flow field is built over: a grid of tiles, each with the heights of its top's four
// corners, the height of its centre and whether it can be walked at all. Tile (x, z) covers world
// [x, x+1) x [z, z+1) in tile units; north is -z. A game feeds its own level through TerrainSource
// (Squadfare: the tiles module); HeightGrid is the plain in-memory one, for tests and snapshots.
//
//   flowfield::HeightGrid g(16, 16);           // flat ground at height 0
//   g.setFlat(5, 3, 1.0f);                       // a 1 m block
//   g.setBlocked(6, 3);                          // a wall
//   g.setRamp(7, 3, 0.0f, 1.0f, flowfield::kEast); // rising toward +x
#include <glm/vec2.hpp>

#include <array>
#include <vector>

namespace dangine::flowfield {

// The eight neighbours, orthogonal first. North is -z.
enum Dir : int { kNorth, kEast, kSouth, kWest, kNorthEast, kSouthEast, kSouthWest, kNorthWest };
inline constexpr int kDirCount = 8;
inline constexpr glm::ivec2 kDirOffset[kDirCount] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
constexpr int opposite(int d) { return d < 4 ? (d + 2) % 4 : 4 + (d - 4 + 2) % 4; }
constexpr bool diagonal(int d) { return d >= 4; }

// Corners of a tile's top, clockwise from north-west.
enum Corner : int { kNW, kNE, kSE, kSW };

// One tile's walkable top.
struct TileTop {
    std::array<float, 4> corners{}; // heights in metres, Corner order
    float centre = 0.0f;            // height at the middle (where a node stands)
    bool passable = true;           // false: never entered (walls, water...)

    static TileTop flat(float height) { return {{height, height, height, height}, height, true}; }
};

// Where a flow field reads the ground. Read on a worker thread while a map builds: an implementation
// must not change underneath (FlowFields copies a source into a HeightGrid before building).
class TerrainSource {
public:
    virtual ~TerrainSource() = default;
    virtual glm::ivec2 size() const = 0;               // tiles across (x) and down (z)
    virtual TileTop top(int x, int z) const = 0;       // 0 <= x < size.x, 0 <= z < size.y
};

// Tiles in memory, row-major (z, then x).
class HeightGrid final : public TerrainSource {
public:
    HeightGrid() = default;
    HeightGrid(int width, int height, float groundHeight = 0.0f);
    static HeightGrid copyOf(const TerrainSource& source);

    glm::ivec2 size() const override { return {width_, height_}; }
    TileTop top(int x, int z) const override { return tops_[static_cast<size_t>(z * width_ + x)]; }

    bool inside(int x, int z) const { return x >= 0 && z >= 0 && x < width_ && z < height_; }
    void set(int x, int z, const TileTop& t);
    void setFlat(int x, int z, float height);       // keeps passable
    void setBlocked(int x, int z, bool blocked = true);
    // A slope from `low` to `high`, rising toward `up` (an orthogonal Dir): the edge it rises to is at `high`.
    void setRamp(int x, int z, float low, float high, Dir up);
    void fillRect(int x0, int z0, int x1, int z1, float height); // inclusive, flat
    void blockRect(int x0, int z0, int x1, int z1);              // inclusive

private:
    int width_ = 0, height_ = 0;
    std::vector<TileTop> tops_;
};

} // namespace dangine::flowfield
