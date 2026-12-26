#include <dangine/debug_draw.h>

#include <doctest/doctest.h>

#include <glm/geometric.hpp>

using namespace dangine;

TEST_CASE("debug draw: shapes become line segments, text becomes labels") {
    debug::clear();
    debug::box({0, 0, 0}, {1, 2, 3});
    CHECK(debug::segments().size() == 12);
    debug::clear();

    debug::arrow({0, 0, 0}, {0, 0, -2}, {1, 0, 0, 1});
    REQUIRE(debug::segments().size() == 5); // the shaft and a four-line head
    for (std::size_t i = 1; i < 5; ++i) {
        const debug::Segment& s = debug::segments()[i];
        CHECK(s.a == glm::vec3(0, 0, -2));                     // every head line starts at the tip
        CHECK(glm::length(s.b - s.a) < 0.3f);                  // short
        CHECK(s.color == glm::vec4(1, 0, 0, 1));
    }
    debug::arrow({1, 1, 1}, {1, 1, 1}); // zero length: the shaft only, no head
    CHECK(debug::segments().size() == 6);
    debug::clear();

    debug::cross({0, 0, 0});
    debug::circle({0, 0, 0}, 2.0f);
    CHECK(debug::segments().size() == 3 + 24);
    for (std::size_t i = 3; i < debug::segments().size(); ++i) CHECK(glm::length(debug::segments()[i].a) == doctest::Approx(2.0f));

    debug::text({0, 1, 0}, "hello");
    REQUIRE(debug::labels().size() == 1);
    CHECK(debug::labels()[0].text == "hello");
    debug::clear();
    CHECK(debug::segments().empty());
    CHECK(debug::labels().empty());
}
