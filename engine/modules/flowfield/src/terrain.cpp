#include <dangine/flowfield/terrain.h>

namespace dangine::flowfield {

HeightGrid::HeightGrid(int width, int height, float groundHeight)
    : width_(width > 0 ? width : 0), height_(height > 0 ? height : 0),
      tops_(static_cast<size_t>(width_) * static_cast<size_t>(height_), TileTop::flat(groundHeight)) {}

HeightGrid HeightGrid::copyOf(const TerrainSource& source) {
    const glm::ivec2 s = source.size();
    HeightGrid g(s.x, s.y);
    for (int z = 0; z < g.height_; ++z)
        for (int x = 0; x < g.width_; ++x) g.tops_[static_cast<size_t>(z * g.width_ + x)] = source.top(x, z);
    return g;
}

void HeightGrid::set(int x, int z, const TileTop& t) {
    if (inside(x, z)) tops_[static_cast<size_t>(z * width_ + x)] = t;
}

void HeightGrid::setFlat(int x, int z, float height) {
    if (!inside(x, z)) return;
    TileTop& t = tops_[static_cast<size_t>(z * width_ + x)];
    const bool passable = t.passable;
    t = TileTop::flat(height);
    t.passable = passable;
}

void HeightGrid::setBlocked(int x, int z, bool blocked) {
    if (inside(x, z)) tops_[static_cast<size_t>(z * width_ + x)].passable = !blocked;
}

void HeightGrid::setRamp(int x, int z, float low, float high, Dir up) {
    if (!inside(x, z)) return;
    TileTop t = TileTop::flat(low);
    t.passable = tops_[static_cast<size_t>(z * width_ + x)].passable;
    switch (up) {
    case kNorth: t.corners[kNW] = t.corners[kNE] = high; break;
    case kEast: t.corners[kNE] = t.corners[kSE] = high; break;
    case kSouth: t.corners[kSE] = t.corners[kSW] = high; break;
    default: t.corners[kSW] = t.corners[kNW] = high; break;
    }
    t.centre = 0.5f * (low + high);
    tops_[static_cast<size_t>(z * width_ + x)] = t;
}

void HeightGrid::fillRect(int x0, int z0, int x1, int z1, float height) {
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) setFlat(x, z, height);
}

void HeightGrid::blockRect(int x0, int z0, int x1, int z1) {
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) setBlocked(x, z);
}

} // namespace dangine::flowfield
