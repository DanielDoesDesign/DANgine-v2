// Data tables (dangine/data_table.h): CSV parsing, typed getters, edits, diff-friendly saving,
// and the file watcher used for hot reload.
#include <dangine/data_table.h>

#include <doctest/doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>

using dangine::DataTable;

TEST_CASE("data table: parses a header and rows, typed getters with defaults") {
    DataTable t;
    std::string error;
    REQUIRE_MESSAGE(t.parse("id,name,damage,targets,ranged\nsword,Sword,18,2,0\nbow,Bow,22.5,,yes\n", error), error);
    CHECK(t.columnCount() == 5);
    CHECK(t.rowCount() == 2);
    const int sword = t.findRow("sword"), bow = t.findRow("bow");
    CHECK(sword == 0);
    CHECK(bow == 1);
    CHECK(t.findRow("axe") == -1);
    CHECK(t.getString(sword, "name") == "Sword");
    CHECK(t.getFloat(sword, "damage", 1.0f) == 18.0f);
    CHECK(t.getFloat(bow, "damage") == doctest::Approx(22.5f));
    CHECK(t.getInt(sword, "targets", 1) == 2);
    CHECK(t.getInt(bow, "targets", 1) == 1);       // empty cell
    CHECK(t.getFloat(sword, "missing", 7.0f) == 7.0f); // missing column
    CHECK(t.getFloat(-1, "damage", 3.0f) == 3.0f);    // missing row
    CHECK(t.getString(5, "name", "x") == "x");
    CHECK_FALSE(t.getBool(sword, "ranged", true));
    CHECK(t.getBool(bow, "ranged"));
    CHECK(t.has(sword, "name"));
    CHECK_FALSE(t.has(bow, "targets"));
}

TEST_CASE("data table: bad numbers fall back, ints read from 3.0") {
    DataTable t;
    std::string error;
    REQUIRE(t.parse("id,a,b,c\nx,abc,3.0, 4 \n", error));
    CHECK(t.getFloat(0, "a", 9.0f) == 9.0f);
    CHECK(t.getInt(0, "b", 0) == 3);
    CHECK(t.getInt(0, "c", 0) == 4); // spaces trimmed for numbers
    CHECK(t.getBool(0, "a", true));  // not a bool: fallback
}

TEST_CASE("data table: RFC 4180 quoting round trips") {
    DataTable t;
    std::string error;
    const std::string text = "id,greeting,notes\n"
                             "merchant,\"\"\"Steel and arrows, potions.\"\"\",\"two\nlines\"\n"
                             "elder,Welcome,\n";
    REQUIRE_MESSAGE(t.parse(text, error), error);
    CHECK(t.rowCount() == 2);
    CHECK(t.getString(0, "greeting") == "\"Steel and arrows, potions.\"");
    CHECK(t.getString(0, "notes") == "two\nlines");
    CHECK(t.getString(1, "notes").empty());
    CHECK(t.serialize() == text);
}

TEST_CASE("data table: keeps CRLF, BOM, missing final newline; pads short rows") {
    DataTable t;
    std::string error;
    const std::string crlf = "\xEF\xBB\xBFid,a\r\nx,1\r\ny,2\r\n";
    REQUIRE(t.parse(crlf, error));
    CHECK(t.serialize() == crlf);
    REQUIRE(t.parse("id,a,b\nx,1", error));
    CHECK(t.cell(0, 2).empty());
    CHECK(t.serialize() == "id,a,b\nx,1,");
    REQUIRE(t.parse("id,a\n\nx,1\n\n", error)); // blank lines are skipped
    CHECK(t.rowCount() == 1);
}

TEST_CASE("data table: rejects bad input") {
    DataTable t;
    std::string error;
    CHECK_FALSE(t.parse("", error));
    CHECK_FALSE(t.parse("name,damage\nsword,1\n", error)); // first column is not id
    CHECK(error.find("id") != std::string::npos);
    CHECK_FALSE(t.parse("id,a\nx,\"open\n", error));
    CHECK(error == "unclosed quote");
}

TEST_CASE("data table: edits keep column and row order; version moves") {
    DataTable t;
    std::string error;
    REQUIRE(t.parse("id,damage,price\nfists,12,0\nsword,18,4\n", error));
    const auto v0 = t.version();
    t.setFloat(1, "damage", 20.5f);
    CHECK(t.version() > v0);
    t.setInt(0, "price", 1);
    t.setBool(1, "cursed", true); // new column, appended
    CHECK(t.findColumn("cursed") == 3);
    const int dup = t.duplicateRow(1, "sword2");
    CHECK(dup == 2);
    CHECK(t.getFloat(dup, "damage") == doctest::Approx(20.5f));
    const int axe = t.addRow("axe");
    t.setCell(axe, t.findColumn("damage"), "26");
    CHECK(t.serialize() == "id,damage,price,cursed\nfists,12,1,\nsword,20.5,4,1\nsword2,20.5,4,1\naxe,26,,\n");
    CHECK(t.removeRow(0));
    CHECK(t.moveRow(2, 0));
    CHECK(t.id(0) == "axe");
    CHECK(t.removeColumn("price"));
    CHECK_FALSE(t.removeColumn("id"));
    CHECK(t.renameColumn(2, "evil"));
    CHECK(t.serialize() == "id,damage,evil\naxe,26,\nsword,20.5,1\nsword2,20.5,1\n");
    const auto v1 = t.version();
    t.setCell(0, 1, "26"); // same text: not a change
    CHECK(t.version() == v1);
    CHECK(DataTable::formatFloat(0.55f) == "0.55");
    CHECK(DataTable::formatFloat(18.0f) == "18");
}

TEST_CASE("data table: save, load and the file watcher") {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "dangine_test_data_table";
    fs::create_directories(dir);
    const fs::path file = dir / "t.csv";
    {
        std::ofstream f(file, std::ios::binary);
        f << "id,v\na,1\n";
    }
    DataTable t;
    std::string error;
    REQUIRE_MESSAGE(t.load(file.string(), error), error);
    CHECK(t.path() == file.string());
    dangine::FileWatcher w(file);
    CHECK_FALSE(w.changed());
    t.setInt(0, "v", 2);
    REQUIRE(t.save("", error));
    // File times can be coarse: push the time forward explicitly.
    fs::last_write_time(file, fs::last_write_time(file) + std::chrono::seconds(2));
    CHECK(w.changed());
    CHECK_FALSE(w.changed()); // once per change
    DataTable back;
    REQUIRE(back.load(file.string(), error));
    CHECK(back.getInt(0, "v") == 2);
    CHECK_FALSE(back.load((dir / "missing.csv").string(), error));
    CHECK(back.getInt(0, "v") == 2); // a failed load keeps the old contents
    fs::remove_all(dir);
}

TEST_CASE("data table: the shipped game tables load and save back unchanged") {
    for (const char* name : {"weapons", "enemies", "npcs"}) {
        const std::string path = std::string(DANGINE_SOURCE_DIR) + "/game/sandbox/assets/data/" + name + ".csv";
        std::ifstream f(path, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        DataTable t;
        std::string error;
        REQUIRE_MESSAGE(t.parse(text, error), name, ": ", error);
        CHECK(t.rowCount() > 0);
        CHECK_MESSAGE(t.serialize() == text, name);
    }
}
