// Overworld chunk streaming (game/sandbox/src/chunk_stream.h): the ring maths and the worker half of
// a chunk. A chunk built alone matches the whole field's mesh over its cells (normals too, thanks to
// its apron), clips to the world's edge and rebuilds identically.
#include <dangine/chunk_stream.h>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <memory>

namespace {

// A 40 x 40 cell world: chunks 0..2 each way, the last ones 8 cells wide.
std::shared_ptr<const nlohmann::json> level() {
    return std::make_shared<const nlohmann::json>(nlohmann::json{{"terrain", {{"size", 40}, {"cellSize", 2.0}, {"seed", 7}}}});
}

constexpr dangine::HeightfieldCellRect kWorld{0, 0, 40, 40};

} // namespace

TEST_CASE("chunk rings: distance to a chunk, the chunks in range nearest first, clipped to the world") {
    CHECK(dangine::chunkDistance({0, 0}, {10.0f, 10.0f}, 2.0f) == 0.0f); // inside
    CHECK(dangine::chunkDistance({1, 0}, {10.0f, 10.0f}, 2.0f) == doctest::Approx(22.0f)); // chunk 1 starts at x = 32
    CHECK(dangine::chunkDistance({1, 1}, {10.0f, 10.0f}, 2.0f) == doctest::Approx(std::sqrt(2.0f) * 22.0f));

    const std::vector<dangine::ChunkKey> near = dangine::chunksInRange({10.0f, 10.0f}, 25.0f, kWorld, 2.0f);
    REQUIRE(near.size() == 3);
    CHECK(near[0] == dangine::ChunkKey{0, 0});
    CHECK((near[1] == dangine::ChunkKey{0, 1} || near[1] == dangine::ChunkKey{1, 0}));
    // Everything: the 3 x 3 chunks covering 40 cells; nothing outside the world.
    const std::vector<dangine::ChunkKey> all = dangine::chunksInRange({10.0f, 10.0f}, 1e9f, kWorld, 2.0f);
    CHECK(all.size() == 9);
    CHECK(all.front() == dangine::ChunkKey{0, 0});
    CHECK(all.back() == dangine::ChunkKey{2, 2});
    CHECK(dangine::chunksInRange({-500.0f, -500.0f}, 10.0f, kWorld, 2.0f).empty());
}

TEST_CASE("cell rects: intersect, and a heightfield window copies its heights with the origin moved") {
    const dangine::HeightfieldCellRect r = dangine::intersect({30, -1, 18, 18}, kWorld);
    CHECK(r.firstCol == 30);
    CHECK(r.firstRow == 0);
    CHECK(r.cols == 10);
    CHECK(r.rows == 17);
    CHECK(dangine::intersect({50, 0, 4, 4}, kWorld).cols == 0);

    const dangine::Heightfield full = dangine::makeNoiseHeightfield(dangine::noiseSettings(*level()));
    const dangine::Heightfield w = dangine::heightfieldWindow(full, {16, 8, 4, 2});
    REQUIRE(w.cols == 5);
    REQUIRE(w.rows == 3);
    CHECK(w.origin.x == 32.0f);
    CHECK(w.origin.z == 16.0f);
    CHECK(w.at(4, 2) == full.at(20, 10));
}

