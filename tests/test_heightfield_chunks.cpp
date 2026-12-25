#include <doctest/doctest.h>

#include <dangine/heightfield.h>

#include <glm/geometric.hpp>

namespace {

dangine::NoiseTerrainSettings settings() {
    dangine::NoiseTerrainSettings s;
    s.cols = 65;
    s.rows = 49;
    s.cellSize = 2.0f;
    s.seed = 7;
    return s;
}

// Index of the full-detail grid vertex (i, j) in a chunk mesh with `nc` vertices per row.
const dangine::Vertex& gridVertex(const dangine::MeshData& m, int nc, int i, int j) {
    return m.vertices[static_cast<std::size_t>(j) * nc + i];
}

} // namespace

TEST_CASE("noise heightfield chunks equal the full field over their window") {
    const dangine::NoiseTerrainSettings s = settings();
    const dangine::Heightfield full = dangine::makeNoiseHeightfield(s);
    const int chunk = 16;
    for (int r0 = 0; r0 + chunk < s.rows; r0 += chunk) {
        for (int c0 = 0; c0 + chunk < s.cols; c0 += chunk) {
            const dangine::Heightfield hf = dangine::makeNoiseHeightfieldChunk(s, {c0, r0, chunk, chunk});
            REQUIRE(hf.cols == chunk + 1);
            REQUIRE(hf.rows == chunk + 1);
            CHECK(hf.cellSize == s.cellSize);
            CHECK(hf.origin.x == static_cast<float>(c0) * s.cellSize);
            CHECK(hf.origin.z == static_cast<float>(r0) * s.cellSize);
            for (int r = 0; r < hf.rows; ++r)
                for (int c = 0; c < hf.cols; ++c) REQUIRE(hf.at(c, r) == full.at(c0 + c, r0 + r));
        }
    }
    // Shared edges of neighbours: the right column of one is the left column of the next, the bottom row the top.
    const dangine::Heightfield a = dangine::makeNoiseHeightfieldChunk(s, {16, 16, chunk, chunk});
    const dangine::Heightfield right = dangine::makeNoiseHeightfieldChunk(s, {32, 16, chunk, chunk});
    const dangine::Heightfield below = dangine::makeNoiseHeightfieldChunk(s, {16, 32, chunk, chunk});
    for (int k = 0; k <= chunk; ++k) {
        CHECK(a.at(chunk, k) == right.at(0, k));
        CHECK(a.at(k, chunk) == below.at(k, 0));
    }
    // World-space heights agree where the chunks touch.
    CHECK(a.heightAt(a.origin.x + a.width(), a.origin.z + 5.0f) == doctest::Approx(right.heightAt(right.origin.x, right.origin.z + 5.0f)));
}

TEST_CASE("noise heightfield chunks work outside the settings' size and at negative cells") {
    dangine::NoiseTerrainSettings s = settings();
    const dangine::Heightfield far = dangine::makeNoiseHeightfieldChunk(s, {-8, -8, 8, 8});
    const dangine::Heightfield next = dangine::makeNoiseHeightfieldChunk(s, {0, 0, 8, 8});
    CHECK(far.at(8, 8) == next.at(0, 0)); // the one shared corner
    for (int k = 0; k <= 8; ++k) CHECK(far.at(k, 8) == dangine::makeNoiseHeightfieldChunk(s, {-8, 0, 8, 8}).at(k, 0));
    CHECK(far.origin.x == -16.0f);
    // A big field computed whole agrees with a chunk lying past a small field's bounds.
    s.cols = s.rows = 200;
    const dangine::Heightfield big = dangine::makeNoiseHeightfield(s);
    s.cols = s.rows = 3; // ignored by the chunk
    const dangine::Heightfield beyond = dangine::makeNoiseHeightfieldChunk(s, {150, 170, 10, 10});
    for (int r = 0; r <= 10; ++r)
        for (int c = 0; c <= 10; ++c) REQUIRE(beyond.at(c, r) == big.at(150 + c, 170 + r));
}

