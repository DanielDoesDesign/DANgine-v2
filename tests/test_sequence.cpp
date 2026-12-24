#include <dangine/sequence.h>

#include <doctest/doctest.h>

using namespace dangine;

TEST_CASE("sequence: steps run in order, actions in a step together, skip reaches the end state") {
    float a = 0.0f, b = 0.0f;
    int calls = 0;
    Sequence s;
    s.then(tweenAction(1.0f, Ease::Linear, [&](float k) { a = k; }, "a"))
        .with(tweenAction(0.5f, Ease::Linear, [&](float k) { b = k; }, "b"))
        .then(callAction([&] { ++calls; }))
        .wait(1.0f)
        .then(tweenAction(2.0f, Ease::Linear, [&](float k) { b = 2.0f + k; }));
    s.update(0.25f);
    CHECK(a == doctest::Approx(0.25f));
    CHECK(b == doctest::Approx(0.5f));
    CHECK(s.step() == 0);
    s.update(0.5f); // b done, a at 0.75
    CHECK(s.running().size() == 1);
    s.update(0.25f); // a done: the call runs in the same update, then the wait starts
    CHECK(a == doctest::Approx(1.0f));
    CHECK(calls == 1);
    CHECK(s.step() == 2);
    s.skip();
    CHECK(s.finished());
    CHECK(b == doctest::Approx(3.0f));
    CHECK(calls == 1);
}
