#pragma once
// Heightfield terrain for open areas: a regular grid of heights over X/Z.
// Generate with makeNoiseHeightfield, shape it (flatten plots/paths), mesh it with
// buildHeightfieldMesh and give it to CollisionWorld::setTerrain so characters walk on it.
#include <dangine/renderer.h>

#include <functional>
#include <vector>

namespace dangine {

// The terrain: heights on a regular grid. Query it with heightAt / normalAt; the physics world
// uses it as ground.
struct Heightfield {
    int cols = 0, rows = 0;    // vertices along X and Z
    float cellSize = 2.0f;     // metres between vertices
    glm::vec3 origin{0.0f};    // world position of vertex (0, 0)
    std::vector<float> heights; // rows * cols, row-major (z then x)

    float width() const { return static_cast<float>(cols - 1) * cellSize; }
    float depth() const { return static_cast<float>(rows - 1) * cellSize; }
    float& at(int c, int r) { return heights[static_cast<std::size_t>(r) * cols + c]; }
    float at(int c, int r) const { return heights[static_cast<std::size_t>(r) * cols + c]; }
    // Interpolated over the triangle containing (x, z), matching the mesh exactly; clamped at the edges.
    float heightAt(float x, float z) const;
    glm::vec3 normalAt(float x, float z) const;
};

// Inputs to makeNoiseHeightfield.
struct NoiseTerrainSettings {
    int cols = 129, rows = 129;
    float cellSize = 2.0f;
    std::uint32_t seed = 1;
    float amplitude = 6.0f;  // metres, roughly peak-to-valley / 2
    float wavelength = 60.0f; // metres for the base octave
    int octaves = 4;
};

// Fractal value noise, deterministic for a seed.
Heightfield makeNoiseHeightfield(const NoiseTerrainSettings& settings);

// A rectangle of cells in a heightfield's grid: cells [firstCol, firstCol + cols) x [firstRow, firstRow + rows),
// so cols + 1 by rows + 1 vertices. Neighbouring chunks share their edge vertices.
struct HeightfieldCellRect {
    int firstCol = 0, firstRow = 0;
    int cols = 0, rows = 0;
};

// One chunk of the terrain makeNoiseHeightfield(settings) would make: (rect.cols + 1) x (rect.rows + 1)
// vertices whose heights equal the full field's over that window, with origin at vertex (firstCol, firstRow).
// settings.cols / rows are ignored, so the window may lie outside them (an unbounded world).
Heightfield makeNoiseHeightfieldChunk(const NoiseTerrainSettings& settings, const HeightfieldCellRect& rect);
// Blends the terrain toward `height` inside `radius`, fully flat within `radius * inner`.
void flattenHeightfield(Heightfield& hf, glm::vec2 centerXZ, float radius, float height, float inner = 0.6f);

// Two triangles per cell, CCW from above; UV repeats every `uvScale` metres.
// `color(position, normal)` gives each vertex colour (baked light, tint); default white.
MeshData buildHeightfieldMesh(const Heightfield& hf, float uvScale,
                              const std::function<glm::vec4(const glm::vec3&, const glm::vec3&)>& color = {});

// Options for buildHeightfieldChunkMesh.
struct HeightfieldChunkMeshOptions {
    float uvScale = 4.0f;
    // Use every lodStep-th vertex (1 = full detail). The rect's last row and column are always kept,
    // so the border lines up with any neighbour.
    int lodStep = 1;
    // > 0: a vertical strip this many metres deep hangs from the chunk border (facing out), hiding the
    // cracks where a neighbour at another LOD meets this chunk.
    float skirtDepth = 0.0f;
};

// The mesh for one cell rect of `hf` (clamped to it), in world space; same triangles, normals, UVs and
// colours as buildHeightfieldMesh over that rect when lodStep is 1. Skirt vertices copy the normal and
// colour of the border vertex above them.
MeshData buildHeightfieldChunkMesh(const Heightfield& hf, const HeightfieldCellRect& rect,
                                   const HeightfieldChunkMeshOptions& options = {},
                                   const std::function<glm::vec4(const glm::vec3&, const glm::vec3&)>& color = {});

} // namespace dangine