TEST_CASE("a chunk built alone matches the whole field: heights, tile, mesh positions and normals across seams") {
    const auto lv = level();
    const dangine::Heightfield full = dangine::makeNoiseHeightfield(dangine::noiseSettings(*lv));
    const dangine::MeshData whole = dangine::buildHeightfieldMesh(full, 4.0f);
    const dangine::ChunkBuild build{lv, kWorld, {}, {}, {}}; // default heights: the level's noise
    for (const dangine::ChunkKey k : {dangine::ChunkKey{0, 0}, dangine::ChunkKey{1, 1}, dangine::ChunkKey{2, 1}}) {
        const dangine::ChunkCpu cpu = dangine::buildChunk(k, build);
        const int c0 = k.cx * dangine::kChunkCells, r0 = k.cz * dangine::kChunkCells;
        const int cols = std::min(dangine::kChunkCells, 40 - c0), rows = std::min(dangine::kChunkCells, 40 - r0); // chunk 2 is 8 wide
        REQUIRE(cpu.tile);
        REQUIRE(cpu.tile->cols == cols + 1);
        REQUIRE(cpu.tile->rows == rows + 1);
        CHECK(cpu.tile->origin.x == static_cast<float>(c0) * 2.0f);
        REQUIRE(cpu.mesh.vertices.size() == static_cast<std::size_t>((cols + 1) * (rows + 1)));
        CHECK_FALSE(cpu.edges.vertices.empty());
        for (int j = 0; j <= rows; ++j) {
            for (int i = 0; i <= cols; ++i) {
                REQUIRE(cpu.tile->at(i, j) == full.at(c0 + i, r0 + j));
                const dangine::Vertex& a = cpu.mesh.vertices[static_cast<std::size_t>(j * (cols + 1) + i)];
                const dangine::Vertex& b = whole.vertices[static_cast<std::size_t>((r0 + j) * full.cols + c0 + i)];
                REQUIRE(a.position.x == doctest::Approx(b.position.x));
                REQUIRE(a.position.y == doctest::Approx(b.position.y));
                REQUIRE(a.position.z == doctest::Approx(b.position.z));
                REQUIRE(a.normal.x == doctest::Approx(b.normal.x)); // the apron: no lighting seam at chunk borders
                REQUIRE(a.normal.z == doctest::Approx(b.normal.z));
                REQUIRE(a.uv.x == doctest::Approx(b.uv.x));
            }
        }
    }
}

TEST_CASE("a chunk rebuilds identically, and its hooks shape it: heights over the apron'd cells, vertex colour, LOD") {
    const auto lv = level();
    dangine::ChunkBuild build{lv, kWorld, {}, {}, {}};
    const dangine::ChunkCpu a = dangine::buildChunk({1, 0}, build), b = dangine::buildChunk({1, 0}, build);
    REQUIRE(a.mesh.vertices.size() == b.mesh.vertices.size());
    for (std::size_t i = 0; i < a.mesh.vertices.size(); ++i) REQUIRE(a.mesh.vertices[i].position == b.mesh.vertices[i].position);
    CHECK(a.mesh.indices == b.mesh.indices);

    dangine::HeightfieldCellRect asked{};
    build.heights = [&](const nlohmann::json&, const dangine::HeightfieldCellRect& cells) {
        asked = cells;
        dangine::Heightfield flat;
        flat.cols = cells.cols + 1;
        flat.rows = cells.rows + 1;
        flat.cellSize = 2.0f;
        flat.origin = {static_cast<float>(cells.firstCol) * 2.0f, 0.0f, static_cast<float>(cells.firstRow) * 2.0f};
        flat.heights.assign(static_cast<std::size_t>(flat.cols) * flat.rows, 3.0f);
        return flat;
    };
    build.vertexColor = [](const glm::vec3&, const glm::vec3&) { return glm::vec4(0.5f, 0.25f, 0.0f, 1.0f); };
    build.mesh.lodStep = 4;
    const dangine::ChunkCpu c = dangine::buildChunk({1, 0}, build);
    CHECK(asked.firstCol == 15); // one cell either side, clipped at the world's top edge
    CHECK(asked.firstRow == 0);
    CHECK(asked.cols == 18);
    CHECK(asked.rows == 17);
    CHECK(c.mesh.vertices.size() == 5u * 5u);
    CHECK(c.mesh.vertices.front().position.y == 3.0f);
    CHECK(c.mesh.vertices.front().color.y == 0.25f);
    CHECK(c.tile->cols == 17); // collision keeps full detail
    CHECK(c.tile->at(16, 16) == 3.0f);
}
