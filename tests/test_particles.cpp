// The dangine_particles module: bursts, the cone, gravity and the floor, lifetimes running out.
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
