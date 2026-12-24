// Blockbench rigs: a hand-written fixture (bones, a rotated inflated cube, a mesh, an animation
// with timeline events) and every real prop in tools/blockbench/models checked corner by corner
// (position, UV, winding) against its OBJ export, which is known good.
#include <dangine/bbmodel.h>
#include <dangine/model.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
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

std::filesystem::path source(const char* relative) { return std::filesystem::path(DANGINE_SOURCE_DIR) / relative; }

bool near3(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f) { return glm::length(a - b) < eps; }

// Corners as rounded (x, y, z, u, v) tuples, sorted: two meshes match when these are equal.
using Corner = std::array<long, 5>;
Corner corner(const glm::vec3& p, const glm::vec2& uv) {
    const auto r = [](float f, float scale) { return std::lround(f * scale); };
    return {r(p.x, 1024), r(p.y, 1024), r(p.z, 1024), r(uv.x, 4096), r(uv.y, 4096)};
}

// Every triangle's winding agrees with its vertex normals (front faces counter-clockwise).
bool windingMatchesNormals(const MeshData& mesh, const glm::mat4& m) {
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const Vertex& a = mesh.vertices[mesh.indices[i]];
        const Vertex& b = mesh.vertices[mesh.indices[i + 1]];
        const Vertex& c = mesh.vertices[mesh.indices[i + 2]];
        const glm::vec3 n = glm::cross(glm::vec3(m * glm::vec4(b.position - a.position, 0)),
                                       glm::vec3(m * glm::vec4(c.position - a.position, 0)));
        if (glm::dot(n, glm::mat3(m) * a.normal) <= 0.0f) return false;
    }
    return true;
}

} // namespace

TEST_CASE("bbmodel: fixture bones, geometry, textures") {
    Rig rig;
    std::string error;
    REQUIRE_MESSAGE(parseBbmodel(slurp(source("tests/data/rig_test.bbmodel")), "", rig, error), error);
    CHECK(rig.name == "rig_test");
    REQUIRE(rig.bones.size() == 2);
    CHECK(rig.bones[0].name == "body");
    CHECK(rig.bones[0].parent == -1);
    CHECK(rig.bones[1].name == "grip");
    CHECK(rig.bones[1].parent == 0);
    CHECK(near3(rig.bones[1].pivot, {0, 0.75f, 0}));
    CHECK(rig.findBone("grip") == 1);
    CHECK(rig.findBone("tail") == -1);

    REQUIRE(rig.textures.size() == 1);
    CHECK(rig.textures[0].width == 1);
    CHECK(rig.textures[0].rgba.size() == 4);

    REQUIRE(rig.parts.size() == 3); // body, grip, the loose mesh
    const auto part = [&](int bone) -> const RigPart& {
        return *std::find_if(rig.parts.begin(), rig.parts.end(), [&](const RigPart& p) { return p.bone == bone; });
    };
    CHECK(part(0).mesh.vertices.size() == 5 * 4); // the "down" face has no texture (null): skipped
    CHECK(part(0).texture == 0);
    // The blade: 2 x 16 inflated by 0.5 -> 3 x 17, turned 45 degrees about Y, relative to the grip pivot.
    const MeshData& blade = part(1).mesh;
    REQUIRE(blade.vertices.size() == 24);
    float maxX = -1e9f, maxY = -1e9f, minY = 1e9f;
    for (const Vertex& v : blade.vertices) {
        maxX = std::max(maxX, v.position.x);
        maxY = std::max(maxY, v.position.y);
        minY = std::min(minY, v.position.y);
    }
    CHECK(maxX == doctest::Approx(1.5f * std::sqrt(2.0f) / 16.0f));
    CHECK(minY == doctest::Approx(-0.5f / 16.0f));
    CHECK(maxY == doctest::Approx(16.5f / 16.0f));
    const RigPart& tri = part(-1);
    REQUIRE(tri.mesh.indices.size() == 3);
    CHECK(near3(tri.mesh.vertices[0].normal, {0, 0, 1}));
    CHECK(tri.mesh.vertices[2].uv.y == doctest::Approx(0.0f)); // pixel v 0 = the image's top row
    for (const RigPart& p : rig.parts) CHECK(windingMatchesNormals(p.mesh, glm::mat4(1)));

    CHECK(rig.boundsMax.y == doctest::Approx((12.0f + 16.5f) / 16.0f));
    CHECK(rig.boundsMax.z == doctest::Approx(0.5f));
}

