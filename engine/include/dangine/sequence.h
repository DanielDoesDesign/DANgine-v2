#pragma once
// Sequences: the engine side of cutscenes and other scripted moments. A sequence is a list of
// steps run one after another; a step is a group of actions that start together, and the step is
// over when all of its actions are. An action is two functions: `update(dt)` returns true when it
// is done, and `finish()` jumps straight to its end state (used when the player skips).
// Game code supplies the verbs (move an actor, say a line, fly the camera); the sequence only
// keeps time. Building one in code:
//
//   dangine::Sequence s;
//   s.then(tweenAction(2.0f, Ease::InOutQuad, [&](float k) { cam.position = mix(a, b, k); }))
//    .with(callAction([&] { playClip(e, "walk"); }))
//    .wait(0.5f)
//    .then(callAction([&] { say(e, "Hello."); }));
//   ...each frame: s.update(dt); if (skipPressed) s.skip();
#include <dangine/anim.h>

#include <functional>
#include <string>
#include <vector>

namespace dangine {

struct SeqAction {
    std::function<bool(float dt)> update; // true when done; null = done at once
    std::function<void()> finish;         // jump to the end state (skip); optional
    std::string label;                    // for tools and logs ("camera", "say elder")
};

class Sequence {
public:
    Sequence& then(SeqAction action); // starts a new step with this action
    Sequence& with(SeqAction action); // adds to the last step (runs alongside)
    Sequence& wait(float seconds);    // a step that only waits

    // Runs the current step's unfinished actions; moves on when all are done (several steps
    // can finish in one call when they take no time).
    void update(float dt);
    // Finishes every remaining action, in order (the scene's end state), and ends the sequence.
    void skip();
    void clear();

    bool finished() const { return step_ >= steps_.size(); }
    int step() const { return static_cast<int>(step_); }
    int stepCount() const { return static_cast<int>(steps_.size()); }
    float time() const { return time_; } // seconds since it started
    // Labels of the current step's actions that are still running.
    std::vector<std::string> running() const;

private:
    std::vector<std::vector<SeqAction>> steps_;
    std::vector<bool> done_; // the current step's actions
    std::size_t step_ = 0;
    bool entered_ = false;
    float time_ = 0.0f;
    void enterStep();
};

// An action that runs `fn` once (no duration).
SeqAction callAction(std::function<void()> fn, std::string label = "call");
// An action that waits `seconds`.
SeqAction waitAction(float seconds);
// An action that calls `apply(k)` with k going 0 -> 1 over `seconds`, shaped by `ease`; skip applies 1.
SeqAction tweenAction(float seconds, Ease ease, std::function<void(float k)> apply, std::string label = "tween");

} // namespace dangine
