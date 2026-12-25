#include <dangine/speech_bubble.h>

#include <doctest/doctest.h>

#include <cmath>

using namespace dangine;

namespace {
dangine::Camera lookingNorth() { // at the origin, eye level 0, looking down -Z
    dangine::Camera c;
    c.position = {0.0f, 0.0f, 0.0f};
    return c;
}
const glm::vec4 kRect{0.0f, 0.0f, 320.0f, 200.0f};
const glm::vec2 kCanvas{320.0f, 200.0f};
} // namespace

TEST_CASE("projectToCanvas: a point straight ahead lands in the centre") {
    glm::vec2 p;
    float depth = 0.0f;
    CHECK(projectToCanvas(lookingNorth(), kRect, {0.0f, 0.0f, -5.0f}, p, &depth));
    CHECK(p.x == doctest::Approx(160.0f));
    CHECK(p.y == doctest::Approx(100.0f));
    CHECK(depth == doctest::Approx(5.0f));
}

TEST_CASE("projectToCanvas: right is +x, up is -y (canvas origin top-left)") {
    glm::vec2 p;
    REQUIRE(projectToCanvas(lookingNorth(), kRect, {1.0f, 1.0f, -5.0f}, p));
    CHECK(p.x > 160.0f);
    CHECK(p.y < 100.0f);
    // At the edge of the vertical field of view the point reaches the canvas's top edge.
    const dangine::Camera c = lookingNorth();
    const float h = 5.0f * std::tan(c.fovY * 0.5f);
    REQUIRE(projectToCanvas(c, kRect, {0.0f, h, -5.0f}, p));
    CHECK(p.y == doctest::Approx(0.0f).epsilon(0.001));
}

TEST_CASE("projectToCanvas: a sub-rectangle offsets the result") {
    glm::vec2 p;
    REQUIRE(projectToCanvas(lookingNorth(), {100.0f, 50.0f, 160.0f, 100.0f}, {0.0f, 0.0f, -3.0f}, p));
    CHECK(p.x == doctest::Approx(180.0f));
    CHECK(p.y == doctest::Approx(100.0f));
}

TEST_CASE("projectToCanvas: behind the camera returns false and points off the canvas that way") {
    glm::vec2 p;
    CHECK_FALSE(projectToCanvas(lookingNorth(), kRect, {2.0f, 0.0f, 5.0f}, p));
    CHECK(p.x > 320.0f); // behind and to the right: off the right edge
    CHECK_FALSE(projectToCanvas(lookingNorth(), kRect, {-2.0f, 0.0f, 5.0f}, p));
    CHECK(p.x < 0.0f);
}

TEST_CASE("wrapText: breaks at spaces within the width") {
    const auto lines = wrapText("the quick brown fox jumps over the lazy dog", 60.0f);
    REQUIRE(lines.size() > 1);
    std::string joined;
    for (const auto& l : lines) {
        CHECK(textWidth(l) <= 60.0f);
        CHECK(l.front() != ' ');
        CHECK(l.back() != ' ');
        joined += (joined.empty() ? "" : " ") + l;
    }
    CHECK(joined == "the quick brown fox jumps over the lazy dog");
}

TEST_CASE("wrapText: newlines force breaks; long words split; short text stays whole") {
    CHECK(wrapText("Hello.", 200.0f) == std::vector<std::string>{"Hello."});
    CHECK(wrapText("one\ntwo", 200.0f) == std::vector<std::string>{"one", "two"});
    CHECK(wrapText("", 200.0f).empty());
    const auto split = wrapText("Aaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", 40.0f);
    CHECK(split.size() > 1);
    for (const auto& l : split) CHECK(textWidth(l) <= 40.0f);
}

