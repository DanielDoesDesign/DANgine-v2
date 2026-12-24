#include <dangine/anim.h>

#include <doctest/doctest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <string>
#include <vector>

using namespace dangine;

TEST_CASE("anim: easing curves") {
    const Ease all[] = {Ease::Linear, Ease::Smooth, Ease::CatmullRom, Ease::InQuad, Ease::OutQuad, Ease::InOutQuad,
                        Ease::InCubic, Ease::OutCubic, Ease::InOutCubic, Ease::InBack, Ease::OutBack};
    for (Ease e : all) {
        CHECK(ease(e, 0.0f) == doctest::Approx(0.0f));
        CHECK(ease(e, 1.0f) == doctest::Approx(1.0f));
        Ease back;
        REQUIRE(easeFromName(easeName(e), back));
        CHECK(back == e);
    }
    CHECK(ease(Ease::Step, 0.99f) == 0.0f);
    CHECK(ease(Ease::InQuad, 0.5f) == doctest::Approx(0.25f));
    CHECK(ease(Ease::OutQuad, 0.5f) == doctest::Approx(0.75f));
    CHECK(ease(Ease::InOutCubic, 0.5f) == doctest::Approx(0.5f));
    CHECK(ease(Ease::InBack, 0.2f) < 0.0f);  // anticipation
    CHECK(ease(Ease::OutBack, 0.8f) > 1.0f); // overshoot
    Ease e;
    CHECK(easeFromName("bezier", e));
    CHECK(e == Ease::Smooth);
    CHECK_FALSE(easeFromName("wobble", e));
}

TEST_CASE("anim: tracks (linear, step, catmull-rom, per-angle rotation)") {
    FloatTrack t;
    CHECK(t.sample(1.0f, 7.0f) == 7.0f);
    t.keys = {{0.0f, 0.0f}, {1.0f, 360.0f}};
    CHECK(t.sample(-1.0f) == 0.0f);
    CHECK(t.sample(0.5f) == doctest::Approx(180.0f)); // a 0 -> 360 key spins, not a quaternion no-op
    CHECK(t.sample(2.0f) == 360.0f);
    t.keys[0].ease = Ease::Step;
    CHECK(t.sample(0.99f) == 0.0f);

    // Catmull-Rom passes through the keys and uses the neighbours for the tangents.
    FloatTrack c;
    c.keys = {{0.0f, 0.0f, Ease::CatmullRom}, {1.0f, 1.0f, Ease::CatmullRom}, {2.0f, 0.0f, Ease::CatmullRom}};
    CHECK(c.sample(1.0f) == doctest::Approx(1.0f));
    CHECK(c.sample(0.5f) > 0.5f); // bulges toward the peak (linear would be 0.5)
    CHECK(c.sample(1.5f) == doctest::Approx(c.sample(0.5f)));

    // Two keys at the same time: a jump (Blockbench's split keyframe).
    Vec3Track v;
    v.keys = {{0.0f, glm::vec3(0)}, {1.0f, glm::vec3(1)}, {1.0f, glm::vec3(5)}, {2.0f, glm::vec3(5)}};
    CHECK(v.sample(0.5f).x == doctest::Approx(0.5f));
    CHECK(v.sample(1.0f).x == doctest::Approx(5.0f));
    CHECK(v.duration() == 2.0f);
}

TEST_CASE("anim: eulerRotation is Blockbench's (three.js 'ZYX': X turns first)") {
    // Single axes: right-handed.
    CHECK(glm::length(eulerRotation({0, 90, 0}) * glm::vec3(0, 0, 1) - glm::vec3(1, 0, 0)) < 1e-5f);
    CHECK(glm::length(eulerRotation({-90, 0, 0}) * glm::vec3(0, 1, 0) - glm::vec3(0, 0, -1)) < 1e-5f); // blade up -> forward
    // Order: Rz * Ry * Rx.
    const glm::vec3 deg(30, 50, 70);
    const glm::mat4 expect = glm::rotate(glm::mat4(1), glm::radians(deg.z), {0, 0, 1}) *
                             glm::rotate(glm::mat4(1), glm::radians(deg.y), {0, 1, 0}) *
                             glm::rotate(glm::mat4(1), glm::radians(deg.x), {1, 0, 0});
    const glm::vec3 p(0.3f, -0.4f, 0.8f);
    CHECK(glm::length(eulerRotation(deg) * p - glm::vec3(expect * glm::vec4(p, 1))) < 1e-5f);
}

TEST_CASE("anim: clips, mix, library") {
    Clip c{"nod", 0.6f};
    c.channel("head").rotation.keys = {{0.0f, {0, 0, 0}}, {0.3f, {20, 0, 0}}, {0.6f, {0, 0, 0}}};
    CHECK(&c.channel("head") == &c.channels[0]);
    CHECK(c.sample("head", 0.3f).rotation.x == doctest::Approx(20.0f));
    CHECK(c.sample("tail", 0.3f).scale == glm::vec3(1.0f));
    const BoneTRS m = mix(BoneTRS{}, c.sample("head", 0.3f), 0.5f);
    CHECK(m.rotation.x == doctest::Approx(10.0f));

    ClipLibrary lib;
    lib.add(c);
    c.duration = 2.0f;
    lib.add(c);
    REQUIRE(lib.clips.size() == 1);
    CHECK(lib.find("nod")->duration == 2.0f);
    CHECK(lib.find("shake") == nullptr);
}

TEST_CASE("anim: player loops, fires events in order across wraps, once / hold / speed") {
    Clip c{"walk", 1.0f, Loop::Loop};
    c.channel("leg").position.keys = {{0.0f, glm::vec3(0)}, {1.0f, glm::vec3(1)}};
    c.events = {{0.0f, "start", ""}, {0.5f, "step", "left"}, {1.0f, "end", ""}};
    ClipPlayer p;
    CHECK(p.sample("leg").position == glm::vec3(0));
    p.play(&c);
    std::vector<std::string> fired;
    const auto record = [&](const ClipEvent& e) { fired.push_back(e.name); };
    p.update(0.25f, record);
    CHECK(fired == std::vector<std::string>{"start"});
    CHECK(p.sample("leg").position.x == doctest::Approx(0.25f));
    fired.clear();
    p.update(1.0f, record); // 0.25 -> 1.25: step, end, (wrap) start
    CHECK(fired == std::vector<std::string>{"step", "end", "start"});
    CHECK(p.time() == doctest::Approx(0.25f));
    fired.clear();
    p.update(2.0f, record); // two whole laps
    CHECK(fired.size() == 6);
    CHECK(p.playing());

    c.loop = Loop::Once;
    p.play(&c, 2.0f); // double speed
    fired.clear();
    p.update(0.6f, record);
    CHECK(p.finished());
    CHECK_FALSE(p.playing());
    CHECK(p.progress() == 1.0f);
    CHECK(fired == std::vector<std::string>{"start", "step", "end"});
    CHECK(p.sample("leg").position == glm::vec3(0)); // ended: back to rest

    c.loop = Loop::Hold;
    p.play(&c, 1.0f, 0.9f);
    p.update(5.0f);
    CHECK_FALSE(p.finished());
    CHECK(p.time() == 1.0f);
    CHECK(p.sample("leg").position.x == doctest::Approx(1.0f));
}

TEST_CASE("anim: tween") {
    CHECK(tween(2.0f, 4.0f, 0.5f, Ease::Linear) == doctest::Approx(3.0f));
    CHECK(tween(glm::vec3(0), glm::vec3(2), 1.0f, Ease::OutBack).x == doctest::Approx(2.0f));
}
