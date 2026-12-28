// The dangine_particles module: bursts, the cone, gravity and the floor, lifetimes running out.
#include <dangine/components.h>
#include <dangine/particles/particles.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

#include <cmath>

using namespace dangine::particles;

TEST_CASE("particles: a burst makes its count, they move, and all are gone after the longest life") {
    ParticleSystem ps;
    ps.define({.name = "spark", .count = 25, .speedMin = 1.0f, .speedMax = 2.0f, .lifeMin = 0.2f, .lifeMax = 0.5f, .gravity = 0.0f, .drag = 0.0f});
    CHECK(ps.burst("nothing", {0, 0, 0}) == 0);
    CHECK(ps.burst("spark", {0, 1, 0}) == 25);
    CHECK(ps.count() == 25);
    CHECK(ps.spawned() == 25);
    ps.update(1.0f / 60.0f);
    for (const Particle& p : ps.live()) {
        const float moved = glm::length(p.position - glm::vec3(0, 1, 0));
        CHECK(moved >= 1.0f / 60.0f - 1e-4f);
        CHECK(moved <= 2.0f / 60.0f + 1e-4f);
    }
    int ticks = 0;
    while (ps.count() > 0 && ticks < 120) ps.update(1.0f / 60.0f), ++ticks;
    CHECK(ps.count() == 0);
    CHECK(ticks <= 30); // 0.5 s
}

TEST_CASE("particles: a narrow cone keeps its direction; gravity pulls down to the floor") {
    ParticleSystem ps;
    BurstSpec up{.name = "jet", .count = 50, .speedMin = 2.0f, .speedMax = 2.0f, .lifeMin = 5.0f, .lifeMax = 5.0f, .gravity = 0.0f,
                 .drag = 0.0f, .direction = {0, 1, 0}, .spread = 10.0f};
    ps.burst(up, {0, 0, 0});
    for (const Particle& p : ps.live()) CHECK(glm::normalize(p.velocity).y >= std::cos(glm::radians(10.0f)) - 1e-4f);
    ps.clear();
    BurstSpec fall = up;
    fall.gravity = 9.8f;
    fall.bounce = 0.0f;
    ps.burst(fall, {0, 1, 0}, 0.5f);
    for (int i = 0; i < 120; ++i) ps.update(1.0f / 60.0f);
    for (const Particle& p : ps.live()) CHECK(p.position.y >= 0.5f);
}

TEST_CASE("particles: the cap limits a burst") {
    ParticleSystem ps;
    ps.cap = 30;
    BurstSpec b{.name = "b", .count = 20};
    CHECK(ps.burst(b, {0, 0, 0}) == 20);
    CHECK(ps.burst(b, {0, 0, 0}) == 10);
    CHECK(ps.burst(b, {0, 0, 0}) == 0);
}

TEST_CASE("particles: curves and gradients hold past their ends and blend between keys") {
    Curve c;
    CHECK(c.at(0.3f) == doctest::Approx(1.0f));
    c.keys = {{0.0f, 2.0f}, {1.0f, 0.0f}};
    CHECK(c.at(0.25f) == doctest::Approx(1.5f));
    CHECK(c.at(-1.0f) == doctest::Approx(2.0f));
    Gradient g;
    g.keys = {{0.0f, {1, 0, 0, 1}}, {1.0f, {0, 0, 1, 1}}};
    CHECK(g.at(0.5f).r == doctest::Approx(0.5f));
    CHECK(g.at(2.0f).b == doctest::Approx(1.0f));
}

