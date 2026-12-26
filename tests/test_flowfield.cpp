// dangine_flowfield (engine/modules/flowfield, docs/engine/flowfield.md): the cost map's steps, the
// search around walls, climb and drop limits, modifier fields, the smoothed heading, and FlowFields
// building on a job system.
#include <dangine/components.h>
#include <dangine/flowfield/flow_demo.h>
#include <dangine/flowfield/flow_fields.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace dangine;
using namespace dangine::flowfield;

namespace {

// The tiles a mover steps through from `from` to a target (following next), including both ends.
std::vector<glm::ivec2> route(const Field& f, glm::ivec2 from) {
    std::vector<glm::ivec2> out{from};
    int i = from.y * f.width + from.x;
    for (int guard = 0; guard < f.width * f.height && f.next[static_cast<size_t>(i)] >= 0; ++guard) {
        i = f.next[static_cast<size_t>(i)];
        out.push_back({i % f.width, i / f.width});
    }
    return out;
}

bool visits(const std::vector<glm::ivec2>& r, glm::ivec2 t) { return std::find(r.begin(), r.end(), t) != r.end(); }

Field build(const HeightGrid& g, glm::ivec2 target, const FieldSettings& s = {}, std::vector<ModField> mods = {}) {
    const CostMap m = CostMap::build(g);
    const glm::ivec2 t[] = {target};
    return computeField(m, t, s, mods);
}

float effortAt(const Field& f, glm::ivec2 t) { return f.effort[static_cast<size_t>(t.y * f.width + t.x)]; }

} // namespace

TEST_CASE("flowfield: the cost map's steps are the height change at the shared edge; ramps meet flush") {
    HeightGrid g(4, 3);
    g.fillRect(2, 0, 3, 2, 1.0f);       // a 1 m shelf east of x = 2
    g.setRamp(1, 2, 0.0f, 1.0f, kEast); // a ramp up to it on the bottom row
    g.setBlocked(0, 0);
    const CostMap m = CostMap::build(g);
    CHECK(m.step[static_cast<size_t>(m.index(1, 1) * kDirCount + kEast)] == doctest::Approx(1.0f));  // a cliff up
    CHECK(m.step[static_cast<size_t>(m.index(2, 1) * kDirCount + kWest)] == doctest::Approx(-1.0f)); // and down
    CHECK(m.step[static_cast<size_t>(m.index(1, 2) * kDirCount + kEast)] == doctest::Approx(0.0f));  // the ramp's top edge
    CHECK(m.step[static_cast<size_t>(m.index(0, 2) * kDirCount + kEast)] == doctest::Approx(0.0f));  // its foot
    CHECK_FALSE(m.linked(m.index(1, 0), kWest)); // into a wall
    CHECK_FALSE(m.linked(m.index(0, 0), kEast)); // out of one
    CHECK_FALSE(m.linked(m.index(3, 1), kEast)); // off the map
    CHECK(m.heightAt(1.75f, 2.5f) == doctest::Approx(0.75f));
    CHECK(m.length[static_cast<size_t>(m.index(0, 1) * kDirCount + kNorthEast)] == doctest::Approx(std::sqrt(2.0f)));
}

TEST_CASE("flowfield: the path goes around a wall, through its gap, never cutting a corner") {
    HeightGrid g(10, 10);
    g.blockRect(5, 0, 5, 7); // a wall with a gap at z = 8, 9
    const Field f = build(g, {8, 1});
    REQUIRE(f.complete);
    const std::vector<glm::ivec2> r = route(f, {2, 1});
    CHECK(r.back() == glm::ivec2(8, 1));
    CHECK((visits(r, {5, 8}) || visits(r, {5, 9}))); // through the gap
    for (size_t k = 0; k < r.size(); ++k) {
        CHECK(g.top(r[k].x, r[k].y).passable);
        if (k == 0) continue;
        const glm::ivec2 d = r[k] - r[k - 1];
        if (d.x != 0 && d.y != 0) { // a diagonal: both tiles beside it are open
            CHECK(g.top(r[k - 1].x + d.x, r[k - 1].y).passable);
            CHECK(g.top(r[k - 1].x, r[k - 1].y + d.y).passable);
        }
    }
    CHECK(effortAt(f, {2, 1}) > 12.0f); // far longer than the 6 m straight line
    CHECK(effortAt(f, {5, 3}) == kUnreached); // the wall itself
    CHECK(f.vectorAt(8.5f, 1.5f) == glm::vec3(0.0f)); // at the target
    CHECK(glm::length(f.vectorAt(2.5f, 1.5f)) == doctest::Approx(1.0f));
}

