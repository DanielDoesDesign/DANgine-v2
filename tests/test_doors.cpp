// Doors (game/sandbox/src/doors.h): the open / close state machine, locks and holds.
#include "doors.h"

#include <doctest/doctest.h>

namespace {
void run(Door& d, float seconds) {
    for (float t = 0.0f; t < seconds; t += 0.05f) doorStep(d, 0.05f);
}
} // namespace

TEST_CASE("door opens with use and swings fully open") {
    Door d;
    CHECK(doorUse(d, {}) == DoorUse::Opening);
    doorStep(d, 0.1f);
    CHECK(d.state == Door::State::Opening);
    CHECK(d.amount > 0.0f);
    CHECK(d.amount < 1.0f);
    run(d, 2.0f);
    CHECK(d.state == Door::State::Open);
    CHECK(d.amount == doctest::Approx(1.0f));
    CHECK(doorAngle(d) == doctest::Approx(90.0f));
}

TEST_CASE("door closes again with a second use") {
    Door d;
    doorUse(d, {});
    run(d, 2.0f);
    CHECK(doorUse(d, {}) == DoorUse::Closing);
    run(d, 2.0f);
    CHECK(d.state == Door::State::Closed);
    CHECK(d.amount == doctest::Approx(0.0f));
    CHECK(doorAngle(d) == doctest::Approx(0.0f));
}

TEST_CASE("use while opening turns it round") {
    Door d;
    doorUse(d, {});
    doorStep(d, 0.2f);
    CHECK(doorUse(d, {}) == DoorUse::Closing);
    run(d, 1.0f);
    CHECK(d.state == Door::State::Closed);
}

TEST_CASE("a locked door needs its flag") {
    Door d;
    d.flag = "cleared:crypt";
    CHECK(doorUse(d, {}) == DoorUse::Locked);
    run(d, 1.0f);
    CHECK(d.state == Door::State::Closed);
    CHECK(d.amount == 0.0f);
    CHECK(doorUse(d, {"cleared:crypt"}) == DoorUse::Opening);
}

TEST_CASE("hold keeps a door shut and shuts an open one") {
    Door d;
    d.hold = true;
    CHECK(doorUse(d, {}) == DoorUse::Held);
    run(d, 1.0f);
    CHECK(d.state == Door::State::Closed);

    d.hold = false;
    doorUse(d, {});
    run(d, 2.0f);
    REQUIRE(d.state == Door::State::Open);
    d.hold = true;
    run(d, 2.0f);
    CHECK(d.state == Door::State::Closed);
    d.hold = false; // released: it can open again
    CHECK(doorUse(d, {}) == DoorUse::Opening);
}