TEST_CASE("particles: effect JSON round-trips") {
    EffectSpec fx{.name = "test", .duration = 1.5f};
    EmitterSpec e;
    e.rate = 30.0f, e.burst = 4, e.shape = EmitShape::Disc, e.radius = 0.2f, e.orbitMin = 0.5f, e.orbitMax = 1.0f, e.trailTime = 0.5f;
    e.sizeCurve.keys = {{0.0f, 1.0f}, {1.0f, 0.2f}};
    e.colour.keys = {{0.0f, {1, 1, 0, 1}}};
    fx.emitters.push_back(e);
    EffectSpec back;
    std::string error;
    REQUIRE(effectFromJson(effectToJson(fx), back, error));
    CHECK(back.name == "test");
    CHECK(back.duration == doctest::Approx(1.5f));
    REQUIRE(back.emitters.size() == 1);
    CHECK(back.emitters[0].shape == EmitShape::Disc);
    CHECK(back.emitters[0].burst == 4);
    CHECK(back.emitters[0].orbitMax == doctest::Approx(1.0f));
    CHECK(back.emitters[0].sizeCurve.keys.size() == 2);
    CHECK(back.emitters[0].colour.keys[0].colour.g == doctest::Approx(1.0f));
    CHECK_FALSE(effectFromJson("{not json", back, error));
}

TEST_CASE("particles: an effect bursts, emits at its rate, ends after its duration and its particles live out") {
    auto fx = std::make_shared<EffectSpec>(EffectSpec{.name = "fx", .duration = 0.5f});
    EmitterSpec e;
    e.rate = 60.0f, e.burst = 10, e.lifeMin = e.lifeMax = 0.2f, e.speedMin = e.speedMax = 0.0f;
    fx->emitters.push_back(e);
    ParticleSystem ps;
    const std::uint32_t id = ps.start(fx, {0, 0, 0});
    CHECK(id != 0);
    ps.update(1.0f / 60.0f);
    CHECK(ps.count() == 11); // the burst and one from the rate
    for (int i = 0; i < 29; ++i) ps.update(1.0f / 60.0f);
    CHECK(ps.spawned() == 40); // 10 + 30 over 0.5 s
    ps.update(1.0f / 60.0f);
    CHECK_FALSE(ps.playing(id));
    for (int i = 0; i < 15; ++i) ps.update(1.0f / 60.0f);
    CHECK(ps.count() == 0);
}

TEST_CASE("particles: an attached effect follows its entity, turns with it, inherits its velocity and stops when it goes") {
    auto fx = std::make_shared<EffectSpec>(EffectSpec{.name = "fx"});
    EmitterSpec e;
    e.rate = 10.0f, e.lifeMin = e.lifeMax = 1.0f; // one a tick at 0.1 s
    e.direction = {0, 0, 1}, e.spread = 0.0f, e.speedMin = e.speedMax = 1.0f, e.inherit = 1.0f, e.trailTime = 0.2f;
    fx->emitters.push_back(e);
    dangine::Registry reg;
    const dangine::EntityId ent = reg.create();
    reg.add<dangine::Transform>(ent, {.position = {0, 0, 0}, .yawDeg = 90.0f}); // facing +x
    ParticleSystem ps;
    const std::uint32_t id = ps.attach(ent, fx);
    ps.follow(reg, 0.1f); // placed: no velocity yet
    ps.update(0.1f);
    REQUIRE(ps.count() == 1);
    CHECK(ps.live()[0].velocity.x == doctest::Approx(1.0f)); // +z turned to the heading
    CHECK(std::abs(ps.live()[0].velocity.z) < 1e-4f);
    reg.get<dangine::Transform>(ent)->position = {1, 0, 0}; // 1 m in a 0.1 s tick
    ps.follow(reg, 0.1f);
    ps.update(0.1f);
    REQUIRE(ps.count() == 2);
    const Particle& p = ps.live()[1];
    CHECK(p.velocity.x == doctest::Approx(11.0f)); // its own 1 m/s and the 10 inherited
    CHECK(p.position.x == doctest::Approx(2.1f));  // thrown from the entity at x 1, then a tick
    for (int i = 0; i < 4; ++i) ps.follow(reg, 0.1f), ps.update(0.1f);
    CHECK(ps.live()[0].trailCount > 1);
    reg.destroy(ent);
    ps.follow(reg, 0.1f);
    CHECK_FALSE(ps.playing(id));
    CHECK(ps.effectsPlaying() == 0);
}
