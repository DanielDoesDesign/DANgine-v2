// dangine_tiles (docs/engine/tiles.md): the presets and their rotations, the exact height query, the chunk
// mesher (counts, facing, the textured / coloured split), collision that matches the height query, the
// sidecar format, and the level-kind hook and metadata the core loader gained for it.
#include <dangine/collision.h>
#include <dangine/levels.h>
#include <dangine/tiles/tile_map.h>
#include <dangine/tiles/tile_mesh.h>

#include <doctest/doctest.h>
#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <array>
#include <random>

using namespace dangine;
using namespace dangine::tiles;

namespace {

using Corners = std::array<int, 4>; // TL, TR, BR, BL in half steps

TileMap mapOf(int w, int h, std::initializer_list<std::pair<glm::ivec2, Tile>> tiles = {}) {
    TileMap m = makeTileMap(w, h);
    for (const auto& [at, t] : tiles) m.at(at.x, at.y) = t;
    return m;
}
Tile tile(int level, TilePreset preset = TilePreset::Flat, int rotation = 0, int material = 0) {
    Tile t;
    t.level = static_cast<std::int16_t>(level);
    t.preset = static_cast<std::uint8_t>(preset);
    t.rotation = static_cast<std::uint8_t>(rotation);
    t.material = static_cast<std::uint8_t>(material);
    return t;
}
int presetIndex(TilePreset p) { return static_cast<int>(p); }

} // namespace

TEST_CASE("tile presets: the source's heights, and each rotation moves bottom-left to top-left") {
    // TileData.gd's table (steps) doubled into half steps; rotation 0.
    const std::pair<TilePreset, TileCorners> table[] = {
        {TilePreset::Flat, {{0, 0, 0, 0}, 0}},  {TilePreset::Peak, {{0, 0, 0, 0}, 1}},  {TilePreset::Slope, {{0, 0, 2, 2}, 1}},
        {TilePreset::Inner, {{0, 2, 2, 2}, 1}}, {TilePreset::Outer, {{0, 0, 2, 0}, 1}}, {TilePreset::Top, {{0, 2, 2, 2}, 2}},
        {TilePreset::Bottom, {{0, 0, 2, 0}, 0}}, {TilePreset::Middle, {{0, 2, 4, 2}, 2}},
    };
    for (const auto& [p, c] : table) {
        CAPTURE(presetIndex(p));
        const TileCorners got = presetCorners(presetIndex(p), 0);
        CHECK(got.corner == c.corner);
        CHECK(got.middle == c.middle);
        for (int r = 1; r < 4; ++r) CHECK(presetCorners(presetIndex(p), r).middle == c.middle); // the centre never moves
    }
    // Slope rises to the south at 0; then west, north, east.
    CHECK(presetCorners(presetIndex(TilePreset::Slope), 1).corner == Corners{2, 0, 0, 2});
    CHECK(presetCorners(presetIndex(TilePreset::Slope), 2).corner == Corners{2, 2, 0, 0});
    CHECK(presetCorners(presetIndex(TilePreset::Slope), 3).corner == Corners{0, 2, 2, 0});
    // Outer: the raised corner goes BR -> BL -> TL -> TR.
    CHECK(presetCorners(presetIndex(TilePreset::Outer), 1).corner == Corners{0, 0, 0, 2});
    CHECK(presetCorners(presetIndex(TilePreset::Outer), 2).corner == Corners{2, 0, 0, 0});
    CHECK(presetCorners(presetIndex(TilePreset::Outer), 3).corner == Corners{0, 2, 0, 0});
    // Inner: the low corner goes TL -> TR -> BR -> BL.
    CHECK(presetCorners(presetIndex(TilePreset::Inner), 1).corner == Corners{2, 0, 2, 2});
    CHECK(presetCorners(presetIndex(TilePreset::Inner), 2).corner == Corners{2, 2, 0, 2});
    CHECK(presetCorners(presetIndex(TilePreset::Inner), 3).corner == Corners{2, 2, 2, 0});
    // Middle: the high corner (2 steps) from BR to BL.
    CHECK(presetCorners(presetIndex(TilePreset::Middle), 1).corner == Corners{2, 0, 2, 4});
    CHECK(presetCorners(presetIndex(TilePreset::Middle), 4).corner == presetCorners(presetIndex(TilePreset::Middle), 0).corner);
    CHECK(presetCorners(99, 0).corner == Corners{0, 0, 0, 0}); // unknown: flat
}

