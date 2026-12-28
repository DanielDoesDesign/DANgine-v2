// Input commands (input_commands.h) and the controller's keys (input.h).
#include <doctest/doctest.h>

#include <dangine/input.h>
#include <dangine/input_commands.h>

using namespace dangine;

TEST_CASE("input: controller keys have names both ways") {
    for (Key k : {Key::PadSouth, Key::PadRight, Key::PadLeftStickUp, Key::PadRightTrigger}) {
        CHECK(isPadKey(k));
        const std::optional<Key> back = keyFromName(keyName(k));
        REQUIRE(back);
        CHECK(*back == k);
    }
    CHECK(keyName(Key::PadSouth) == "Pad South");
    CHECK(keyName(Key::PadLeftTrigger) == "Pad LT");
    CHECK_FALSE(isPadKey(Key::MouseX2));
    CHECK_FALSE(isPadKey(Key::W));
}

TEST_CASE("input commands: a press holds and presses for its tick, a release lets go") {
    ActionState s;
    s.beginTick();
    s.execute({0, 3, InputCommand::Phase::Press, 1});
    CHECK(s.held(3));
    CHECK(s.hit(3));
    CHECK_FALSE(s.held(4));
    s.beginTick(); // the next tick: still held, no new press
    CHECK(s.held(3));
    CHECK_FALSE(s.hit(3));
    s.execute({0, 3, InputCommand::Phase::Release, 2});
    CHECK_FALSE(s.held(3));
    s.execute({0, kMaxActions, InputCommand::Phase::Press, 2}); // out of range: ignored
    CHECK_FALSE(s.held(kMaxActions));
}

TEST_CASE("input commands: queued commands reach their player's actions at runCommands") {
    queueCommand({1, 5, InputCommand::Phase::Press, 10});
    CHECK_FALSE(playerActions(1).held(5)); // not before the run
    runCommands();
    CHECK(playerActions(1).held(5));
    CHECK(playerActions(1).hit(5));
    CHECK_FALSE(playerActions(0).held(5)); // another player's
    REQUIRE(lastCommands().size() == 1);
    CHECK(lastCommands()[0].tick == 10);
    queueCommand({1, 5, InputCommand::Phase::Release, 11});
    runCommands();
    CHECK_FALSE(playerActions(1).held(5));
}