TEST_CASE("flowfield: a climb above the limit is blocked; within it, or with a higher limit, it is taken") {
    HeightGrid g(8, 3);
    g.fillRect(4, 0, 7, 2, 0.5f); // a 0.5 m step at x = 4, across the whole strip
    FieldSettings s;              // climb 0.25 m
    Field f = build(g, {6, 1}, s);
    CHECK(effortAt(f, {1, 1}) == kUnreached); // the low side cannot get up
    CHECK(effortAt(f, {5, 1}) < kUnreached);

    s.climbLimit = 0.6f;
    f = build(g, {6, 1}, s);
    CHECK(effortAt(f, {1, 1}) < kUnreached);
    CHECK(effortAt(f, {1, 1}) > 5.0f + 0.5f * s.climbCost - 0.01f); // the climb is paid for

    HeightGrid low(8, 3);
    low.fillRect(4, 0, 7, 2, 0.2f); // a small step: within the default limit
    f = build(low, {6, 1});
    CHECK(effortAt(f, {1, 1}) < kUnreached);
}

TEST_CASE("flowfield: a drop is allowed one way only, and a drop limit closes it too") {
    HeightGrid g(8, 3);
    g.fillRect(4, 0, 7, 2, 2.0f); // a 2 m cliff
    Field down = build(g, {1, 1}); // target below
    CHECK(effortAt(down, {6, 1}) < kUnreached); // jumps down
    Field up = build(g, {6, 1});   // target above
    CHECK(effortAt(up, {1, 1}) == kUnreached);  // never climbs back

    FieldSettings careful;
    careful.dropLimit = 1.0f;
    down = build(g, {1, 1}, careful);
    CHECK(effortAt(down, {6, 1}) == kUnreached);
}

TEST_CASE("flowfield: a diagonal past a cliff corner is closed: the route goes round orthogonally") {
    HeightGrid g(5, 5);
    g.setFlat(2, 2, 1.0f); // one raised block; dropping off it is fine, cutting past its corner is not
    const CostMap m = CostMap::build(g);
    const FieldSettings s;
    CHECK(moveCost(m, m.index(1, 2), kNorthEast, s) == kUnreached); // (2, 1) is flat, but the way brushes the block
    CHECK(moveCost(m, m.index(1, 2), kNorth, s) < kUnreached);
    CHECK(moveCost(m, m.index(1, 2), kNorthWest, s) < kUnreached);
    CHECK(moveCost(m, m.index(2, 2), kNorthWest, s) < kUnreached); // off the block diagonally: a drop
}

TEST_CASE("flowfield: a modifier field changes the route; weight 0 ignores it; a blocking one closes tiles") {
    HeightGrid g(9, 9);
    const glm::ivec2 start{0, 4}, target{8, 4};
    const Field plain = build(g, target);
    CHECK(visits(route(plain, start), {4, 4})); // straight along z = 4

    ModField danger("danger", 9, 9);
    for (int z = 2; z <= 6; ++z)
        for (int x = 3; x <= 5; ++x) danger.set(x, z, 10.0f);
    const Field avoid = build(g, target, {}, {danger});
    const std::vector<glm::ivec2> r = route(avoid, start);
    CHECK(r.back() == target);
    for (const glm::ivec2& t : r) CHECK_FALSE((t.x >= 3 && t.x <= 5 && t.y >= 2 && t.y <= 6));
    CHECK(effortAt(avoid, start) > effortAt(plain, start));

    FieldSettings ignore;
    ignore.weights = {{"danger", 0.0f}};
    CHECK(visits(route(build(g, target, ignore, {danger}), start), {4, 4}));

    FieldSettings light;
    light.weights = {{"danger", 0.01f}}; // weighted down: crossing is cheaper than going round
    CHECK(visits(route(build(g, target, light, {danger}), start), {4, 4}));

    ModField wall("footprint", 9, 9, true);
    for (int z = 0; z <= 7; ++z) wall.set(4, z, 1.0f);
    const std::vector<glm::ivec2> around = route(build(g, target, {}, {wall}), start);
    CHECK(around.back() == target);
    CHECK(visits(around, {4, 8}));
}