TEST_CASE("tile corners in the world: level and preset heights in metres") {
    const TileMap m = mapOf(4, 4, {{{1, 2}, tile(3, TilePreset::Middle, 0)}});
    const auto c = tileTopCorners(m, 1, 2);
    CHECK(c[0] == glm::vec3(1.0f, 1.5f, 2.0f));
    CHECK(c[1] == glm::vec3(2.0f, 2.0f, 2.0f));
    CHECK(c[2] == glm::vec3(2.0f, 2.5f, 3.0f));
    CHECK(c[3] == glm::vec3(1.0f, 2.0f, 3.0f));
    CHECK(tileTopCentre(m, 1, 2) == glm::vec3(1.5f, 2.0f, 2.5f));
}

TEST_CASE("tileHeightAt: slopes, the centre vertex, levels, outside the map") {
    const TileMap m = mapOf(6, 3, {{{0, 0}, tile(0, TilePreset::Slope, 3)}, // rises east, 0 -> 0.5
                                   {{1, 0}, tile(1, TilePreset::Slope, 3)}, // 0.5 -> 1.0
                                   {{2, 0}, tile(0, TilePreset::Peak)},     // corners 0, centre 0.25
                                   {{3, 0}, tile(2, TilePreset::Middle)},   // TL 1.0, BR 2.0, centre 1.5
                                   {{4, 0}, tile(-2)}});
    CHECK(tileHeightAt(m, 0.25f, 0.5f) == doctest::Approx(0.125f));
    CHECK(tileHeightAt(m, 0.5f, 0.5f) == doctest::Approx(0.25f));
    CHECK(tileHeightAt(m, 0.9f, 0.2f) == doctest::Approx(0.45f));
    CHECK(tileHeightAt(m, 1.5f, 0.5f) == doctest::Approx(0.75f));
    CHECK(tileHeightAt(m, 1.99f, 0.9f) == doctest::Approx(0.995f));
    // Peak: corners 0, centre 0.25, halfway between a corner and the centre 0.125.
    CHECK(tileHeightAt(m, 2.5f, 0.5f) == doctest::Approx(0.25f));
    CHECK(tileHeightAt(m, 2.25f, 0.25f) == doctest::Approx(0.125f));
    CHECK(tileHeightAt(m, 2.0f, 0.0f) == doctest::Approx(0.0f));
    CHECK(tileHeightAt(m, 2.5f, 0.0f) == doctest::Approx(0.0f)); // an edge's middle: on the corners' line
    // Middle preset at level 2.
    CHECK(tileHeightAt(m, 3.0f, 0.0f) == doctest::Approx(1.0f));
    CHECK(tileHeightAt(m, 3.5f, 0.5f) == doctest::Approx(1.5f));
    CHECK(tileHeightAt(m, 3.999f, 0.999f) == doctest::Approx(2.0f).epsilon(0.01));
    CHECK(tileHeightAt(m, 4.5f, 0.5f) == doctest::Approx(-1.0f)); // a negative level
    CHECK(tileHeightAt(m, 5.5f, 2.5f) == doctest::Approx(0.0f));
    CHECK(tileHeightAt(m, -0.5f, 1.0f) == 0.0f); // outside
    CHECK(tileHeightAt(m, 3.0f, 7.0f) == 0.0f);
}

