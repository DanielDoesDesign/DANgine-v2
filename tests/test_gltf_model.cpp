// The glTF loader on the checked-in Blender fixture (tests/data/cave_fixture.glb, built by
// tools/Blender/make_fixture.py; its counts are in cave_fixture.export.json): the area nodes, the portal,
// the collision mesh, the extras, the material's image, and the failures.
#include <dangine/gltf_model.h>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace dangine;

namespace {

std::string slurp(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::filesystem::path source(const char* relative) {
    return std::filesystem::path(DANGINE_SOURCE_DIR) / relative;
}

GltfModel loadFixture() {
    GltfModel m;
    std::string error;
    const std::string bytes = slurp(source("tests/data/cave_fixture.glb"));
    REQUIRE_MESSAGE(parseGltfModel(bytes, "", m, error), error);
    return m;
}

std::size_t triangles(const GltfNode& node) {
    std::size_t n = 0;
    for (const GltfPart& part : node.parts)
        n += part.mesh.indices.size() / 3;
    return n;
}

} // namespace

TEST_CASE("gltf: the cave fixture's counts and node tree") {
    const GltfModel m = loadFixture();
    CHECK(m.nodes.size() == 8);
    CHECK(m.meshCount == 6);
    CHECK(m.materials.size() == 1);
    CHECK(m.images.size() == 1);
    // The export report counts drawn triangles: portals (2) and collision meshes (12) are left out.
    CHECK(m.triangleCount() == 678);
    std::size_t drawn = 0;
    for (const GltfNode& node : m.nodes) {
        if (!node.extras.contains("dg_portal") && !node.extras.contains("dg_collision"))
            drawn += triangles(node);
    }
    CHECK(drawn == 664);

    const int hall = m.find("AREA_hall"), start = m.find("AREA_start");
    REQUIRE(hall >= 0);
    REQUIRE(start >= 0);
    CHECK(m.nodes[hall].parent == -1);
    CHECK(m.nodes[start].parent == -1);
    CHECK(m.nodes[hall].mesh == -1);
    CHECK(m.nodes[hall].parts.empty());

    // Each object sits under its area's node; the drawn triangles per area match the export report.
    const auto parentName = [&](const char* name) {
        const int i = m.find(name);
        REQUIRE(i >= 0);
        return m.nodes[m.nodes[i].parent].name;
    };
    CHECK(parentName("start_rock") == "AREA_start");
    CHECK(parentName("PORTAL_start__hall") == "AREA_start");
    CHECK(parentName("start_floor_col") == "AREA_start");
    CHECK(parentName("hall_rock") == "AREA_hall");
    CHECK(parentName("boulder") == "AREA_hall");
    CHECK(parentName("boulder_2") == "AREA_hall"); // boulder.001, renamed on export
    CHECK(m.nodes[hall].children.size() == 3);
    std::size_t hallTris = 0, startTris = 0;
    for (int c : m.nodes[hall].children)
        hallTris += triangles(m.nodes[c]);
    for (int c : m.nodes[start].children)
        startTris += triangles(m.nodes[c]);
    CHECK(hallTris == 352);
    CHECK(startTris == 312 + 2 + 12); // start_rock, the portal, start_floor_col
}

TEST_CASE("gltf: extras, the portal and the collision mesh") {
    const GltfModel m = loadFixture();
    const GltfNode& hall = m.nodes[m.find("AREA_hall")];
    CHECK(hall.extras.value("dg_area", "") == "hall");
    REQUIRE(hall.extras.contains("dg_ambient"));
    CHECK(hall.extras["dg_ambient"].size() == 3);
    CHECK(hall.extras["dg_ambient"][1].get<float>() == doctest::Approx(0.22f));
    CHECK(m.nodes[m.find("AREA_start")].extras.value("dg_area", "") == "start");
    CHECK(m.nodes[m.find("start_rock")].extras == nlohmann::json::object());

    const GltfNode& portal = m.nodes[m.find("PORTAL_start__hall")];
    CHECK(portal.extras["dg_portal"] == nlohmann::json({"start", "hall"}));
    REQUIRE(portal.parts.size() == 1);
    CHECK(portal.parts[0].material == -1);
    CHECK(triangles(portal) >= 1);
    // One planar polygon: every corner's normal is the same.
    for (const Vertex& v : portal.parts[0].mesh.vertices) {
        CHECK(glm::dot(v.normal, portal.parts[0].mesh.vertices[0].normal) == doctest::Approx(1.0f));
    }

    int collision = 0;
    for (const GltfNode& node : m.nodes) {
        const bool col = node.name.size() > 4 && node.name.ends_with("_col");
        CHECK(node.extras.value("dg_collision", false) == col);
        collision += col;
    }
    CHECK(collision == 1);
    CHECK(m.nodes[m.find("start_floor_col")].parts.size() == 1);
}

TEST_CASE("gltf: transforms are baked into scene space") {
    const GltfModel m = loadFixture();
    const GltfNode& a = m.nodes[m.find("boulder")];
    const GltfNode& b = m.nodes[m.find("boulder_2")];
    CHECK(a.local[3] == glm::vec4(11.5f, 0.5f, -1.5f, 1.0f));
    CHECK(a.world == a.local); // the area node has no transform
    // Same shape, placed 3 m apart along z: the baked vertices differ by exactly that.
    REQUIRE(a.parts.size() == 1);
    REQUIRE(b.parts.size() == 1);
    REQUIRE(a.parts[0].mesh.vertices.size() == b.parts[0].mesh.vertices.size());
    glm::vec3 ca(0.0f), cb(0.0f);
    for (const Vertex& v : a.parts[0].mesh.vertices)
        ca += v.position;
    for (const Vertex& v : b.parts[0].mesh.vertices)
        cb += v.position;
    const float n = static_cast<float>(a.parts[0].mesh.vertices.size());
    CHECK((cb - ca).z / n == doctest::Approx(3.0f).epsilon(0.01));
    CHECK(m.boundsMin.x < m.boundsMax.x);
    CHECK(m.boundsMax.x >= 11.5f);
}

TEST_CASE("gltf: the material and its image") {
    const GltfModel m = loadFixture();
    const GltfMaterial& rock = m.materials[0];
    CHECK(rock.name == "cave_rock");
    CHECK(rock.baseColor == glm::vec4(1.0f));
    REQUIRE(rock.image == 0);
    const GltfImage& image = m.images[0];
    CHECK(image.name == "cave_rock");
    CHECK(image.pixels.width == 16); // a 16x16 PNG, decoded to RGBA
    CHECK(image.pixels.height == 16);
    CHECK(image.pixels.rgba.size() == static_cast<std::size_t>(image.pixels.width) * image.pixels.height * 4);
    CHECK(m.nodes[m.find("start_rock")].parts[0].material == 0);
    // The fixture has no COLOR_0: the vertex colour is white.
    for (const Vertex& v : m.nodes[m.find("hall_rock")].parts[0].mesh.vertices) {
        CHECK(v.color == glm::vec4(1.0f));
    }
}

TEST_CASE("gltf: failures say why") {
    GltfModel m;
    std::string error;
    CHECK_FALSE(loadGltfModel("no/such/level.glb", m, error));
    CHECK(error == "cannot read no/such/level.glb");
    error.clear();
    CHECK_FALSE(parseGltfModel("# Made in Blockbench\nv 0 0 0\n", "", m, error));
    CHECK(error == "not a glTF file");
    error.clear();
    CHECK_FALSE(parseGltfModel("", "", m, error));
    CHECK(error == "not a glTF file");
    error.clear();
    const std::string draco = R"({"asset": {"version": "2.0"},
        "extensionsUsed": ["KHR_draco_mesh_compression"],
        "extensionsRequired": ["KHR_draco_mesh_compression"]})";
    CHECK_FALSE(parseGltfModel(draco, "", m, error));
    CHECK(error == "unsupported extension KHR_draco_mesh_compression");
    CHECK(m.nodes.empty()); // `out` is untouched on failure
}
