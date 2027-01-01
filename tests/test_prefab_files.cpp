// Prefab files (prefab_files.h): an entity from a file's components, its table, and saving one back.
#include <doctest/doctest.h>

#include <dangine/combat/combat.h>
#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/data_tables.h>
#include <dangine/files.h>
#include <dangine/prefab_files.h>
#include <dangine/scene.h>
#include <dangine/scene_tree.h>
#include <dangine/sleep.h>

#include <filesystem>
#include <fstream>

using namespace dangine;
namespace fs = std::filesystem;

namespace {
const fs::path kFolder = fs::path(executableDir()) / "assets" / "test_prefabs";

void writeFile(const char* name, const char* text) {
    fs::create_directories(kFolder);
    std::ofstream(kFolder / name, std::ios::binary) << text;
}
nlohmann::ordered_json readFile(const char* name) {
    std::ifstream in(kFolder / name, std::ios::binary);
    return nlohmann::ordered_json::parse(in);
}
struct Files {
    Files() {
        registerCoreReflection();
        combat::registerCombatReflection();
        writeFile("hut.json", R"({"note": "kept", "components": {"Health": {"max": 250}, "Tint": {"color": [1, 0.5, 0]}, "StayAwake": {}, "Transform": {"scale": [2, 2, 2]}}})");
        writeFile("wall.json", R"({"components": {"Health": {"max": 40, "value": 10}}})");
        addPrefabFolder("test_prefabs", "test_prefabs");
        std::string message;
        reloadDataTable("test_prefabs", message);
    }
    ~Files() { fs::remove_all(kFolder); }
};
} // namespace

TEST_CASE("prefab files: an entity from its file") {
    Files files;
    Scene scene;
    CHECK(prefabFilesOf("test_prefabs") == std::vector<std::string>{"hut", "wall"});
    CHECK(prefabFilePath("hut") == "test_prefabs/hut.json");
    const EntityId e = spawnPrefabFile(scene, "hut", {1.0f, 2.0f, 3.0f}, 90.0f);
    REQUIRE(e != kNoEntity);
    CHECK(scene.registry.get<Name>(e)->kind == "hut");
    CHECK(scene.registry.get<Transform>(e)->position.y == doctest::Approx(2.0f));
    CHECK(scene.registry.get<Transform>(e)->yawDeg == doctest::Approx(90.0f));
    CHECK(scene.registry.get<Transform>(e)->scale.x == doctest::Approx(2.0f));
    CHECK(scene.registry.get<Tint>(e)->color.y == doctest::Approx(0.5f));
    CHECK(scene.registry.has<StayAwake>(e));
    CHECK(scene.registry.get<combat::Health>(e)->value == 250); // starts with all of it
    CHECK(scene.registry.get<combat::Health>(spawnPrefabFile(scene, "wall", {}))->value == 10);
    CHECK(spawnPrefabFile(scene, "tent", {}) == kNoEntity);
    combat::Health h;
    CHECK(readPrefabComponent("wall", h));
    CHECK(h.max == 40);
    Tint t;
    CHECK_FALSE(readPrefabComponent("wall", t));
}

TEST_CASE("prefab files: a table over them") {
    Files files;
    DataTable* t = dataTable("test_prefabs");
    REQUIRE(t);
    CHECK(t->getString(t->findRow("hut"), "Tint.color") == "1;0.5;0");
    CHECK(t->getString(t->findRow("wall"), "Tint.color") == "");
    REQUIRE(tableType("test_prefabs"));
    CHECK(tableType("test_prefabs")->field("Health.max")->type == FieldType::Int);
    t->setCell(t->findRow("hut"), t->findColumn("Health.max"), "300"); // an edit not saved: the next one made has it
    t->setCell(t->findRow("hut"), t->findColumn("Tint.color"), "1;2"); // a colour short of a number: not taken
    Scene scene;
    CHECK(scene.registry.get<combat::Health>(spawnPrefabFile(scene, "hut", {}))->max == 300);
    std::string message;
    REQUIRE(saveDataTable("test_prefabs", message));
    const auto hut = readFile("hut.json");
    CHECK(hut["components"]["Health"]["max"] == 300);
    CHECK(hut["components"].contains("StayAwake")); // no fields, no column: left as it was
    CHECK(hut["note"] == "kept");
    CHECK(hut["components"]["Tint"]["color"] == nlohmann::ordered_json::array({1, 0.5, 0}));
    CHECK_FALSE(readFile("wall.json")["components"].contains("Tint"));
}

TEST_CASE("prefab files: saving an edited one") {
    Files files;
    Scene scene;
    const EntityId e = spawnPrefabFile(scene, "hut", {5.0f, 0.0f, 0.0f});
    scene.registry.add<BlobShadow>(e); // what the code adds to one: not the file's
    const PrefabCopy made = rememberPrefab(scene, e);
    std::string message;
    CHECK(savePrefabFile(scene, e, "hut", made, message));
    CHECK(readFile("hut.json")["components"].size() == 4); // nothing changed: nothing written

    scene.registry.get<combat::Health>(e)->max = 99;
    scene.registry.remove<StayAwake>(e);
    REQUIRE(addComponentByName(scene, e, "dangine::combat::Team"));
    REQUIRE(savePrefabFile(scene, e, "hut", made, message));
    const auto c = readFile("hut.json")["components"];
    CHECK(c["Health"]["max"] == 99);
    CHECK_FALSE(c["Health"].contains("value"));
    CHECK_FALSE(c.contains("StayAwake"));
    CHECK_FALSE(c.contains("BlobShadow"));
    CHECK(c.contains("Team"));
    CHECK_FALSE(c["Transform"].contains("position"));
    CHECK(c["Tint"]["color"] == nlohmann::ordered_json::array({1, 0.5, 0}));
    CHECK(scene.registry.get<combat::Health>(spawnPrefabFile(scene, "hut", {}))->value == 99); // the next one has it
}
