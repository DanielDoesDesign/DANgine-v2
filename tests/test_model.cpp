#include <dangine/model.h>

#include <doctest/doctest.h>

using namespace dangine;

TEST_CASE("obj: Blockbench-style quads, materials, flipped UVs, negative indices") {
    const std::string obj = R"(# Made in Blockbench
mtllib chest.mtl
o body
v 0 0 0
v 1 0 0
v 1 1 0
v 0 1 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
vn 0 0 1
usemtl m_wood
f 1/1/1 2/2/1 3/3/1 4/4/1
usemtl m_iron
f -4/-4/-1 -3/-3/-1 -2/-2/-1
usemtl m_wood
f 1//1 3//1 4//1
)";
    const std::string mtl = "newmtl m_wood\nmap_Kd chest.png\nnewmtl m_iron\nmap_Kd iron.png\n";
    ObjModel m;
    std::string error;
    REQUIRE(parseObjModel(obj, mtl, "assets/models/", m, error));
    REQUIRE(m.parts.size() == 2);
    CHECK(m.parts[0].texture == "assets/models/chest.png");
    CHECK(m.parts[1].texture == "assets/models/iron.png");
    CHECK(m.parts[0].mesh.indices.size() == 9); // quad (2 tris) + tri, same material merged
    CHECK(m.parts[1].mesh.indices.size() == 3);
    CHECK(m.parts[0].mesh.vertices[0].uv.y == doctest::Approx(1.0f)); // OBJ v=0 -> bottom -> 1
    CHECK(m.parts[0].mesh.vertices[2].uv.y == doctest::Approx(0.0f));
    CHECK(m.parts[0].mesh.vertices[0].normal.z == doctest::Approx(1.0f));
    CHECK(m.parts[1].mesh.vertices[0].position == glm::vec3(0, 0, 0)); // -4 of 4 = first
    CHECK(m.boundsMax == glm::vec3(1, 1, 0));
}

TEST_CASE("obj: errors") {
    ObjModel m;
    std::string error;
    CHECK_FALSE(parseObjModel("v 0 0 0\nf 1 2 3\n", "", "", m, error));
    CHECK(error.find("line 2") != std::string::npos);
    CHECK_FALSE(parseObjModel("v 0 0 0\n", "", "", m, error));
    CHECK(error == "no faces");
}

TEST_CASE("obj: per-object bounds (one per Blockbench cube)") {
    const std::string obj = "o left\nv 0 0 0\nv 1 0 0\nv 1 2 0\nf 1 2 3\n"
                            "o empty\n"
                            "o right\nv 5 0 0\nv 6 0 1\nv 6 3 1\nf 4 5 6\n";
    ObjModel m;
    std::string error;
    REQUIRE(parseObjModel(obj, "", "", m, error));
    REQUIRE(m.objects.size() == 2);
    CHECK(m.objects[0].name == "left");
    CHECK(m.objects[0].boundsMax == glm::vec3(1, 2, 0));
    CHECK(m.objects[1].name == "right");
    CHECK(m.objects[1].boundsMin == glm::vec3(5, 0, 0));
    CHECK(m.objects[1].boundsMax == glm::vec3(6, 3, 1));
}
