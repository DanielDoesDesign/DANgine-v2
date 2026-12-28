#include <dangine/model.h>

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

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

TEST_CASE("obj: an untextured material's Kd colours its vertices; a textured one stays white") {
    const std::string obj = "v 0 0 0\nv 1 0 0\nv 1 1 0\nusemtl red\nf 1 2 3\nusemtl tex\nf 1 2 3\n";
    const std::string mtl = "newmtl red\nKd 1 0 0\nnewmtl tex\nKd 0.5 0.5 0.5\nmap_Kd t.png\n";
    ObjModel m;
    std::string error;
    REQUIRE(parseObjModel(obj, mtl, "", m, error));
    REQUIRE(m.parts.size() == 2);
    CHECK(m.parts[0].mesh.vertices[0].color == glm::vec4(1, 0, 0, 1));
    CHECK(m.parts[1].mesh.vertices[0].color == glm::vec4(1.0f));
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

namespace {
// A .vox as the source's vox_builder writes it: SIZE, XYZI, RGBA under MAIN.
std::string voxFile(int sx, int sy, int sz, const std::vector<std::array<std::uint8_t, 4>>& voxels, bool palette = true) {
    const auto u32 = [](std::string& s, std::uint32_t v) { char b[4]; std::memcpy(b, &v, 4); s.append(b, 4); };
    const auto chunk = [&](const char* tag, const std::string& content) {
        std::string c(tag, 4);
        u32(c, static_cast<std::uint32_t>(content.size()));
        u32(c, 0);
        return c + content;
    };
    std::string size, xyzi, rgba;
    u32(size, sx), u32(size, sy), u32(size, sz);
    u32(xyzi, static_cast<std::uint32_t>(voxels.size()));
    for (const auto& v : voxels) xyzi.append(reinterpret_cast<const char*>(v.data()), 4);
    for (int i = 0; i < 256; ++i) u32(rgba, i == 0 ? 0xFF0000FFu : i == 1 ? 0xFF00FF00u : 0xFFFFFFFFu); // index 1 red, 2 green
    std::string children = chunk("SIZE", size) + chunk("XYZI", xyzi) + (palette ? chunk("RGBA", rgba) : std::string());
    std::string out = "VOX ";
    u32(out, 200);
    out += "MAIN";
    u32(out, 0);
    u32(out, static_cast<std::uint32_t>(children.size()));
    return out + children;
}
} // namespace

TEST_CASE("vox: greedy faces, palette colours, Y up on the ground, centred") {
    ObjModel m;
    std::string error;
    // Two red voxels side by side along x: one box of 6 merged faces (not 10 single ones).
    REQUIRE(parseVoxModel(voxFile(2, 1, 1, {{0, 0, 0, 1}, {1, 0, 0, 1}}), m, error, 1.0f));
    REQUIRE(m.parts.size() == 1);
    CHECK(m.parts[0].mesh.vertices.size() == 24);
    CHECK(m.parts[0].mesh.indices.size() == 36);
    CHECK(m.parts[0].texture.empty());
    CHECK(m.parts[0].mesh.vertices[0].color == glm::vec4(1.0f, 0.0f, 0.0f, 1.0f));
    CHECK(m.boundsMin == glm::vec3(-1.0f, 0.0f, -0.5f));
    CHECK(m.boundsMax == glm::vec3(1.0f, 1.0f, 0.5f));
    // A stack along vox z is along y here (z up becomes y up), at the default 0.1 m a voxel.
    REQUIRE(parseVoxModel(voxFile(1, 1, 3, {{0, 0, 0, 1}, {0, 0, 1, 2}, {0, 0, 2, 1}}), m, error));
    CHECK(m.boundsMax.y == doctest::Approx(0.3f));
    CHECK(m.parts[0].mesh.vertices.size() == 4 * (2 + 3 * 4)); // top, bottom, and 3 colour runs on each of 4 sides
    // Outward winding: each triangle's normal agrees with its vertices' normal.
    const MeshData& mesh = m.parts[0].mesh;
    for (std::size_t t = 0; t < mesh.indices.size(); t += 3) {
        const Vertex &a = mesh.vertices[mesh.indices[t]], &b = mesh.vertices[mesh.indices[t + 1]], &c = mesh.vertices[mesh.indices[t + 2]];
        CHECK(glm::dot(glm::cross(b.position - a.position, c.position - a.position), a.normal) > 0.0f);
    }
}

TEST_CASE("vox: errors and no palette") {
    ObjModel m;
    std::string error;
    CHECK_FALSE(parseVoxModel("not a vox", m, error));
    CHECK_FALSE(parseVoxModel(voxFile(1, 1, 1, {}), m, error));
    REQUIRE(parseVoxModel(voxFile(1, 1, 1, {{0, 0, 0, 1}}, false), m, error));
    CHECK(m.parts[0].mesh.vertices[0].color.r == doctest::Approx(0.7f)); // grey without an RGBA chunk
}