TEST_CASE("flowfield: the smoothed heading is continuous across tile edges; the tile heading is not") {
    HeightGrid g(20, 20);
    const Field f = build(g, {10, 15});
    float worstSmooth = 1.0f, worstTile = 1.0f; // smallest dot between neighbouring samples
    glm::vec3 prevS = f.smoothAt(2.0f, 4.3f), prevT = f.vectorAt(2.0f, 4.3f);
    for (int k = 1; k <= 1000; ++k) {
        const float t = static_cast<float>(k) / 1000.0f;
        const float x = 2.0f + 16.0f * t, z = 4.3f + 2.0f * t; // across many tile edges, passing north of the target: south-east, south, south-west
        const glm::vec3 s = f.smoothAt(x, z), v = f.vectorAt(x, z);
        CHECK(glm::length(s) == doctest::Approx(1.0f));
        worstSmooth = std::min(worstSmooth, glm::dot(s, prevS));
        worstTile = std::min(worstTile, glm::dot(v, prevT));
        prevS = s;
        prevT = v;
    }
    CHECK(worstSmooth > std::cos(glm::radians(2.0f))); // never turns more than 2 degrees per 1.6 cm
    CHECK(worstTile < std::cos(glm::radians(30.0f)));  // the raw field snaps by 45 degrees
}

TEST_CASE("flowfield: FlowFields builds the map and fields on the job system and commits on pump") {
    JobSystem js;
    js.start(2);
    FlowFields flow(js);
    flow.setTerrain(demoTerrain(24));
    flow.setTarget("demo", demoGoal(24));
    CHECK(flow.field("demo") == nullptr); // nothing lands before a commit pump
    CHECK(flow.smoothAt("demo", demoStart(24)) == glm::vec3(0.0f));
    flow.flush();
    CHECK_FALSE(flow.building());
    REQUIRE(flow.map() != nullptr);
    CHECK(flow.map()->width == 24);
    const Field* f = flow.field("demo");
    REQUIRE(f != nullptr);
    CHECK(f->reachable(demoStart(24).x, demoStart(24).z));
    CHECK(glm::length(flow.smoothAt("demo", demoStart(24))) == doctest::Approx(1.0f));
    CHECK(flow.stats().builds == 1);
    CHECK(flow.stats().mapBuilds == 1);

    // A modifier field and a rebuild: the old field answers until the new one lands.
    const float before = f->effortAt(demoStart(24).x, demoStart(24).z);
    ModField& danger = flow.modField("danger");
    CHECK(danger.width == 24);
    for (int x = 1; x < 12; ++x) danger.set(x, 20, 50.0f);
    flow.rebuild();
    CHECK(flow.field("demo") == f);
    flow.flush();
    CHECK(flow.stats().builds == 2);
    CHECK(flow.field("demo")->effortAt(demoStart(24).x, demoStart(24).z) > before); // every way round crosses row 20

    // New terrain rebuilds every field; a removed field is gone.
    flow.setTerrain(HeightGrid(10, 10));
    flow.flush();
    CHECK(flow.map()->width == 10);
    CHECK(flow.field("demo")->width == 10);
    flow.remove("demo");
    CHECK(flow.field("demo") == nullptr);
}

TEST_CASE("flowfield: the demo mover walks the demo terrain to its goal without a forbidden move") {
    JobSystem js;
    js.start(1);
    FlowFields flow(js);
    Registry reg;
    FlowDemo demo(flow);
    demo.attach(reg);
    demo.start(24);
    flow.flush();
    for (int tick = 0; tick < 60 * 60 && !demo.mover().arrived; ++tick) demo.tick(1.0f / 60.0f);
    CHECK(demo.mover().arrived);
    CHECK(demo.mover().blockedTicks == 0);
    CHECK(demo.mover().badMoves == 0);
    CHECK(demo.mover().ticks > 60 * 10); // the long way round: through the gap at the south
    const Transform* t = reg.get<Transform>(demo.mover().entity);
    REQUIRE(t != nullptr);
    CHECK(glm::length(glm::vec2(t->position.x, t->position.z) - glm::vec2(demoGoal(24).x, demoGoal(24).z)) < 0.2f);
    demo.detach();
}