TEST_CASE("heightfield chunk mesh: counts, full detail and LOD") {
    const dangine::Heightfield hf = dangine::makeNoiseHeightfield(settings());
    // Full detail, no skirt: (n+1)^2 vertices, 2 n^2 triangles.
    dangine::MeshData m = dangine::buildHeightfieldChunkMesh(hf, {16, 16, 16, 16});
    CHECK(m.vertices.size() == 17u * 17u);
    CHECK(m.indices.size() == 3u * 2u * 16u * 16u);

    // LOD 4: every 4th vertex -> 5 x 5.
    dangine::HeightfieldChunkMeshOptions lod;
    lod.lodStep = 4;
    m = dangine::buildHeightfieldChunkMesh(hf, {16, 16, 16, 16}, lod);
    CHECK(m.vertices.size() == 5u * 5u);
    CHECK(m.indices.size() == 3u * 2u * 4u * 4u);

    // A step that does not divide the rect keeps the last line: 16 / 5 -> 0,5,10,15,16 = 5 lines.
    lod.lodStep = 5;
    m = dangine::buildHeightfieldChunkMesh(hf, {0, 0, 16, 16}, lod);
    CHECK(m.vertices.size() == 5u * 5u);
    CHECK(m.vertices.back().position.x == doctest::Approx(32.0f));

    // Skirt: one copy of each border vertex per side, two triangles per border segment.
    lod.lodStep = 4;
    lod.skirtDepth = 1.5f;
    m = dangine::buildHeightfieldChunkMesh(hf, {16, 16, 16, 16}, lod);
    CHECK(m.vertices.size() == 5u * 5u + 4u * 5u);
    CHECK(m.indices.size() == 3u * (2u * 4u * 4u + 4u * 2u * 4u));
    // Skirt vertices hang skirtDepth below the border vertex they copy.
    CHECK(m.vertices[25].position.y == doctest::Approx(m.vertices[0].position.y - 1.5f));
    CHECK(m.vertices[25].position.x == m.vertices[0].position.x);
    // Every skirt triangle faces out of the chunk (its normal points away from the chunk centre).
    const glm::vec3 centre(48.0f, 0.0f, 48.0f);
    for (std::size_t t = 3u * 2u * 4u * 4u; t < m.indices.size(); t += 3) {
        const glm::vec3 a = m.vertices[m.indices[t]].position, b = m.vertices[m.indices[t + 1]].position,
                        c = m.vertices[m.indices[t + 2]].position;
        const glm::vec3 n = glm::cross(b - a, c - a);
        const glm::vec3 mid = (a + b + c) / 3.0f - centre;
        REQUIRE(glm::dot(glm::vec3(n.x, 0.0f, n.z), glm::vec3(mid.x, 0.0f, mid.z)) > 0.0f);
    }
    // Terrain triangles still face up.
    for (std::size_t t = 0; t < 3u * 2u * 4u * 4u; t += 3) {
        const glm::vec3 a = m.vertices[m.indices[t]].position, b = m.vertices[m.indices[t + 1]].position,
                        c = m.vertices[m.indices[t + 2]].position;
        REQUIRE(glm::cross(b - a, c - a).y > 0.0f);
    }
}

TEST_CASE("heightfield chunk mesh matches the whole mesh and neighbours share edge vertices") {
    const dangine::Heightfield hf = dangine::makeNoiseHeightfield(settings());
    const dangine::MeshData whole = dangine::buildHeightfieldMesh(hf, 4.0f);
    const auto colour = [](const glm::vec3& p, const glm::vec3&) { return glm::vec4(p.y, 0.0f, 0.0f, 1.0f); };
    const dangine::MeshData a = dangine::buildHeightfieldChunkMesh(hf, {16, 16, 16, 16}, {}, colour);
    const dangine::MeshData right = dangine::buildHeightfieldChunkMesh(hf, {32, 16, 16, 16}, {}, colour);
    const dangine::MeshData below = dangine::buildHeightfieldChunkMesh(hf, {16, 32, 16, 16}, {}, colour);
    const int nc = 17;
    // Same vertices as the whole field's mesh over the rect.
    for (int j = 0; j < nc; ++j) {
        for (int i = 0; i < nc; ++i) {
            const dangine::Vertex& v = gridVertex(a, nc, i, j);
            const dangine::Vertex& w = whole.vertices[static_cast<std::size_t>(16 + j) * hf.cols + 16 + i];
            REQUIRE(v.position == w.position);
            REQUIRE(v.normal == w.normal);
            REQUIRE(v.uv == w.uv);
            REQUIRE(v.color.r == v.position.y);
        }
    }
    // Shared edges coincide exactly (position, normal, uv), so there is no seam.
    for (int k = 0; k < nc; ++k) {
        const dangine::Vertex& ar = gridVertex(a, nc, nc - 1, k);
        const dangine::Vertex& rl = gridVertex(right, nc, 0, k);
        CHECK(ar.position == rl.position);
        CHECK(ar.normal == rl.normal);
        CHECK(ar.uv == rl.uv);
        const dangine::Vertex& ab = gridVertex(a, nc, k, nc - 1);
        const dangine::Vertex& bt = gridVertex(below, nc, k, 0);
        CHECK(ab.position == bt.position);
        CHECK(ab.normal == bt.normal);
    }
    // Chunks meshed from their own chunk heightfields line up too (positions; normals at the border are
    // one-sided there, since a chunk heightfield has no neighbour heights).
    const dangine::NoiseTerrainSettings s = settings();
    const dangine::Heightfield ha = dangine::makeNoiseHeightfieldChunk(s, {16, 16, 16, 16});
    const dangine::Heightfield hr = dangine::makeNoiseHeightfieldChunk(s, {32, 16, 16, 16});
    const dangine::MeshData ma = dangine::buildHeightfieldChunkMesh(ha, {0, 0, 16, 16});
    const dangine::MeshData mr = dangine::buildHeightfieldChunkMesh(hr, {0, 0, 16, 16});
    for (int k = 0; k < nc; ++k) CHECK(gridVertex(ma, nc, nc - 1, k).position == gridVertex(mr, nc, 0, k).position);
    // A rect past the field is clamped to it.
    const dangine::MeshData clamped = dangine::buildHeightfieldChunkMesh(hf, {56, 40, 16, 16});
    CHECK(clamped.vertices.size() == 9u * 9u);
}
