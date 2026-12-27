#include <dangine/debug_draw.h>
#include <dangine/draw.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>

using namespace dangine;

TEST_CASE("draw: shapes become lines") {
    draw::clear();
    draw::box({0, 0, 0}, {1, 2, 3});
    CHECK(draw::lines().size() == 12);
    draw::clear();

    draw::arrow({0, 0, 0}, {0, 0, -2}, {.colour = {1, 0, 0, 1}});
    REQUIRE(draw::lines().size() == 5); // the shaft and a four-line head
    for (std::size_t i = 1; i < 5; ++i) {
        const draw::Line& s = draw::lines()[i];
        CHECK(s.a == glm::vec3(0, 0, -2));    // every head line starts at the tip
        CHECK(glm::length(s.b - s.a) < 0.3f); // short
        CHECK(s.colour == glm::vec4(1, 0, 0, 1));
    }
    draw::arrow({1, 1, 1}, {1, 1, 1}); // zero length: the shaft only, no head
    CHECK(draw::lines().size() == 6);
    draw::clear();

    draw::cross({0, 0, 0});
    draw::circle({0, 0, 0}, 2.0f);
    CHECK(draw::lines().size() == 3 + 24);
    for (std::size_t i = 3; i < draw::lines().size(); ++i) CHECK(glm::length(draw::lines()[i].a) == doctest::Approx(2.0f));
    draw::clear();
    CHECK(draw::lines().empty());
}

TEST_CASE("draw: a grid is straight lines end to end at its height") {
    draw::clear();
    draw::grid({0, 0}, {40, 16}, 16.0f); // x at 0, 16, 32, 40 (the far edge); z at 0, 16
    REQUIRE(draw::lines().size() == 4 + 2);
    for (const draw::Line& l : draw::lines()) CHECK((l.a.y == 0.0f && l.b.y == 0.0f));
    CHECK(draw::lines()[3].a.x == doctest::Approx(40.0f));
    CHECK(draw::lines()[0].b.z == doctest::Approx(16.0f)); // across the whole map
    CHECK(draw::lines()[5].b.x == doctest::Approx(40.0f));
    draw::clear();
}

TEST_CASE("draw: dashed lines split into dashes, rects close") {
    draw::clear();
    draw::line({0, 0, 0}, {1, 0, 0}, {.dashed = true}); // 0.2 on, 0.12 off: dashes at 0, 0.32, 0.64, 0.96
    REQUIRE(draw::lines().size() == 4);
    CHECK(draw::lines().back().b.x == doctest::Approx(1.0f)); // the last dash stops at the end
    draw::clear();

    draw::rect({0, 0, 0}, {1, 2});
    REQUIRE(draw::lines().size() == 4);
    CHECK(draw::lines().back().b == draw::lines().front().a);
    draw::clear();
}

TEST_CASE("debug overlay: text becomes labels, clear drops lines and labels") {
    debug::clear();
    draw::line({0, 0, 0}, {1, 0, 0});
    debug::text({0, 1, 0}, "hello");
    REQUIRE(debug::labels().size() == 1);
    CHECK(debug::labels()[0].text == "hello");
    debug::clear();
    CHECK(draw::lines().empty());
    CHECK(debug::labels().empty());
}
