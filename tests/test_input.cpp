#include "core/input_impl.h"

#include <doctest/doctest.h>

using namespace dangine;

TEST_CASE("input: injected pointer clicks, holds, drags and expires") {
    InputImpl in; // no window: only the injected state is exercised
    in.setPointer({5.0f, 5.0f});
    // A press injected after endEvents (as the MCP pump does) reaches the next update.
    in.endEvents(false);
    in.injectPointer(glm::vec2(10.0f, 20.0f), 1u, 2.0f, 3);
    in.setPointer({7.0f, 7.0f}); // the real cursor does not override an injected one
    CHECK(in.pointer() == glm::vec2(10.0f, 20.0f));
    CHECK(in.pointerClicked());
    CHECK(in.pointerDown(0));
    CHECK(in.mouseWheel() == 2.0f);
    in.afterUpdate();

    // A paused frame (no update) keeps the state; the click was consumed by the update.
    in.endEvents(false);
    CHECK_FALSE(in.pointerClicked());
    CHECK(in.mouseWheel() == 0.0f);
    // Drag: move while still held is not a new click.
    in.injectPointer(glm::vec2(30.0f, 20.0f), 1u, 0.0f, 2);
    CHECK_FALSE(in.pointerClicked());
    CHECK(in.pointerDown(0));
    CHECK(in.pointer() == glm::vec2(30.0f, 20.0f));
    in.afterUpdate();
    in.afterUpdate();
    // The buttons are let go, the pointer stays one update more: the release happens where they were held.
    CHECK_FALSE(in.pointerDown(0));
    CHECK(in.pointer() == glm::vec2(30.0f, 20.0f));
    in.afterUpdate();

    // Expired: the real cursor is back and nothing is held by injection.
    CHECK(in.pointer() == glm::vec2(7.0f, 7.0f));
    in.injectPointer(std::nullopt, 0u, 0.0f, 1);
    CHECK_FALSE(in.pointerClicked());
}

TEST_CASE("input: injected release then press is a fresh click") {
    InputImpl in;
    in.injectPointer(glm::vec2(1.0f, 1.0f), 1u, 0.0f, 10);
    in.afterUpdate();
    in.injectPointer(std::nullopt, 0u, 0.0f, 1); // release
    in.afterUpdate();
    in.injectPointer(std::nullopt, 2u, 0.0f, 1); // right only: no click
    CHECK_FALSE(in.pointerClicked());
    CHECK(in.pointerDown(1));
    in.afterUpdate();
    in.injectPointer(std::nullopt, 1u, 0.0f, 1);
    CHECK(in.pointerClicked());
}

TEST_CASE("input: presses belong to updates, not frames") {
    InputImpl in;
    // Injected for 2 updates: frames with no update (the tick not due yet) keep the press.
    in.inject({"W"}, 2, glm::vec2(4.0f, 0.0f));
    in.endEvents(false);
    in.endEvents(false); // a second frame, still no update
    CHECK(in.pressed(Key::W));
    CHECK(in.mouseDelta() == glm::vec2(4.0f, 0.0f));
    in.afterUpdate();
    // Two updates in one frame: the second still holds W but has no fresh press and no motion.
    CHECK(in.down(Key::W));
    CHECK_FALSE(in.pressed(Key::W));
    CHECK(in.mouseDelta() == glm::vec2(0.0f));
    in.afterUpdate();
    CHECK_FALSE(in.down(Key::W)); // both injected updates used up, within the same frame
}

TEST_CASE("input: a menu drawing sees each press once, whatever the frames and updates") {
    InputImpl in;
    in.inject({"Right"}, 1, glm::vec2(0.0f));
    // Two frames drawn before the update: only the first sees the press.
    in.endEvents(false);
    in.setDrawing(true);
    CHECK(in.pressed(Key::Right));
    in.setDrawing(false);
    in.endEvents(false);
    in.setDrawing(true);
    CHECK_FALSE(in.pressed(Key::Right));
    in.setDrawing(false);
    // The frame whose update uses it: the game sees it, the drawing does not again.
    in.endEvents(false);
    CHECK(in.pressed(Key::Right));
    in.afterUpdate();
    in.setDrawing(true);
    CHECK_FALSE(in.pressed(Key::Right));
    in.setDrawing(false);
    // A press an update used before any drawing saw it: that frame's drawing sees it.
    in.inject({"Left"}, 1, glm::vec2(0.0f));
    in.endEvents(false);
    in.afterUpdate();
    in.setDrawing(true);
    CHECK(in.pressed(Key::Left));
    in.setDrawing(false);
}

TEST_CASE("input: free-cursor play makes the mouse buttons keys, captured or not") {
    InputImpl in;
    in.injectPointer(glm::vec2(10.0f, 10.0f), 1u, 0.0f, 2);
    CHECK_FALSE(in.down(Key::MouseLeft)); // a menu cursor: the buttons are not keys
    in.afterUpdate();
    in.afterUpdate();
    in.setFreeCursor(true);
    CHECK(in.freeCursor());
    CHECK_FALSE(in.mouseCaptured());
    in.injectPointer(glm::vec2(12.0f, 10.0f), 1u, 0.0f, 2);
    CHECK(in.down(Key::MouseLeft));
    CHECK(in.pressed(Key::MouseLeft));
    CHECK(in.pointer() == glm::vec2(12.0f, 10.0f)); // and the cursor still points
    in.afterUpdate();
    CHECK(in.down(Key::MouseLeft));
    CHECK_FALSE(in.pressed(Key::MouseLeft));
    in.afterUpdate();
    CHECK_FALSE(in.down(Key::MouseLeft));
    in.setFreeCursor(false);
    CHECK_FALSE(in.freeCursor());
}
