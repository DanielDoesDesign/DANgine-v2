#include <dangine/core_systems.h>
#include <dangine/entity.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <doctest/doctest.h>

using namespace dangine;

namespace {
Entity make(Scene& s, const char* kind, glm::vec3 at = {}, float yawDeg = 0.0f) {
    Entity e(s, s.registry.create());
    e.add<Name>({kind});
    e.add<Transform>({at, yawDeg});
    return e;
}
bool near(glm::vec3 a, glm::vec3 b) { return glm::length(a - b) < 1e-4f; }
} // namespace

TEST_CASE("scene node: a child's transform is local to its parent; the world transform goes up to the root") {
    Scene s;
    Entity pivot = make(s, "pivot", {10, 0, 0}, 90.0f); // turned left: its +x points to world -z
    Entity arm = make(s, "arm", {2, 0, 0});
    Entity cam = make(s, "camera", {0, 3, 0});
    CHECK(pivot.attachChild(arm));
    CHECK(arm.attachChild(cam));
    CHECK(arm.parent() == pivot);
    CHECK(pivot.children().size() == 1);
    CHECK(near(arm.worldPosition(), {10, 0, -2}));
    CHECK(near(cam.worldPosition(), {10, 3, -2}));
    CHECK(arm.transform().position == glm::vec3(2, 0, 0)); // attaching does not touch the local transform
    // Turning the pivot carries the subtree.
    pivot.transform().yawDeg = 180.0f;
    CHECK(near(cam.worldPosition(), {8, 3, 0}));
    // A root's world transform is its own.
    CHECK(near(pivot.worldPosition(), {10, 0, 0}));
}

TEST_CASE("scene node: one parent at a time, no loops; detaching gives back a root") {
    Scene s;
    Entity a = make(s, "a"), b = make(s, "b"), c = make(s, "c");
    CHECK(a.attachChild(c));
    CHECK(b.attachChild(c)); // moves it
    CHECK(a.children().empty());
    CHECK(c.parent() == b);
    CHECK(b.attachChild(a));
    CHECK_FALSE(c.attachChild(b)); // b is above c
    CHECK_FALSE(a.attachChild(a));
    CHECK(b.detachChild(c) == c);
    CHECK_FALSE(c.parent());
    CHECK_FALSE(b.detachChild(c)); // not its child any more
    CHECK(roots(s).size() == 2);   // b (with a under it) and c
}

TEST_CASE("scene node: the parent owns its children; destroying it destroys the subtree") {
    Scene s;
    Entity root = make(s, "root"), mid = make(s, "mid"), leaf = make(s, "leaf"), other = make(s, "other");
    root.attachChild(mid);
    mid.attachChild(leaf);
    root.attachChild(other);
    mid.destroy();
    CHECK_FALSE(mid.valid());
    CHECK_FALSE(leaf.valid());
    CHECK(root.valid());
    CHECK(root.children() == std::vector<EntityId>{other.id()});
    // During each() the destroy waits for the loop's end, then takes the children too.
    s.registry.each<Name>([&](EntityId e, Name& n) {
        if (n.kind == "root") s.registry.destroy(e);
    });
    CHECK_FALSE(root.valid());
    CHECK_FALSE(other.valid());
}

TEST_CASE("scene node: a command reaches every node of a subtree whose category matches; the graph prints") {
    Scene s;
    Entity root = make(s, "root"), a = make(s, "a"), b = make(s, "b");
    root.attachChild(a);
    a.attachChild(b);
    a.setCategory(1u << 1);
    b.setCategory((1u << 1) | (1u << 2));
    int hits = 0;
    onCommand(s, root.id(), {[&](Entity e, float dt) { hits += 1, e.transform().position.y += dt; }, 1u << 1}, 0.5f);
    CHECK(hits == 2);
    CHECK(b.transform().position.y == doctest::Approx(0.5f));
    hits = 0;
    onCommand(s, {[&](Entity, float) { ++hits; }, 1u << 2}, 0.0f);
    CHECK(hits == 1);
    const std::string g = printSceneGraph(s);
    CHECK(g.find("root") != std::string::npos);
    CHECK(g.find("\n  ") != std::string::npos);   // a, indented under root
    CHECK(g.find("\n    ") != std::string::npos); // b, under a
}

TEST_CASE("scene node: world poses decompose back into yaw, pitch, roll and scale; drawing composes parents") {
    Transform t{{1, 2, 3}, 30.0f, {2, 2, 2}, -20.0f, 10.0f};
    const Transform back = poseFromMatrix(modelMatrix(t));
    CHECK(near(back.position, t.position));
    CHECK(back.yawDeg == doctest::Approx(30.0f));
    CHECK(back.pitchDeg == doctest::Approx(-20.0f));
    CHECK(back.rollDeg == doctest::Approx(10.0f));
    CHECK(back.scale.x == doctest::Approx(2.0f));
    Scene s;
    Entity pivot = make(s, "pivot", {0, 0, 0}, 90.0f);
    Entity cam = make(s, "camera", {0, 0, 5}, 0.0f); // 5 m behind the pivot
    cam.transform().pitchDeg = -30.0f;
    pivot.attachChild(cam);
    const Transform w = worldPose(s.registry, cam.id());
    CHECK(near(w.position, {5, 0, 0})); // the pivot turned left: behind it is now +x
    CHECK(w.yawDeg == doctest::Approx(90.0f));
    CHECK(w.pitchDeg == doctest::Approx(-30.0f));
    const Transform shown = shownTransform(s.registry, cam.id(), cam.transform()); // no PrevPose: the world pose
    CHECK(near(shown.position, w.position));
}