TEST_CASE("layoutSpeechBubble: centred above an on-screen anchor, tail tip on it") {
    const BubbleStyle st;
    const auto L = layoutSpeechBubble({160.0f, 120.0f}, "Hello there.", "Elder", kCanvas, st);
    CHECK(L.side == BubbleSide::Bottom);
    CHECK_FALSE(L.clamped);
    CHECK(L.tailTip == glm::vec2(160.0f, 120.0f));
    CHECK(L.boxPos.y + L.boxSize.y - 1.0f == L.tailBase.y); // the tail leaves the bottom border
    CHECK(L.tailTip.y - L.tailBase.y == st.tailLength + 1.0f); // tailLength clear pixels under the box
    CHECK(std::abs(L.boxPos.x + L.boxSize.x * 0.5f - 160.0f) <= 1.0f);
    CHECK(L.lines.size() == 1);
    CHECK(L.characters() == std::string("Hello there.").size());
    CHECK(L.boxSize.x >= textWidth("Hello there."));
}

TEST_CASE("layoutSpeechBubble: whole pixels, and long text wraps to the canvas") {
    const auto L = layoutSpeechBubble({100.3f, 150.7f}, std::string(400, 'a').replace(10, 1, " "), "", kCanvas);
    CHECK(L.boxPos.x == std::floor(L.boxPos.x));
    CHECK(L.boxPos.y == std::floor(L.boxPos.y));
    CHECK(L.boxSize.x <= kCanvas.x * BubbleStyle{}.maxWidthFraction + 12.0f);
    CHECK(L.lines.size() > 3);
}

TEST_CASE("layoutSpeechBubble: clamped to the canvas, off-screen anchors get a tail toward them") {
    const BubbleStyle st;
    SUBCASE("near the left edge: box pushed in, tail still reaches the anchor") {
        const auto L = layoutSpeechBubble({3.0f, 120.0f}, "A rather long line of speech", "", kCanvas, st);
        CHECK(L.clamped);
        CHECK(L.boxPos.x == st.margin);
        CHECK(L.side == BubbleSide::Bottom);
        CHECK(L.tailTip == glm::vec2(3.0f, 120.0f));
    }
    SUBCASE("off the right edge: on the edge, tail on the right pointing out") {
        const auto L = layoutSpeechBubble({500.0f, 100.0f}, "Over here!", "", kCanvas, st);
        CHECK(L.side == BubbleSide::Right);
        CHECK(L.boxPos.x + L.boxSize.x + st.tailLength + st.margin <= kCanvas.x);
        CHECK(L.tailTip.x > L.tailBase.x);
        CHECK(L.tailTip.x <= kCanvas.x);
    }
    SUBCASE("below the canvas: tail at the bottom pointing down, still on the canvas") {
        const auto L = layoutSpeechBubble({160.0f, 900.0f}, "Down here.", "", kCanvas, st);
        CHECK(L.side == BubbleSide::Bottom);
        CHECK(L.tailTip.y > L.tailBase.y);
        CHECK(L.tailTip.y <= kCanvas.y);
    }
    SUBCASE("anchor near the top: no room above, so the box hangs below with the tail up") {
        const auto L = layoutSpeechBubble({160.0f, 10.0f}, "Up high.", "", kCanvas, st);
        CHECK(L.side == BubbleSide::Top);
        CHECK(L.boxPos.y > 10.0f);
        CHECK(L.tailTip == glm::vec2(160.0f, 10.0f));
    }
}

TEST_CASE("layoutSpeechBubble: raise lifts the box, a plain box sits on its anchor") {
    const auto a = layoutSpeechBubble({160.0f, 150.0f}, "Hi.", "", kCanvas);
    const auto b = layoutSpeechBubble({160.0f, 150.0f}, "Hi.", "", kCanvas, {}, 20.0f);
    CHECK(b.boxPos.y == a.boxPos.y - 20.0f);
    CHECK(b.tailTip.y == b.tailBase.y + BubbleStyle{}.tailLength + 1.0f); // raised: a short stub, not a stalk
    CHECK(b.tailTip.x == a.tailTip.x);
    BubbleStyle plain;
    plain.tail = false;
    const auto c = layoutSpeechBubble({160.0f, 150.0f}, "Hi.", "", kCanvas, plain);
    CHECK(c.side == BubbleSide::None);
    CHECK(c.boxPos.y + c.boxSize.y == 150.0f);
}
