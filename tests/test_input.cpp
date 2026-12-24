#include "core/input_impl.h"

#include <doctest/doctest.h>

using namespace dangine;

TEST_CASE("input: injected pointer clicks, holds, drags and expires") {
    InputImpl in; // no window: only the injected state is exercised
    in.setPointer({5.0f, 5.0f});
    // A press injected after endEvents (as the MCP pump does) reaches the next update.
    in.beginFrame();
    in.endEvents(false);
    in.injectPointer(glm::vec2(10.0f, 20.0f), 1u, 2.0f, 3);
    in.setPointer({7.0f, 7.0f}); // the real cursor does not override an injected one
    CHECK(in.pointer() == glm::vec2(10.0f, 20.0f));
    CHECK(in.pointerClicked());
    CHECK(in.pointerDown(0));
    CHECK(in.mouseWheel() == 2.0f);
    in.afterUpdate();

    // A paused frame (no update) keeps the state; the click was consumed by the update.
    in.beginFrame();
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
