#include <dangine/editor/cad_geometry.h>
#include "dungeons.h"

#include <dangine/grid_map.h>
#include <dangine/heightfield.h>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace dangine;

namespace {

GridMap gridOf(std::initializer_list<const char*> rows) {
    GridMap m;
    m.tileSize = 2.0f;
    m.wallHeight = 3.0f;
    for (const char* r : rows) m.rows.emplace_back(r);
    return m;
}

int countKind(const std::vector<dangine::CadSegment>& segs, dangine::CadKind k) {
    return static_cast<int>(std::count_if(segs.begin(), segs.end(), [&](const dangine::CadSegment& s) { return s.kind == static_cast<std::uint8_t>(k); }));
}

Heightfield fieldOf(int cols, int rows, float cell, auto&& height) {
    Heightfield hf;
    hf.cols = cols;
    hf.rows = rows;
    hf.cellSize = cell;
    hf.heights.resize(static_cast<std::size_t>(cols) * rows);
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) hf.at(c, r) = height(static_cast<float>(c) * cell, static_cast<float>(r) * cell);
    }
    return hf;
}

double msSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

} // namespace

TEST_CASE("cad: a 4x3 room is four merged walls") {
    const GridMap m = gridOf({"######", "#....#", "#.S..#", "#....#", "######"});
    const auto segs = dangine::gridOutlines(m);
    CHECK(segs.size() == 12);
    CHECK(countKind(segs, dangine::CadKind::Wall) == 8);
    CHECK(countKind(segs, dangine::CadKind::WallVertical) == 4);
    // The long walls are single 8 m segments (4 tiles of 2 m).
    float longest = 0.0f;
    for (const auto& s : segs) longest = std::max(longest, glm::length(s.b - s.a));
    CHECK(longest == doctest::Approx(8.0f));
    for (const auto& s : segs) {
        if (s.kind != static_cast<std::uint8_t>(dangine::CadKind::WallVertical)) continue;
        CHECK(s.a.y == 0.0f);
        CHECK(s.b.y == doctest::Approx(3.0f));
        CHECK((s.a.x == doctest::Approx(2.0f) || s.a.x == doctest::Approx(10.0f)));
        CHECK((s.a.z == doctest::Approx(2.0f) || s.a.z == doctest::Approx(8.0f)));
    }
}

TEST_CASE("cad: a pillar adds its own box; diagonal touching corners split runs") {
    const auto room = dangine::gridOutlines(gridOf({"#######", "#.....#", "#.....#", "#..#..#", "#.....#", "#.....#", "#######"}));
    CHECK(room.size() == 24);
    CHECK(countKind(room, dangine::CadKind::WallVertical) == 8);
    // Two open tiles touching at a corner: each is its own square (runs do not merge across).
    const auto diag = dangine::gridOutlines(gridOf({"####", "#.##", "##.#", "####"}));
    CHECK(countKind(diag, dangine::CadKind::Wall) == 16);
    CHECK(countKind(diag, dangine::CadKind::WallVertical) == 7); // 8 corners, one shared
    // Open tiles on the map edge: outside the grid is solid.
    CHECK(dangine::gridOutlines(gridOf({".."})).size() == 12);
}

TEST_CASE("cad: flat terrain has no contours, even exactly on a level") {
    CHECK(dangine::terrainContours(fieldOf(9, 9, 1.0f, [](float, float) { return 2.0f; }), 1.0f).empty());
    CHECK(dangine::terrainContours(fieldOf(9, 9, 1.0f, [](float, float) { return 2.5f; }), 1.0f).empty());
}

TEST_CASE("cad: ramp terrain contours are straight lines at their heights") {
    // h = x / 2 over x in [0, 10]: level L lies on the vertex column x = 2L.
    const Heightfield hf = fieldOf(11, 6, 1.0f, [](float x, float) { return x * 0.5f; });
    const auto segs = dangine::terrainContours(hf, 1.0f);
    for (int level = 1; level <= 5; ++level) {
        int n = 0;
        for (const auto& s : segs) {
            if (std::abs(s.a.y - static_cast<float>(level)) > 1e-4f) continue;
            ++n;
            CHECK(s.a.x == doctest::Approx(2.0f * level));
            CHECK(s.b.x == doctest::Approx(2.0f * level));
            CHECK(s.b.y == doctest::Approx(static_cast<float>(level)));
            CHECK(s.kind == static_cast<std::uint8_t>(level == 5 ? dangine::CadKind::ContourMajor : dangine::CadKind::Contour));
        }
        CHECK_MESSAGE(n == 5, "level ", level); // one segment per cell row
    }
    CHECK(segs.size() == 25);
}