TEST_CASE("tile chunk mesh: triangle counts") {
    const TileMaterials mats = identityMaterials(8, 9);
    const TileLook look;
    SUBCASE("a flat 16 x 16 chunk: four top triangles a tile, nothing else") {
        const TileChunkMesh c = buildTileChunk(makeTileMap(16, 16), mats, look, 0, 0);
        CHECK(c.tops == 1024);
        CHECK(c.skirts == 0);
        CHECK(c.walls == 0);
        CHECK(c.collision.size() == 512 * 3); // a flat top collides as two triangles
        CHECK(c.coloured.indices.size() == 1024 * 3);
        CHECK(c.textured.vertices.empty());
    }
    SUBCASE("partial chunks at the map's edge") {
        const TileMap m = makeTileMap(20, 18);
        CHECK(m.chunksX() == 2);
        CHECK(m.chunksZ() == 2);
        CHECK(buildTileChunk(m, mats, look, 1, 0).tops == 4 * 4 * 16);
        CHECK(buildTileChunk(m, mats, look, 1, 1).tops == 4 * 4 * 2);
    }
    SUBCASE("a slope's skirts: one triangle under each half-raised edge, two under the raised one") {
        const TileChunkMesh c = buildTileChunk(mapOf(3, 3, {{{1, 1}, tile(0, TilePreset::Slope, 0)}}), mats, look, 0, 0);
        CHECK(c.tops == 9 * 4);
        CHECK(c.skirts == 4);
        CHECK(c.walls == 0);
    }
    SUBCASE("a pillar 1.5 m up: three wall quads on each of its four sides") {
        const TileChunkMesh c = buildTileChunk(mapOf(3, 3, {{{1, 1}, tile(3)}}), mats, look, 0, 0);
        CHECK(c.walls == 4 * 3 * 2);
        CHECK(c.collision.size() == static_cast<std::size_t>(9 * 2 + 4 * 2) * 3); // each wall face one quad
    }
    SUBCASE("the map's edge walls drop to level 0") {
        const TileChunkMesh c = buildTileChunk(mapOf(1, 1, {{{0, 0}, tile(2)}}), mats, look, 0, 0);
        CHECK(c.walls == 4 * 2 * 2);
    }
    SUBCASE("a wall across a chunk border is built from the neighbour chunk's tile") {
        TileMap m = makeTileMap(32, 16);
        for (int z = 0; z < 16; ++z) m.at(16, z).level = 2; // first column of chunk 1, higher than chunk 0's last
        int westFacing = 0; // the border wall: on x = 16, facing chunk 0
        const TileChunkMesh c = buildTileChunk(m, mats, look, 1, 0);
        for (const Vertex& v : c.coloured.vertices) westFacing += v.normal == glm::vec3(-1, 0, 0) && std::abs(v.position.x - 16.0f) < 1e-5f;
        CHECK(westFacing == 16 * 2 * 2 * 3);
        CHECK(buildTileChunk(m, mats, look, 0, 0).walls == 0);
    }
}

TEST_CASE("tile chunk mesh: faces point out, walls darken going down, materials pick their atlas cell") {
    TileMaterials mats = identityMaterials(8, 9);
    mats.layers = {0, 1, 6, 0}; // id 3 maps to layer 0: vertex colour
    const TileLook look;
    TileMap m = mapOf(3, 3, {{{1, 1}, tile(2, TilePreset::Flat, 0, 2)}, {{0, 0}, tile(0, TilePreset::Flat, 0, 3)}});
    const TileChunkMesh c = buildTileChunk(m, mats, look, 0, 0);
    // The raised tile's top is textured (layer 6: cell (6, 0)); the rest, and the walls, coloured.
    REQUIRE(c.textured.vertices.size() == 4 * 3);
    for (const Vertex& v : c.textured.vertices) {
        CHECK(v.uv.x > 6.0f / 8.0f);
        CHECK(v.uv.x < 7.0f / 8.0f);
        CHECK(v.uv.y > 0.0f);
        CHECK(v.uv.y < 1.0f / 9.0f);
        CHECK(v.normal == glm::vec3(0, 1, 0));
    }
    // Every triangle's winding agrees with its normal (counter-clockwise seen from outside).
    for (const MeshData* mesh : {&c.textured, &c.coloured}) {
        for (std::size_t i = 0; i < mesh->indices.size(); i += 3) {
            const Vertex& a = mesh->vertices[mesh->indices[i]];
            const Vertex& b = mesh->vertices[mesh->indices[i + 1]];
            const Vertex& d = mesh->vertices[mesh->indices[i + 2]];
            CHECK(glm::dot(glm::cross(b.position - a.position, d.position - a.position), a.normal) > 0.0f);
        }
    }
    // Walls face away from the raised tile: a wall vertex on x = 2 faces +x, on z = 1 faces -z.
    int wallVerts = 0;
    float topQuad = 0.0f, lowQuad = 0.0f;
    for (const Vertex& v : c.coloured.vertices) {
        if (std::abs(v.normal.y) > 0.5f) continue;
        ++wallVerts;
        if (std::abs(v.position.x - 2.0f) < 1e-5f && v.position.z > 1.0f && v.position.z < 2.0f) CHECK(v.normal == glm::vec3(1, 0, 0));
        if (std::abs(v.normal.z + 1.0f) < 1e-5f) CHECK(std::abs(v.position.z - 1.0f) < 1e-5f);
        if (v.normal == glm::vec3(0, 0, -1) && v.position.y > 0.9f) topQuad = v.color.r;
        if (v.normal == glm::vec3(0, 0, -1) && v.position.y < 0.1f) lowQuad = v.color.r;
    }
    CHECK(wallVerts == 4 * 2 * 2 * 3);
    CHECK(topQuad > lowQuad); // the lower quad is darker
}

