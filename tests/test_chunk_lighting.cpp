// Terrain colours per overworld chunk (game/sandbox/src/chunk_lighting.h): a chunk coloured from its own
// copy of the nearby lights and walk grid matches the whole terrain everywhere, so shared edges have no seams.
#include <dangine/chunk_lighting.h>

#include <doctest/doctest.h>

#include <map>
#include <utility>

namespace {

struct Scene {
    dangine::Heightfield hf;
    dangine::TerrainLook look;
    dangine::BiomeMap biomes;
    dangine::GridLighting lighting;
    dangine::GridMap walk;

    Scene() {
        dangine::NoiseTerrainSettings s;
        s.cols = s.rows = 65; // 4 x 4 chunks of 16 cells
        s.seed = 3;
        s.amplitude = 3.0f;
        hf = dangine::makeNoiseHeightfield(s);
        look.paths = {{{4.0f, 30.0f}, {120.0f, 34.0f}}};
        look.snowLine = 2.0f;
        dangine::Biome a, b;
        a.centre = {30.0f, 30.0f}, a.groundTint = {0.6f, 0.9f, 0.5f};
        b.centre = {90.0f, 80.0f}, b.groundTint = {0.5f, 0.6f, 0.4f};
        biomes.biomes = {a, b};
        lighting.ambient = glm::vec3(0.3f);
        lighting.sunColor = glm::vec3(0.6f);
        lighting.sunDirection = {0.4f, 0.7f, -0.5f};
        const auto light = [&](float x, float z, float radius) {
            lighting.lights.push_back({{x, hf.heightAt(x, z) + 1.5f, z}, {1.0f, 0.7f, 0.4f}, radius});
        };
        light(32.0f, 32.0f, 10.0f); // on a corner shared by four chunks
        light(62.0f, 20.0f, 8.0f);  // just inside chunk (1, 0), lighting (2, 0) too
        light(100.0f, 110.0f, 6.0f);
        light(5.0f, 120.0f, 12.0f);
        walk.tileSize = 2.0f;
        walk.rows.assign(64, std::string(64, '.'));
        for (int r = 10; r < 22; ++r) walk.rows[static_cast<std::size_t>(r)][17] = '#'; // a wall the corner light can't pass
    }
};

} // namespace

TEST_CASE("chunk lighting: every chunk's vertex colours equal the whole terrain's, so shared edges match") {
    const Scene sc;
    const dangine::MeshData whole = dangine::buildHeightfieldMesh(sc.hf, 4.0f, [&](const glm::vec3& p, const glm::vec3& n) {
        return dangine::terrainVertexColor(sc.look, sc.biomes, sc.lighting, sc.walk, p, n);
    });
    std::map<std::pair<int, int>, glm::vec4> wholeColor; // by grid vertex
    const auto cell = [&](const glm::vec3& p) { return std::pair{static_cast<int>(std::lround(p.x / 2.0f)), static_cast<int>(std::lround(p.z / 2.0f))}; };
    for (const dangine::Vertex& v : whole.vertices) wholeColor[cell(v.position)] = v.color;

    std::map<std::pair<int, int>, glm::vec4> seen; // the first chunk's colour at each vertex
    int lit = 0, mismatches = 0, edgeMismatches = 0;
    for (int cz = 0; cz < 4; ++cz) {
        for (int cx = 0; cx < 4; ++cx) {
            const dangine::ChunkColorInputs in = dangine::chunkColorInputs(sc.look, sc.biomes, sc.lighting, sc.walk, {cx, cz}, sc.hf.cellSize);
            CHECK(in.lighting.lights.size() < sc.lighting.lights.size()); // only the nearby lights
            const dangine::MeshData mesh = dangine::buildHeightfieldChunkMesh(sc.hf, dangine::chunkCells({cx, cz}), {}, chunkVertexColor(in));
            for (const dangine::Vertex& v : mesh.vertices) {
                const auto at = cell(v.position);
                if (v.color != wholeColor.at(at)) ++mismatches;
                if (const auto it = seen.find(at); it != seen.end()) edgeMismatches += it->second != v.color;
                else seen[at] = v.color;
                const glm::vec3 unlit = glm::vec3(dangine::terrainVertexColor(sc.look, sc.biomes, {sc.lighting.ambient, {}, 4, sc.lighting.sunDirection, sc.lighting.sunColor}, sc.walk, v.position, v.normal));
                lit += glm::vec3(v.color) != unlit;
            }
        }
    }
    CHECK(mismatches == 0);
    CHECK(edgeMismatches == 0);
    CHECK(seen.size() == wholeColor.size());
    CHECK(lit > 50); // the point lights do reach the terrain
}

TEST_CASE("chunk lighting: a chunk keeps the lights reaching it and the walk-grid window their rays cross") {
    const Scene sc;
    const dangine::ChunkColorInputs far = dangine::chunkColorInputs(sc.look, sc.biomes, sc.lighting, sc.walk, {3, 0}, sc.hf.cellSize);
    CHECK(far.lighting.lights.empty()); // nothing near (96..128, 0..32)
    CHECK(far.walk.rows.empty());
    const dangine::ChunkColorInputs corner = dangine::chunkColorInputs(sc.look, sc.biomes, sc.lighting, sc.walk, {0, 0}, sc.hf.cellSize);
    REQUIRE(corner.lighting.lights.size() == 1);
    CHECK(corner.lighting.lights[0].position.x == 32.0f);
    CHECK(corner.walk.origin == glm::ivec2(0, 0)); // clipped to the map
    CHECK(corner.walk.width() < 64);               // ...and stops past the light's reach
    CHECK_FALSE(corner.walk.isOpen(17, 15));       // the wall is in it
}
