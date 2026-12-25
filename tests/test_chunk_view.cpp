#include <dangine/editor/chunk_view.h>

#include <doctest/doctest.h>

#include <cmath>

namespace {

using Info = dangine::ChunkStreamer::ChunkInfo;

// A flat field of `cols` x `rows` cells (2 m) at height 1, or a slope rising 0.5 m per metre along x.
dangine::Heightfield field(int cols, int rows, bool slope = false) {
    dangine::Heightfield hf;
    hf.cols = cols + 1;
    hf.rows = rows + 1;
    hf.cellSize = 2.0f;
    hf.heights.resize(static_cast<std::size_t>(hf.cols * hf.rows));
    for (int r = 0; r < hf.rows; ++r)
        for (int c = 0; c < hf.cols; ++c) hf.heights[static_cast<std::size_t>(r * hf.cols + c)] = slope ? static_cast<float>(c) : 1.0f;
    return hf;
}

} // namespace

TEST_CASE("chunk view: colours by state and detail") {
    CHECK(dangine::chunkColour({{0, 0}, Info::State::Loaded, 1}) == 0);
    CHECK(dangine::chunkColour({{0, 0}, Info::State::Loaded, 2}) == 1);
    CHECK(dangine::chunkColour({{0, 0}, Info::State::Loaded, 4}) == 2);
    CHECK(dangine::chunkColour({{0, 0}, Info::State::Loaded, 8}) == 3);
    CHECK(dangine::chunkColour({{0, 0}, Info::State::Loading, 1}) == 4);
    CHECK(dangine::chunkColour({{0, 0}, Info::State::Queued, 8}) == 5);
    CHECK(dangine::chunkPalette().size() == 6);
}

TEST_CASE("chunk view: a whole chunk is outlined one segment per cell, inset, over the ground") {
    const dangine::Heightfield hf = field(32, 32);
    const std::vector<dangine::ChunkLine> lines = dangine::chunkLines(hf, {{{1, 0}, Info::State::Loaded, 2}}, {0, 0, 32, 32}, 0.5f, 0.2f);
    REQUIRE(lines.size() == 4 * 16);
    for (const dangine::ChunkLine& l : lines) {
        CHECK(l.colour == 1);
        for (const glm::vec3& p : {l.a, l.b}) {
            CHECK(p.y == doctest::Approx(1.2f));
            CHECK(p.x >= 32.5f - 1e-4f); // chunk 1 starts at 16 cells x 2 m, inset 0.5
            CHECK(p.x <= 63.5f + 1e-4f);
            CHECK(p.z >= 0.5f - 1e-4f);
            CHECK(p.z <= 31.5f + 1e-4f);
        }
    }
    // The outline closes: each segment ends where the next begins.
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const glm::vec3 end = lines[i].b, next = lines[(i + 1) % lines.size()].a;
        CHECK(glm::length(end - next) < 1e-4f);
    }
}

TEST_CASE("chunk view: chunks are clipped to the world, and outlines follow the slope") {
    const dangine::Heightfield hf = field(20, 20, true);
    // Chunk (1, 1) holds only cells 16..19 of a 20-cell world: 4 segments a side.
    const std::vector<dangine::ChunkLine> lines = dangine::chunkLines(hf, {{{1, 1}, Info::State::Queued, 1}}, {0, 0, 20, 20}, 0.0f, 0.0f);
    REQUIRE(lines.size() == 4 * 4);
    for (const dangine::ChunkLine& l : lines) {
        CHECK(l.colour == 5);
        CHECK(l.a.y == doctest::Approx(l.a.x * 0.5f)); // on the slope
    }
    CHECK(dangine::chunkLines(hf, {{{3, 3}, Info::State::Loaded, 1}}, {0, 0, 20, 20}).empty()); // outside the world
}
