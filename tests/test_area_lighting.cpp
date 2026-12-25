// Lighting per area: a grid mesh built for a region (one area, one tile) bakes exactly the light of
// the whole-map build at the same vertices, so meshes built per area meet without seams.
#include <dangine/areas.h>
#include <dangine/grid_map.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <limits>
#include <map>
#include <sstream>

using namespace dangine;

namespace {

GridMap verticalTest() {
    std::ifstream in(std::filesystem::path(DANGINE_SOURCE_DIR) / "game/sandbox/assets/maps/vertical_test.json");
    REQUIRE(in);
    std::stringstream text;
    text << in.rdbuf();
    GridMap m;
    std::string error;
    REQUIRE_MESSAGE(parseGridMap(text.str(), m, error), error);
    return m;
}

// A light at every torch of the map (torch height, as the game places them), over the map's ambient.
GridLighting torchLighting(const GridMap& m) {
    GridLighting lighting;
    lighting.ambient = m.ambient;
    for (const MapEntity& e : m.entities) {
        if (e.type == "torch") lighting.lights.push_back({e.position + glm::vec3(0.0f, 1.6f, 0.0f), {1.0f, 0.75f, 0.45f}, 7.0f});
    }
    return lighting;
}

using Key = std::array<float, 6>; // position, normal

// Vertex colours of the whole-map meshes by position and normal.
struct Reference {
    std::map<Key, glm::vec4> colors;
    std::size_t vertices = 0;
    bool consistent = true; // every vertex at one key has one colour

    explicit Reference(const GridMapMeshes& meshes) {
        for (const MeshData* m : {&meshes.walls, &meshes.floor, &meshes.ceiling}) {
            for (const Vertex& v : m->vertices) {
                const auto [it, added] = colors.emplace(key(v), v.color);
                consistent &= added || it->second == v.color;
                ++vertices;
            }
        }
    }
    static Key key(const Vertex& v) {
        return {v.position.x, v.position.y, v.position.z, v.normal.x, v.normal.y, v.normal.z};
    }
    // Counts region vertices missing from the reference or with a different colour.
    void compare(const GridMapMeshes& part, std::size_t& missing, std::size_t& different, std::size_t& count) const {
        for (const MeshData* m : {&part.walls, &part.floor, &part.ceiling}) {
            for (const Vertex& v : m->vertices) {
                ++count;
                const auto it = colors.find(key(v));
                if (it == colors.end()) ++missing;
                else if (it->second != v.color) ++different;
            }
        }
    }
};

} // namespace

TEST_CASE("area lighting: region meshes bake the whole map's light") {
    const GridMap m = verticalTest();
    const GridLighting lighting = torchLighting(m);
    REQUIRE(lighting.lights.size() >= 6);
    const Reference whole(buildGridMapMeshes(m, lighting));
    REQUIRE(whole.consistent);
    REQUIRE(whole.vertices > 0);

    // Each tile on its own (every storey of it): each vertex once, the same colours.
    glm::ivec2 lo, hi;
    m.tileBounds(lo, hi);
    std::size_t missing = 0, different = 0, count = 0;
    for (int r = lo.y; r < hi.y; ++r) {
        for (int c = lo.x; c < hi.x; ++c) whole.compare(buildGridMapMeshes(m, lighting, {c, r, c + 1, r + 1}), missing, different, count);
    }
    CHECK(count == whole.vertices);
    CHECK(missing == 0);
    CHECK(different == 0);

    // Each area's rectangle (areas of storey 1 included): lights in other areas still count.
    const AreaGraph g = buildAreas(m);
    missing = different = count = 0;
    for (const Area& a : g.areas) {
        glm::ivec2 tlo(std::numeric_limits<int>::max()), thi(std::numeric_limits<int>::min());
        for (glm::ivec2 t : a.tiles) {
            tlo = glm::min(tlo, t);
            thi = glm::max(thi, t + 1);
        }
        whole.compare(buildGridMapMeshes(m, lighting, {tlo.x, tlo.y, thi.x, thi.y}), missing, different, count);
    }
    CHECK(count > 0);
    CHECK(missing == 0);
    CHECK(different == 0);
}

TEST_CASE("area lighting: a light outside the region lights it") {
    GridMap m;
    m.tileSize = 2.0f;
    m.wallHeight = 3.0f;
    m.rows = {"######", "#....#", "######"};
    GridLighting lit;
    lit.ambient = glm::vec3(0.2f);
    lit.lights.push_back({{3.0f, 1.5f, 3.0f}, {1.0f, 1.0f, 1.0f}, 6.0f}); // over tile (1, 1)
    GridLighting dark = lit;
    dark.lights.front().position = {-50.0f, 1.5f, -50.0f}; // out of reach, same tessellation

    const GridTileRect next{2, 1, 3, 2}; // the tile east of the light only
    const GridMapMeshes a = buildGridMapMeshes(m, lit, next), b = buildGridMapMeshes(m, dark, next);
    REQUIRE(a.floor.vertices.size() == b.floor.vertices.size());
    REQUIRE(!a.floor.vertices.empty());
    float brighter = 0.0f;
    for (std::size_t i = 0; i < a.floor.vertices.size(); ++i) {
        brighter = std::max(brighter, a.floor.vertices[i].color.r - b.floor.vertices[i].color.r);
    }
    CHECK(brighter > 0.1f);
}