TEST_CASE("cad: cone contours sit at their levels and radii") {
    const Heightfield hf = fieldOf(41, 41, 0.5f, [](float x, float z) { return std::max(0.0f, 8.0f - std::hypot(x - 10.0f, z - 10.0f)); });
    const auto segs = dangine::terrainContours(hf, 1.0f);
    std::set<int> levels;
    for (const auto& s : segs) {
        const float level = std::round(s.a.y);
        CHECK(s.a.y == doctest::Approx(level));
        CHECK(s.b.y == doctest::Approx(level));
        levels.insert(static_cast<int>(level));
        // Linear interpolation over the triangles: within a cell's reach of the true circle.
        const float r = std::hypot(s.a.x - 10.0f, s.a.z - 10.0f);
        CHECK(std::abs(r - (8.0f - level)) < 0.5f);
        CHECK((s.kind == static_cast<std::uint8_t>(dangine::CadKind::ContourMajor)) == (static_cast<int>(level) % 5 == 0));
    }
    // The peak touches level 8 at a single vertex: a point, no line.
    CHECK(levels == std::set<int>{1, 2, 3, 4, 5, 6, 7});
}

TEST_CASE("cad: profiles and outline counts") {
    const Heightfield hf = fieldOf(17, 9, 1.0f, [](float x, float z) { return x + z; });
    const auto prof = dangine::terrainProfiles(hf, 4);
    CHECK(countKind(prof, dangine::CadKind::ProfileX) == 1 * 16); // row 4 (row 8 is the border)
    CHECK(countKind(prof, dangine::CadKind::ProfileZ) == 3 * 8);  // columns 4, 8, 12
    for (const auto& s : prof) CHECK(s.a.y == doctest::Approx(s.a.x + s.a.z));
    CHECK(dangine::terrainOutline(hf).size() == 2 * 16 + 2 * 8);
}

TEST_CASE("cad: block outlines") {
    const auto box = dangine::blockOutline(nlohmann::json::parse(R"({"shape":"box","pos":[1,0,1],"size":[2,1,4],"yaw":90})"));
    REQUIRE(box.size() == 12);
    CHECK(countKind(box, dangine::CadKind::BlockVertical) == 4);
    // Yaw 90 swaps the footprint: x spans the 4 m depth, z the 2 m width.
    for (const auto& s : box) {
        for (const glm::vec3& p : {s.a, s.b}) {
            CHECK(std::abs(p.x - 1.0f) == doctest::Approx(2.0f));
            CHECK(std::abs(p.z - 1.0f) == doctest::Approx(1.0f));
            CHECK((p.y == doctest::Approx(0.0f) || p.y == doctest::Approx(1.0f)));
        }
    }
    const auto ramp = dangine::blockOutline(nlohmann::json::parse(R"({"shape":"ramp","pos":[0,0,0],"size":[2,1,4]})"));
    REQUIRE(ramp.size() == 9);
    // Rises towards -Z: every top point is on the -Z face.
    for (const auto& s : ramp) {
        for (const glm::vec3& p : {s.a, s.b}) {
            if (p.y > 0.5f) CHECK(p.z == doctest::Approx(-2.0f));
        }
    }
    CHECK(dangine::blockOutline(nlohmann::json::parse(R"({"shape":"sphere","pos":[0,0,0],"size":[1,1,1]})")).empty());
    CHECK(dangine::blockOutline(nlohmann::json::parse(R"({"pos":[0,0,0],"size":[1,0,1]})")).empty());
}

TEST_CASE("cad: sizes for the shipped levels (logged)") {
    NoiseTerrainSettings ts; // 129 x 129, cell 2, like a full-size overworld
    for (const float amplitude : {6.0f, 20.0f}) {
        ts.amplitude = amplitude;
        const Heightfield hf = makeNoiseHeightfield(ts);
        const auto t0 = std::chrono::steady_clock::now();
        const auto contours = dangine::terrainContours(hf, 1.0f);
        const auto profiles = dangine::terrainProfiles(hf, 8);
        const auto outline = dangine::terrainOutline(hf);
        std::printf("cad: terrain 129x129 amp %.0f: %zu contours (1 m), %zu profile (every 8), %zu outline segments in %.1f ms\n",
                    amplitude, contours.size(), profiles.size(), outline.size(), msSince(t0));
        CHECK(contours.size() < 200000);
    }
    const std::filesystem::path dir = std::filesystem::path(DANGINE_SOURCE_DIR) / "game/sandbox/assets/maps";
    for (const char* name : {"test_room.json", "crypt_depths.json"}) {
        std::ifstream f(dir / name);
        REQUIRE(f);
        std::stringstream ss;
        ss << f.rdbuf();
        nlohmann::json level = nlohmann::json::parse(ss.str());
        if (level.contains("generate")) level = buildGeneratedDungeon(level); // as the level loader does
        GridMap map;
        std::string error;
        REQUIRE_MESSAGE(parseGridMap(level.dump(), map, error), error);
        const auto t0 = std::chrono::steady_clock::now();
        auto segs = dangine::gridOutlines(map);
        std::size_t blocks = 0;
        for (const auto& b : level.value("blocks", nlohmann::json::array())) blocks += dangine::blockOutline(b).size();
        std::printf("cad: %s (%dx%d): %zu wall segments (%d verticals), %zu block edges in %.2f ms\n", name, map.width(), map.height(),
                    segs.size(), countKind(segs, dangine::CadKind::WallVertical), blocks, msSince(t0));
        CHECK(!segs.empty());
    }
}
