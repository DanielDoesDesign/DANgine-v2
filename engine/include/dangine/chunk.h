#pragma once
// Terrain chunks (docs/design/STREAMING.md, stage 2): the key and the maths every chunk module
// shares. A chunk is kChunkCells x kChunkCells heightfield cells (32 m at the overworld's 2 m cells);
// neighbours share their edge vertices, so seams are continuous.
#include <dangine/heightfield.h>

#include <cmath>
#include <compare>

namespace dangine {

inline constexpr int kChunkCells = 16;

struct ChunkKey {
    int cx = 0, cz = 0;
    auto operator<=>(const ChunkKey&) const = default;
};

// Side of a chunk in metres.
inline float chunkSize(float cellSize) { return cellSize * static_cast<float>(kChunkCells); }

// The chunk holding world point (x, z).
inline ChunkKey chunkOf(float x, float z, float cellSize) {
    const float s = chunkSize(cellSize);
    return {static_cast<int>(std::floor(x / s)), static_cast<int>(std::floor(z / s))};
}

// The chunk's cells in the heightfield grid (cell (0, 0) at world (0, 0)).
inline HeightfieldCellRect chunkCells(ChunkKey k) {
    return {k.cx * kChunkCells, k.cz * kChunkCells, kChunkCells, kChunkCells};
}

} // namespace dangine