TEST_CASE("bbmodel: fixture animations, events and posing") {
    Rig rig;
    std::string error;
    REQUIRE(parseBbmodel(slurp(source("tests/data/rig_test.bbmodel")), "", rig, error));
    REQUIRE(rig.clips.clips.size() == 2);
    const Clip* swing = rig.clips.find("swing");
    REQUIRE(swing);
    CHECK(swing->loop == Loop::Loop);
    CHECK(swing->duration == 1.0f);
    REQUIRE(swing->events.size() == 3);
    CHECK(swing->events[0].name == "sound");
    CHECK(swing->events[0].data == "whoosh");
    CHECK(swing->events[1].name == "hit");
    CHECK(swing->events[1].time == 0.5f);
    CHECK(swing->events[2].name == "sound");
    CHECK(swing->events[2].data == "swing big");
    CHECK(swing->sample("grip", 0.25f).rotation.x == doctest::Approx(-45.0f));
    CHECK(swing->sample("grip", 0.5f).position.y == doctest::Approx(0.5f)); // 8 units
    CHECK(swing->sample("grip", 0.5f).position.z == 0.0f);                  // Molang reads as 0
    const Clip* idle = rig.clips.find("idle");
    REQUIRE(idle);
    CHECK(idle->loop == Loop::Hold);
    CHECK(idle->duration == 0.25f); // length 0: the last key
    CHECK(idle->sample("body", 1.0f).scale.y == 2.0f);

    // Rest pose: the grip sits at its pivot. At 0.5 s it has turned -90 about X (blade up -> forward)
    // and moved up 0.5 m.
    std::vector<glm::mat4> pose;
    poseRig(rig, {}, pose);
    REQUIRE(pose.size() == 2);
    CHECK(near3(glm::vec3(pose[1] * glm::vec4(0, 0, 0, 1)), {0, 0.75f, 0}));
    ClipPlayer player;
    player.play(swing);
    std::vector<std::string> fired;
    player.update(0.5f, [&](const ClipEvent& e) { fired.push_back(e.name); });
    CHECK(fired == std::vector<std::string>{"sound"}); // "hit" at 0.5 fires on the next step
    poseRig(rig, clipSampler(rig, player), pose);
    CHECK(near3(glm::vec3(pose[1] * glm::vec4(0, 0, 0, 1)), {0, 1.25f, 0}));
    CHECK(near3(glm::vec3(pose[1] * glm::vec4(0, 1, 0, 0)), {0, 0, -1}));
    CHECK(partMatrix(pose, RigPart{}) == glm::mat4(1.0f));

    ClipLibrary lib;
    REQUIRE(parseBbmodelClips(slurp(source("tests/data/rig_test.bbmodel")), lib, error));
    REQUIRE(lib.find("swing"));
    CHECK(lib.find("swing")->find("grip") != nullptr); // by the animator's name
    CHECK_FALSE(parseBbmodel("[1, 2]", "", rig, error));
}

TEST_CASE("bbmodel: every prop matches its OBJ export (positions, UVs, winding)") {
    const std::filesystem::path dir = source("tools/blockbench/models");
    const std::filesystem::path objDir = source("game/sandbox/assets/models/bb");
    int compared = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.path().extension() != ".bbmodel") continue;
        const std::string stem = entry.path().stem().string();
        const std::filesystem::path objPath = objDir / (stem + ".obj");
        if (!std::filesystem::exists(objPath)) continue;
        CAPTURE(stem);
        Rig rig;
        std::string error;
        REQUIRE_MESSAGE(parseBbmodel(slurp(entry.path()), "", rig, error), error);
        ObjModel obj;
        REQUIRE(parseObjModel(slurp(objPath), "", "", obj, error));
        CHECK(near3(rig.boundsMin, obj.boundsMin, 1e-3f));
        CHECK(near3(rig.boundsMax, obj.boundsMax, 1e-3f));

        std::vector<glm::mat4> pose;
        poseRig(rig, {}, pose);
        std::vector<Corner> mine, theirs;
        for (const RigPart& p : rig.parts) {
            const glm::mat4 m = partMatrix(pose, p);
            CHECK(windingMatchesNormals(p.mesh, m));
            for (const Vertex& v : p.mesh.vertices) mine.push_back(corner(glm::vec3(m * glm::vec4(v.position, 1)), v.uv));
        }
        for (const ModelPart& p : obj.parts) {
            for (const Vertex& v : p.mesh.vertices) theirs.push_back(corner(v.position, v.uv));
        }
        std::sort(mine.begin(), mine.end());
        std::sort(theirs.begin(), theirs.end());
        CHECK(mine.size() == theirs.size());
        CHECK(mine == theirs);
        ++compared;
    }
    CHECK(compared >= 30);
}
