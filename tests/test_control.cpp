#include "devtools/control.h"

#include <doctest/doctest.h>

using namespace dangine;
using control::Change;

TEST_CASE("control: mutating call acquires once, refreshes activity") {
    ControlState c;
    CHECK(control::acquire(c, 1.0, "set r_width") == Change::Acquired);
    CHECK(c.controlled);
    CHECK(c.reason == "set r_width");
    CHECK(control::acquire(c, 2.0, "other") == Change::None);
    CHECK(c.reason == "set r_width"); // original reason kept
    CHECK(c.lastActivity == 2.0);
}

TEST_CASE("control: observing does not acquire but keeps control alive") {
    ControlState c;
    control::observe(c, 1.0);
    CHECK_FALSE(c.controlled);
    control::acquire(c, 2.0, "x");
    control::observe(c, 10.0);
    CHECK(control::update(c, 35.0, 30.0) == Change::None); // 25s since last activity
    CHECK(control::update(c, 41.0, 30.0) == Change::Released);
    CHECK_FALSE(c.controlled);
    CHECK(c.releasedAt == 41.0);
}

TEST_CASE("control: release and timeout edge cases") {
    ControlState c;
    CHECK(control::release(c, 1.0, "noop") == Change::None);
    control::acquire(c, 1.0, "x");
    CHECK(control::update(c, 1000.0, 0.0) == Change::None); // timeout disabled
    CHECK(control::release(c, 5.0, "F2") == Change::Released);
    CHECK(c.releaseReason == "F2");
}

TEST_CASE("control: tool classification") {
    CHECK(control::isMutatingTool("cvar_set"));
    CHECK(control::isMutatingTool("console_exec"));
    CHECK(control::isMutatingTool("engine_step"));
    CHECK_FALSE(control::isMutatingTool("engine_status"));
    CHECK_FALSE(control::isMutatingTool("capture_frame"));
    CHECK_FALSE(control::isMutatingTool("control_release"));
}