TEST_CASE("tile collision: a ray down meets the surface tileHeightAt gives, and a walker stops at a cliff") {
    std::mt19937 rng(7);
    TileMap m = makeTileMap(20, 20);
    for (Tile& t : m.tiles) {
        t.level = static_cast<std::int16_t>(rng() % 5);
        t.preset = static_cast<std::uint8_t>(rng() % kPresetCount);
        t.rotation = static_cast<std::uint8_t>(rng() % 4);
    }
    CollisionWorld world;
    const TileMaterials mats = identityMaterials(8, 9);
    for (int cz = 0; cz < m.chunksZ(); ++cz)
        for (int cx = 0; cx < m.chunksX(); ++cx) world.addTriangleMesh(buildTileChunk(m, mats, TileLook{}, cx, cz).collision);
    world.optimize();
    std::uniform_real_distribution<float> along(0.02f, 0.98f);
    for (int i = 0; i < 400; ++i) {
        const float x = static_cast<float>(rng() % 20) + along(rng), z = static_cast<float>(rng() % 20) + along(rng);
        RayHit hit;
        REQUIRE(world.raycast({x, 20.0f, z}, {0, -1, 0}, 40.0f, hit));
        CAPTURE(x);
        CAPTURE(z);
        CHECK(hit.point.y == doctest::Approx(tileHeightAt(m, x, z)).epsilon(1e-3));
    }

    // A flat floor with a 1 m cliff at x = 4: walking east stops against it.
    TileMap cliff = makeTileMap(8, 4);
    for (int z = 0; z < 4; ++z)
        for (int x = 4; x < 8; ++x) cliff.at(x, z).level = 2;
    CollisionWorld cw;
    const PreparedTriangleMesh prepared = prepareTriangleMesh(buildTileChunk(cliff, mats, TileLook{}, 0, 0).collision); // a job's half
    REQUIRE(prepared.shape);
    CHECK(cw.addTriangleMesh(prepared) != 0);
    cw.optimize();
    Character ch;
    CharacterShape shape;
    shape.radius = 0.3f;
    CharacterState s{{1.5f, 0.0f, 2.0f}};
    for (int i = 0; i < 180; ++i) s = cw.moveCharacter(ch, shape, s.position, {3.0f, -2.0f, 0.0f}, 1.0f / 60.0f, true);
    CHECK(s.position.x == doctest::Approx(4.0f - shape.radius).epsilon(0.01));
    CHECK(s.position.y == doctest::Approx(0.0f).epsilon(0.01));
}

TEST_CASE("tile sidecar: text round trip, and a damaged row named") {
    TileMap m = makeTileMap(3, 2);
    m.at(2, 1) = tile(-3, TilePreset::Inner, 2, 7);
    m.at(2, 1).color = {1, 2, 3};
    m.at(0, 1).level = 300;
    const std::string text = encodeTileSidecar(m);
    CHECK(text.find("\"version\": 2") != std::string::npos);
    CHECK(text.find("\"  0   0   0\"") != std::string::npos); // level row 0, aligned to the widest (300, -3)
    CHECK(text.find("\"00 00 32\"") != std::string::npos);      // shape row 1: inner at rotation 2
    TileMap back;
    std::string error;
    REQUIRE(decodeTileSidecar(text, back, error));
    CHECK(back.at(2, 1).level == -3);
    CHECK(back.at(2, 1).preset == 3);
    CHECK(back.at(2, 1).rotation == 2);
    CHECK(back.at(2, 1).material == 7);
    CHECK(back.at(2, 1).color == std::array<std::uint8_t, 3>{1, 2, 3});
    CHECK(back.at(0, 1).level == 300);
    CHECK(back.at(1, 0).color == std::array<std::uint8_t, 3>{77, 204, 77});
    CHECK(encodeTileSidecar(back) == text);

    std::string shortRow = text;
    shortRow.replace(shortRow.find("\"00 00 32\""), 10, "\"00 32\"");
    CHECK_FALSE(decodeTileSidecar(shortRow, back, error));
    CHECK(back.tiles.empty());
    CHECK(error.find("\"shape\" row 1 has 2 values") != std::string::npos);
    std::string badValue = text;
    badValue.replace(badValue.find("\"00 00 32\""), 10, "\"00 9x 32\"");
    CHECK_FALSE(decodeTileSidecar(badValue, back, error));
    CHECK(error.find("column 1") != std::string::npos);
}

