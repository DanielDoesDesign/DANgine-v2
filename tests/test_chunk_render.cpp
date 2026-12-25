#include <doctest/doctest.h>

#include <dangine/chunk_render.h>

#include <algorithm>
#include <cmath>
#include <set>

TEST_CASE("chunk ring distance is the Chebyshev distance to the chunk's centre, in chunks") {
    const float cell = 2.0f; // 32 m chunks
    CHECK(dangine::chunkRingDistance({0, 0}, {16, 5, 16}, cell) == doctest::Approx(0.0f));
    CHECK(dangine::chunkRingDistance({2, 0}, {16, 5, 16}, cell) == doctest::Approx(2.0f));
    CHECK(dangine::chunkRingDistance({1, -3}, {16, 0, 16}, cell) == doctest::Approx(3.0f));
    CHECK(dangine::chunkRingDistance({-1, 0}, {0, 0, 16}, cell) == doctest::Approx(0.5f)); // on the border: half a chunk
}

TEST_CASE("chunk LOD steps by ring: 1 near, then 2, 4 and 8 in the far ring") {
    CHECK(dangine::chunkLodStep(0.0f) == 1);
    CHECK(dangine::chunkLodStep(1.0f) == 1);
    CHECK(dangine::chunkLodStep(2.0f) == 2);
    CHECK(dangine::chunkLodStep(3.0f) == 2);
    CHECK(dangine::chunkLodStep(4.0f) == 4);
    CHECK(dangine::chunkLodStep(5.0f) == 4);
    CHECK(dangine::chunkLodStep(6.0f) == 8);
    CHECK(dangine::chunkLodStep(40.0f) == 8);
    // Steps never fall as the distance grows.
    int last = 1;
    for (float d = 0.0f; d < 10.0f; d += 0.01f) {
        const int s = dangine::chunkLodStep(d);
        CHECK(s >= last);
        last = s;
    }
}

TEST_CASE("chunk LOD keeps its step within the margin of a boundary (hysteresis)") {
    const dangine::ChunkLodRings rings; // boundary 1 -> 2 at 1.5, margin 0.25
    CHECK(dangine::chunkLodStep(1.6f, 1) == 1); // just past: stays fine
    CHECK(dangine::chunkLodStep(1.8f, 1) == 2); // past the margin: coarser
    CHECK(dangine::chunkLodStep(1.4f, 2) == 2); // just inside: stays coarse
    CHECK(dangine::chunkLodStep(1.2f, 2) == 1);
    CHECK(dangine::chunkLodStep(1.6f, 0) == 2); // no mesh yet: the plain rule
    CHECK(dangine::chunkLodStep(1.0f, 8) == 1); // far from its step: straight to the right one
    CHECK(dangine::chunkLodStep(3.6f, 2, rings) == 2);
    CHECK(dangine::chunkLodStep(3.4f, 4, rings) == 4);

    // An eye wobbling across a boundary by less than the margin rebuilds the chunk once, not every time.
    for (const float boundary : {rings.full, rings.half, rings.quarter}) {
        int step = dangine::chunkLodStep(boundary - 0.5f), rebuilds = 0;
        for (int i = 0; i < 200; ++i) {
            const float d = boundary + 0.2f * std::sin(static_cast<float>(i) * 0.7f) + (i > 100 ? 0.3f : 0.0f);
            const int next = dangine::chunkLodStep(d, step);
            if (next != step) ++rebuilds, step = next;
        }
        CHECK(rebuilds <= 2); // in (its first swap), then out past the margin at most once more
        CHECK(step == dangine::chunkLodStep(boundary + 0.5f));
    }
}

TEST_CASE("chunk mesh options: LOD by the eye's ring, skirts that grow with the step") {
    const float cell = 2.0f;
    const glm::vec3 eye{16, 3, 16}; // centre of chunk (0, 0)
    const auto near = dangine::chunkMeshOptions({0, 0}, eye, cell);
    CHECK(near.lodStep == 1);
    CHECK(near.skirtDepth > 0.0f);
    CHECK(dangine::chunkMeshOptions({2, 1}, eye, cell).lodStep == 2);
    CHECK(dangine::chunkMeshOptions({-4, 0}, eye, cell).lodStep == 4);
    CHECK(dangine::chunkMeshOptions({0, 9}, eye, cell).lodStep == 8);
    CHECK(dangine::chunkMeshOptions({0, 9}, eye, cell).skirtDepth > dangine::chunkMeshOptions({-4, 0}, eye, cell).skirtDepth);
    // Hysteresis passes through: 1.6 chunks away (just past 1.5), a step-1 chunk keeps step 1.
    const glm::vec3 eye2{16 + 32 * -0.6f, 3, 16}; // chunk (1, 0) is 1.6 away
    CHECK(dangine::chunkMeshOptions({1, 0}, eye2, cell).lodStep == 2);
    CHECK(dangine::chunkMeshOptions({1, 0}, eye2, cell, 1).lodStep == 1);
}

TEST_CASE("chunk skirts are deep enough for the crack to a neighbour one step coarser") {
    dangine::NoiseTerrainSettings s; // the overworld's noise, steepened (biomes scale heights up to 1.5x)
    s.cols = s.rows = 129;
    s.cellSize = 2.0f;
    s.seed = 7;
    s.amplitude = 9.0f;
    s.wavelength = 55.0f;
    const dangine::Heightfield hf = dangine::makeNoiseHeightfield(s);
    for (const int step : {1, 2, 4}) {
        const int coarse = step * 2;
        const dangine::HeightfieldChunkMeshOptions o = dangine::chunkMeshOptions({step == 1 ? 0 : step == 2 ? 2 : 4, 0}, {16, 0, 16}, s.cellSize);
        REQUIRE(o.lodStep == step);
        const float skirt = o.skirtDepth;
        float worst = 0.0f;
        for (int line = 0; line < s.rows; line += dangine::kChunkCells) { // every chunk border along x
            for (int c = 0; c + coarse < s.cols; c += coarse) {
                const float a = hf.at(c, line), b = hf.at(c + coarse, line);
                for (int k = step; k < coarse; k += step) {
                    const float straight = a + (b - a) * static_cast<float>(k) / static_cast<float>(coarse);
                    worst = std::max(worst, std::abs(hf.at(c + k, line) - straight));
                }
            }
        }
        INFO("step " << step << ": worst crack " << worst << " m, skirt " << skirt << " m");
        CHECK(worst > 0.0f);
        CHECK(worst < skirt);
    }
}

TEST_CASE("far ring chunks: the rings past the load radius, nearest first, each chunk once") {
    const dangine::ChunkKey centre{3, -2};
    const std::vector<dangine::ChunkKey> keys = dangine::farRingChunks(centre, 2, 4);
    CHECK(keys.size() == static_cast<std::size_t>(9 * 9 - 5 * 5));
    const std::set<dangine::ChunkKey> unique(keys.begin(), keys.end());
    CHECK(unique.size() == keys.size());
    int last = 0;
    for (const dangine::ChunkKey& k : keys) {
        const int ring = std::max(std::abs(k.cx - centre.cx), std::abs(k.cz - centre.cz));
        CHECK(ring > 2);
        CHECK(ring <= 4);
        CHECK(ring >= last);
        last = ring;
    }
    CHECK(dangine::farRingChunks(centre, 4, 4).empty());
    CHECK(dangine::farRingChunks(centre, -1, 0).size() == 1);
}
