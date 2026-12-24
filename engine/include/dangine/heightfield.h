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
// Blends the terrain toward `height` inside `radius`, fully flat within `radius * inner`.
void flattenHeightfield(Heightfield& hf, glm::vec2 centerXZ, float radius, float height, float inner = 0.6f);

// Two triangles per cell, CCW from above; UV repeats every `uvScale` metres.
// `color(position, normal)` gives each vertex colour (baked light, tint); default white.
MeshData buildHeightfieldMesh(const Heightfield& hf, float uvScale,
                              const std::function<glm::vec4(const glm::vec3&, const glm::vec3&)>& color = {});

} // namespace dangine
