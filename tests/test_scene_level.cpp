// Scene levels on the checked-in Blender fixture (tests/data/cave_fixture.glb, built by
// tools/Blender/make_fixture.py): the contract read from the export, its collision on Jolt triangle
// meshes (a character stands on and walks through the cave, rays report the area), the area graph and
// where a point is in it.
//
// The fixture in engine space: room "start" spans x -3..3, z -3..3, floor y 0, 3 m high; a tunnel (x 3..7,
// 2 m wide, 2 m high) joins it to room "hall" (x 7..13), with the portal across it at x 5. start collides
// only with start_floor_col (a slab x -3..5, top y 0); hall collides with its drawn rock and boulders.
#include <dangine/collision.h>
#include <dangine/gltf_model.h>
#include <dangine/scene_level.h>

#include <doctest/doctest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>

using namespace dangine;

namespace {

GltfModel loadFixture() {
    std::ifstream in(std::filesystem::path(DANGINE_SOURCE_DIR) / "tests/data/cave_fixture.glb", std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    GltfModel m;
    std::string error;
    REQUIRE_MESSAGE(parseGltfModel(ss.str(), "", m, error), error);
    return m;
}

const glm::vec3 kDown(0.0f, -1.0f, 0.0f);

} // namespace

TEST_CASE("scene level: the fixture's areas, portal and collision meshes") {
    const GltfModel m = loadFixture();
    const SceneLayout layout = readSceneLayout(m);
    CHECK(layout.warnings.empty());
    REQUIRE(layout.areas.size() == 2);
    const int start = layout.find("start"), hall = layout.find("hall");
    REQUIRE(start >= 0);
    REQUIRE(hall >= 0);
    CHECK(layout.find("nowhere") == -1);

    const SceneArea& s = layout.areas[static_cast<std::size_t>(start)];
    CHECK(s.collisionMeshes);
    REQUIRE(s.collision.size() == 1);
    CHECK(m.nodes[static_cast<std::size_t>(s.collision[0])].name == "start_floor_col");
    REQUIRE(s.render.size() == 1);
    CHECK(m.nodes[static_cast<std::size_t>(s.render[0])].name == "start_rock");

    const SceneArea& h = layout.areas[static_cast<std::size_t>(hall)];
    CHECK_FALSE(h.collisionMeshes);
    CHECK(h.render.size() == 3); // the rock and two boulders
    CHECK(h.collision == h.render);
    CHECK(h.extras.contains("dg_ambient"));
    CHECK(h.bounds.min.x == doctest::Approx(5.0f).epsilon(0.01));
    CHECK(h.bounds.max.x > 12.8f);
    CHECK(h.bounds.min.y == doctest::Approx(-0.1f)); // the boulders (radius 0.6 at 0.5) sink into the floor

    REQUIRE(layout.portals.size() == 1);
    const ScenePortal& p = layout.portals[0];
    CHECK(p.areas[0] == start);
    CHECK(p.areas[1] == hall);
    REQUIRE(p.polygon.size() == 4);
    for (const glm::vec3& c : p.polygon) CHECK(c.x == doctest::Approx(5.0f));
    // In order around the outline: neighbours share a side (y or z), opposite corners do not.
    for (std::size_t i = 0; i < 4; ++i) {
        const glm::vec3 a = p.polygon[i], b = p.polygon[(i + 1) % 4];
        CHECK((std::abs(a.y - b.y) < 1e-4f || std::abs(a.z - b.z) < 1e-4f));
    }
}

TEST_CASE("scene level: collision on Jolt triangle meshes") {
    const GltfModel m = loadFixture();
    const SceneLayout layout = readSceneLayout(m);
    const int start = layout.find("start"), hall = layout.find("hall");
    CollisionWorld world;
    const std::size_t tris = addSceneCollision(world, m, layout, 7);
    CHECK(tris > 300);
    CHECK(world.colliderCount() == 2); // one mesh per area
    const std::vector<ColliderInfo> infos = world.colliders();
    for (const ColliderInfo& c : infos) {
        CHECK(c.mesh);
        CHECK(c.tag == 7);
    }

    SUBCASE("rays land on each area's floor and say which area") {
        RayHit hit;
        REQUIRE(world.raycast({0.0f, 1.0f, 0.0f}, kDown, 5.0f, hit));
        CHECK(hit.point.y == doctest::Approx(0.0f).epsilon(1e-3));
        CHECK(hit.normal.y == doctest::Approx(1.0f));
        CHECK(hit.area == start);
        REQUIRE(world.raycast({10.0f, 1.0f, 0.0f}, kDown, 5.0f, hit));
        CHECK(hit.point.y == doctest::Approx(0.0f).epsilon(1e-3));
        CHECK(hit.area == hall);
        // hall's far wall faces in: a ray from inside stops on it.
        REQUIRE(world.raycast({10.0f, 1.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 10.0f, hit));
        CHECK(hit.point.x > 12.7f);
        CHECK(hit.point.x < 13.3f);
        CHECK(hit.normal.x < -0.5f);
        // From outside the cave the shell's back faces let the ray through.
        CHECK_FALSE(world.raycast({10.0f, 10.0f, 0.0f}, kDown, 5.0f, hit));
    }

    SUBCASE("a character lands on the floor and walks through the tunnel into hall") {
        Character ch;
        const CharacterShape shape;
        glm::vec3 pos(0.0f, 1.0f, 0.0f);
        CharacterState st;
        for (int i = 0; i < 60; ++i) st = world.moveCharacter(ch, shape, pos, {0.0f, -8.0f, 0.0f}, 1.0f / 60.0f, false), pos = st.position;
        CHECK(st.onGround);
        CHECK(pos.y == doctest::Approx(0.0f).epsilon(0.02));
        for (int i = 0; i < 240 && pos.x < 10.0f; ++i) st = world.moveCharacter(ch, shape, pos, {4.0f, -1.0f, 0.0f}, 1.0f / 60.0f, true), pos = st.position;
        CHECK(pos.x >= 10.0f);
        CHECK(st.onGround);
        CHECK(pos.y == doctest::Approx(0.0f).epsilon(0.02));
        // Walking on into hall's far wall stops short of it.
        for (int i = 0; i < 120; ++i) st = world.moveCharacter(ch, shape, pos, {4.0f, -1.0f, 0.0f}, 1.0f / 60.0f, true), pos = st.position;
        CHECK(pos.x < 13.0f - shape.radius + 0.25f);
        CHECK(pos.x > 12.0f);
    }

    SUBCASE("removing the tag takes the cave away") {
        world.removeTagged(7);
        CHECK(world.colliderCount() == 0);
        RayHit hit;
        CHECK_FALSE(world.raycast({0.0f, 1.0f, 0.0f}, kDown, 5.0f, hit));
    }
}

TEST_CASE("scene level: the area graph and where a point is") {
    const GltfModel m = loadFixture();
    const SceneLayout layout = readSceneLayout(m);
    const int start = layout.find("start"), hall = layout.find("hall");
    CollisionWorld world;
    addSceneCollision(world, m, layout);
    AreaGraph g = sceneAreaGraph(layout);
    REQUIRE(g.areas.size() == 2);
    REQUIRE(g.portals.size() == 1);
    CHECK(g.areas[static_cast<std::size_t>(start)].portals == std::vector<int>{0});
    CHECK(g.areas[static_cast<std::size_t>(hall)].portals == std::vector<int>{0});
    CHECK(areaHops(g, start)[static_cast<std::size_t>(hall)] == 1);

    g.locate = [&world, &g](const glm::vec3& p) { return sceneAreaAt(world, g, p); };
    CHECK(areaAt(g, {0.0f, 0.0f, 0.0f}) == start);
    CHECK(areaAt(g, {4.0f, 0.0f, 0.0f}) == start); // start's collision slab reaches the portal
    CHECK(areaAt(g, {6.0f, 0.0f, 0.0f}) == hall);  // hall's half of the tunnel
    CHECK(areaAt(g, {10.0f, 1.6f, 1.0f}) == hall); // an eye above the floor
    CHECK(areaAt(g, {10.0f, 30.0f, 0.0f}) == -1);  // far above the cave: nowhere
    // A box standing in hall (no area of its own) does not hide the floor under it.
    world.addBox({{9.5f, 0.0f, -0.5f}, {10.5f, 1.0f, 0.5f}});
    CHECK(areaAt(g, {10.0f, 1.0f, 0.0f}) == hall);

    // Seen from inside start, looking down the tunnel, hall shows through the portal.
    const glm::vec3 eye(0.0f, 1.0f, 0.0f);
    const glm::mat4 view = glm::lookAt(eye, glm::vec3(10.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 proj = glm::perspective(glm::radians(70.0f), 16.0f / 9.0f, 0.05f, 100.0f);
    const AreaVisibility seen = visibleAreas(g, eye, proj * view);
    CHECK_FALSE(seen.fallback);
    REQUIRE(seen.areas.size() == 2);
    CHECK(seen.areas[0] == start);
    CHECK(seen.areas[1] == hall);
    // Facing away, hall is culled.
    const glm::mat4 back = glm::lookAt(eye, glm::vec3(-10.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    CHECK(visibleAreas(g, eye, proj * back).areas == std::vector<int>{start});
}