TEST_CASE("tile sidecar: binary (version 1) round trip, and bad files refused") {
    TileMap m = makeTileMap(3, 2);
    m.at(2, 1) = tile(-3, TilePreset::Inner, 2, 7);
    m.at(2, 1).color = {1, 2, 3};
    m.at(0, 1).level = 300;
    const std::string bytes = encodeTileSidecarBinary(m);
    CHECK(bytes.size() == 16 + 6 * 8);
    CHECK(bytes.substr(0, 4) == "DGTL");
    TileMap back;
    std::string error;
    REQUIRE(decodeTileSidecar(bytes, back, error));
    CHECK(back.width == 3);
    CHECK(back.height == 2);
    CHECK(back.at(2, 1).level == -3);
    CHECK(back.at(2, 1).preset == 3);
    CHECK(back.at(2, 1).rotation == 2);
    CHECK(back.at(2, 1).material == 7);
    CHECK(back.at(2, 1).color == std::array<std::uint8_t, 3>{1, 2, 3});
    CHECK(back.at(0, 1).level == 300);
    CHECK(back.at(1, 0).color == std::array<std::uint8_t, 3>{77, 204, 77});

    CHECK_FALSE(decodeTileSidecar("DGTX" + bytes.substr(4), back, error)); // neither binary nor text
    CHECK(back.tiles.empty());
    CHECK_FALSE(decodeTileSidecar(bytes.substr(0, bytes.size() - 1), back, error));
    CHECK(error.find("bytes") != std::string::npos);
    std::string v2 = bytes;
    v2[4] = 2;
    CHECK_FALSE(decodeTileSidecar(v2, back, error));
    CHECK(error.find("version") != std::string::npos);
}

TEST_CASE("level metadata and level kinds (the core loader's hooks for modules)") {
    using nlohmann::json;
    const LevelMeta meta = readLevelMeta(json::parse(R"({"name": "gym", "title": "Testing Gym", "description": "A place to test.",
                                                         "modes": ["free", 3, "towerd"]})"),
                                         "gym_file");
    CHECK(meta.title == "Testing Gym");
    CHECK(meta.description == "A place to test.");
    CHECK(meta.modes == std::vector<std::string>{"free", "towerd"});
    CHECK(readLevelMeta(json::parse(R"({"name": "Crypt"})"), "crypt").title == "Crypt");
    CHECK(readLevelMeta(json::parse(R"({"grid": []})"), "crypt").title == "crypt");
    CHECK(readLevelMeta(json::parse(R"({"grid": []})"), "crypt").modes.empty());

    LevelLoader kind;
    kind.name = "test_kind";
    kind.matches = [](const json& j) { return j.contains("test_kind") && j["test_kind"].is_string(); };
    kind.load = [](Scene&, const json&) { return true; };
    registerLevelLoader(kind);
    CHECK(findLevelLoader(json::parse(R"({"test_kind": "x"})")) != nullptr);
    CHECK(findLevelLoader(json::parse(R"({"test_kind": []})")) == nullptr);
    CHECK(findLevelLoader(json::parse(R"({"grid": []})")) == nullptr);
    kind.matches = [](const json&) { return false; }; // registering the same name replaces it
    registerLevelLoader(kind);
    CHECK(findLevelLoader(json::parse(R"({"test_kind": "x"})")) == nullptr);
}



