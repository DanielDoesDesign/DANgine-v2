// The editor's level files: new-level templates load, and the level list sees the shipped maps.
#define _CRT_SECURE_NO_WARNINGS // getenv
#include <dangine/files.h>
#include <dangine/editor/level_files.h>

#include <dangine/grid_map.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>

TEST_CASE("level files: dungeon template parses as a grid map with a spawn") {
    dangine::NewLevelOptions opts;
    opts.width = 20, opts.height = 9, opts.title = "Pit";
    const nlohmann::ordered_json j = dangine::newLevelTemplate(opts);
    CHECK(j.begin().key() == "name"); // hand-written key order
    dangine::GridMap map;
    std::string error;
    REQUIRE_MESSAGE(dangine::parseGridMap(j.dump(), map, error), error);
    CHECK(map.name == "Pit");
    CHECK(map.width() == 20);
    CHECK(map.height() == 9);
    CHECK(map.isOpen(2, 4));
    REQUIRE(j["entities"].size() == 2);
    CHECK(j["entities"][0]["type"] == "player_start"); // the spawn point object, column 2 row 4
    CHECK(j["entities"][0]["pos"][0] == 5.0); // column 2's centre (tileSize 2)
    CHECK(j["entities"][0]["pos"][1] == 9.0); // row 4's
    CHECK(j["entities"][1]["type"] == "exit");
    for (const auto& e : j["entities"]) CHECK(map.isOpen(static_cast<int>(e["pos"][0].get<double>() / 2.0), static_cast<int>(e["pos"][1].get<double>() / 2.0)));
}

TEST_CASE("level files: outdoor template has terrain and a player_start inside it") {
    dangine::NewLevelOptions opts;
    opts.kind = dangine::NewLevelOptions::Kind::Outdoor;
    opts.terrainSize = 40;
    const nlohmann::ordered_json j = dangine::newLevelTemplate(opts);
    REQUIRE(j.contains("terrain"));
    CHECK(j["terrain"]["size"] == 40);
    REQUIRE(j["entities"].size() == 1);
    const auto& start = j["entities"][0]; // the spawn point object
    CHECK(start["type"] == "player_start");
    const double extent = 40 * j["terrain"]["cellSize"].get<double>();
    CHECK(start["pos"][0].get<double>() > 0.0);
    CHECK(start["pos"][0].get<double>() < extent);
    CHECK_FALSE(j.contains("biomes"));
    CHECK_FALSE(j.contains("grid"));

    // Set LEVEL_TEMPLATES_OUT=<dir> to write both templates there (to load them in the game).
    if (const char* out = std::getenv("LEVEL_TEMPLATES_OUT")) {
        std::ofstream(std::string(out) + "/zz_new_outdoor.json") << j.dump(2);
        std::ofstream(std::string(out) + "/zz_new_dungeon.json") << dangine::newLevelTemplate({}).dump(2);
    }
}

TEST_CASE("level files: names and kinds") {
    CHECK(dangine::validLevelName("crypt_2"));
    CHECK_FALSE(dangine::validLevelName("Crypt"));
    CHECK_FALSE(dangine::validLevelName("../x"));
    CHECK_FALSE(dangine::validLevelName(""));
}

TEST_CASE("level files: listLevels finds the shipped test room") {
    dangine::setSourceAssets(std::filesystem::path(DANGINE_SOURCE_DIR) / "game/sandbox/assets");
    const std::vector<dangine::LevelInfo> levels = dangine::listLevels();
    if (levels.empty()) {
        MESSAGE("no assets/maps next to the test executable: skipped");
        return;
    }
    const auto room = std::find_if(levels.begin(), levels.end(), [](const dangine::LevelInfo& l) { return l.name == "test_room"; });
    REQUIRE(room != levels.end());
    CHECK(room->title == "Test Room");
    CHECK(room->kind == dangine::LevelKind::Dungeon);
    CHECK(room->dims == "16 x 12");
    CHECK(room->inSource);
    const auto over = std::find_if(levels.begin(), levels.end(), [](const dangine::LevelInfo& l) { return l.name == "overworld"; });
    if (over != levels.end()) CHECK(over->kind == dangine::LevelKind::Outdoor);
}

TEST_CASE("level files: recent levels are most recent first, capped, and persist") {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "dangine_test_recent.json";
    std::filesystem::remove(file);
    {
        dangine::RecentLevels recent(file);
        recent.load();
        CHECK(recent.names().empty());
        for (int i = 0; i < 10; ++i) recent.add("map" + std::to_string(i));
        recent.add("map5");
        REQUIRE(recent.names().size() == dangine::RecentLevels::kMax);
        CHECK(recent.names().front() == "map5");
        CHECK(recent.names()[1] == "map9");
    }
    dangine::RecentLevels again(file);
    again.load();
    REQUIRE(again.names().size() == dangine::RecentLevels::kMax);
    CHECK(again.names().front() == "map5");
    std::filesystem::remove(file);
}
