#include <dangine/occupancy/grid.h>

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace dangine {

namespace {
// Squadfare's NEIGHBOUR_OFFSETS (WorldData.gd), in its order; y is z (north = -z).
constexpr std::array<glm::ivec2, 8> kNeighbours{{{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}}};
} // namespace

void OccupancyGrid::reset(glm::vec2 min, glm::vec2 max, float cellSize) {
    min_ = min;
    cell_ = cellSize > 0.0f ? cellSize : kOccCellSize;
    const glm::vec2 extent = glm::max(max - min, glm::vec2(0.0f));
    size_ = glm::ivec2(static_cast<int>(std::ceil(extent.x / cell_ - 1e-4f)), static_cast<int>(std::ceil(extent.y / cell_ - 1e-4f)));
    cells_.assign(static_cast<std::size_t>(size_.x) * size_.y, kNoEntity);
    seen_.assign(cells_.size(), 0);
    stamp_ = 0;
    count_ = 0;
}

void OccupancyGrid::clear() {
    std::fill(cells_.begin(), cells_.end(), kNoEntity);
    count_ = 0;
}

glm::ivec2 OccupancyGrid::cellAt(const glm::vec3& p) const {
    return {static_cast<int>(std::floor((p.x - min_.x) / cell_)), static_cast<int>(std::floor((p.z - min_.y) / cell_))};
}

glm::ivec2 OccupancyGrid::clampCell(glm::ivec2 c) const {
    return glm::clamp(c, glm::ivec2(0), glm::max(size_ - 1, glm::ivec2(0)));
}

glm::vec3 OccupancyGrid::centre(glm::ivec2 c, float y) const {
    return {min_.x + (static_cast<float>(c.x) + 0.5f) * cell_, y, min_.y + (static_cast<float>(c.y) + 0.5f) * cell_};
}

bool OccupancyGrid::claim(glm::ivec2 c, EntityId e) {
    if (!inside(c) || e == kNoEntity) return false;
    EntityId& slot = cells_[index(c)];
    if (slot == e) return true;
    if (slot != kNoEntity) return false;
    slot = e;
    ++count_;
    return true;
}

void OccupancyGrid::release(glm::ivec2 c, EntityId e) {
    if (!inside(c)) return;
    EntityId& slot = cells_[index(c)];
    if (slot != e || e == kNoEntity) return;
    slot = kNoEntity;
    --count_;
}

std::optional<glm::ivec2> OccupancyGrid::nearestFree(glm::ivec2 start) const {
    if (cells_.empty() || count_ >= cells_.size()) return std::nullopt;
    start = clampCell(start);
    if (isFree(start)) return start;
    if (++stamp_ == 0) { // wrapped: forget every old mark
        std::fill(seen_.begin(), seen_.end(), 0);
        stamp_ = 1;
    }
    queue_.clear();
    queue_.push_back(start);
    seen_[index(start)] = stamp_;
    for (std::size_t head = 0; head < queue_.size(); ++head) {
        const glm::ivec2 at = queue_[head];
        for (const glm::ivec2 off : kNeighbours) {
            const glm::ivec2 nb = at + off;
            if (!inside(nb) || seen_[index(nb)] == stamp_) continue;
            if (cells_[index(nb)] == kNoEntity) return nb;
            seen_[index(nb)] = stamp_;
            queue_.push_back(nb);
        }
    }
    return std::nullopt;
}

} // namespace dangine
