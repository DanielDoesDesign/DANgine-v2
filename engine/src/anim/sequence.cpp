#include <dangine/sequence.h>

#include <algorithm>
#include <memory>

namespace dangine {

Sequence& Sequence::then(SeqAction action) {
    steps_.push_back({std::move(action)});
    return *this;
}

Sequence& Sequence::with(SeqAction action) {
    if (steps_.empty()) return then(std::move(action));
    steps_.back().push_back(std::move(action));
    return *this;
}

Sequence& Sequence::wait(float seconds) { return then(waitAction(seconds)); }

void Sequence::enterStep() {
    done_.assign(finished() ? 0 : steps_[step_].size(), false);
    entered_ = true;
}

void Sequence::update(float dt) {
    time_ += dt;
    for (int guard = 0; guard < 64 && !finished(); ++guard) {
        if (!entered_) enterStep();
        bool all = true;
        std::vector<SeqAction>& actions = steps_[step_];
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (done_[i]) continue;
            done_[i] = !actions[i].update || actions[i].update(dt);
            all = all && done_[i];
        }
        if (!all) return;
        ++step_;
        entered_ = false;
        dt = 0.0f; // the next step starts now, without this frame's time
    }
}

void Sequence::skip() {
    for (; !finished(); ++step_, entered_ = false) {
        if (!entered_) enterStep();
        std::vector<SeqAction>& actions = steps_[step_];
        for (std::size_t i = 0; i < actions.size(); ++i) {
            if (done_[i]) continue;
            if (actions[i].finish) actions[i].finish();
            else if (actions[i].update) actions[i].update(0.0f); // instant actions still take effect
        }
    }
}

void Sequence::clear() {
    steps_.clear();
    done_.clear();
    step_ = 0;
    entered_ = false;
    time_ = 0.0f;
}

std::vector<std::string> Sequence::running() const {
    std::vector<std::string> out;
    if (finished() || !entered_) return out;
    for (std::size_t i = 0; i < steps_[step_].size(); ++i) {
        if (!done_[i]) out.push_back(steps_[step_][i].label);
    }
    return out;
}

SeqAction callAction(std::function<void()> fn, std::string label) {
    return {[fn](float) {
                if (fn) fn();
                return true;
            },
            nullptr, std::move(label)};
}

SeqAction waitAction(float seconds) {
    auto left = std::make_shared<float>(seconds);
    return {[left](float dt) {
                *left -= dt;
                return *left <= 0.0f;
            },
            [] {}, "wait"};
}

SeqAction tweenAction(float seconds, Ease e, std::function<void(float)> apply, std::string label) {
    auto t = std::make_shared<float>(0.0f);
    return {[t, seconds, e, apply](float dt) {
                *t += dt;
                const float k = seconds > 0.0f ? std::clamp(*t / seconds, 0.0f, 1.0f) : 1.0f;
                apply(ease(e, k));
                return k >= 1.0f;
            },
            [apply] { apply(1.0f); }, std::move(label)};
}

} // namespace dangine
