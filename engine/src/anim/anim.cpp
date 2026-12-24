#include <dangine/anim.h>

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace dangine {

namespace {

constexpr float kBack = 1.70158f; // the usual overshoot (about 10%)

struct EaseNameEntry {
    Ease ease;
    const char* name;
};
constexpr EaseNameEntry kEaseNames[] = {
    {Ease::Linear, "linear"},     {Ease::Step, "step"},           {Ease::Smooth, "smooth"},
    {Ease::CatmullRom, "catmullrom"}, {Ease::InQuad, "in_quad"},  {Ease::OutQuad, "out_quad"},
    {Ease::InOutQuad, "in_out_quad"}, {Ease::InCubic, "in_cubic"}, {Ease::OutCubic, "out_cubic"},
    {Ease::InOutCubic, "in_out_cubic"}, {Ease::InBack, "in_back"}, {Ease::OutBack, "out_back"},
};

template <class T>
T catmullRom(const T& p0, const T& p1, const T& p2, const T& p3, float t) {
    const float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.0f * p1) + (p2 - p0) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (3.0f * p1 - p0 - 3.0f * p2 + p3) * t3);
}

} // namespace

float ease(Ease e, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    switch (e) {
    case Ease::Linear: return t;
    case Ease::Step: return t >= 1.0f ? 1.0f : 0.0f;
    case Ease::Smooth:
    case Ease::CatmullRom: return t * t * (3.0f - 2.0f * t);
    case Ease::InQuad: return t * t;
    case Ease::OutQuad: return 1.0f - (1.0f - t) * (1.0f - t);
    case Ease::InOutQuad: return t < 0.5f ? 2.0f * t * t : 1.0f - 2.0f * (1.0f - t) * (1.0f - t);
    case Ease::InCubic: return t * t * t;
    case Ease::OutCubic: {
        const float u = 1.0f - t;
        return 1.0f - u * u * u;
    }
    case Ease::InOutCubic: {
        const float u = 1.0f - t;
        return t < 0.5f ? 4.0f * t * t * t : 1.0f - 4.0f * u * u * u;
    }
    case Ease::InBack: return (kBack + 1.0f) * t * t * t - kBack * t * t;
    case Ease::OutBack: {
        const float u = t - 1.0f;
        return 1.0f + (kBack + 1.0f) * u * u * u + kBack * u * u;
    }
    }
    return t;
}

const char* easeName(Ease e) {
    for (const auto& entry : kEaseNames) {
        if (entry.ease == e) return entry.name;
    }
    return "linear";
}

bool easeFromName(std::string_view name, Ease& out) {
    for (const auto& entry : kEaseNames) {
        if (name == entry.name) {
            out = entry.ease;
            return true;
        }
    }
    if (name == "bezier") { // Blockbench's bezier handles are not kept: a smooth segment is close
        out = Ease::Smooth;
        return true;
    }
    return false;
}

template <class T>
T Track<T>::sample(float time, const T& fallback) const {
    if (keys.empty()) return fallback;
    if (time <= keys.front().time) return keys.front().value;
    if (time >= keys.back().time) return keys.back().value;
    // The segment [i, i + 1] holding `time` (keys[i].time <= time < keys[i + 1].time).
    const auto next = std::upper_bound(keys.begin(), keys.end(), time,
                                       [](float t, const Keyframe<T>& k) { return t < k.time; });
    const std::size_t i = static_cast<std::size_t>(next - keys.begin()) - 1;
    const Keyframe<T>& a = keys[i];
    const Keyframe<T>& b = keys[i + 1];
    const float span = b.time - a.time;
    if (span <= 0.0f) return b.value;
    const float t = (time - a.time) / span;
    switch (a.ease) {
    case Ease::Step: return a.value;
    case Ease::CatmullRom: {
        const T& p0 = i > 0 ? keys[i - 1].value : a.value;
        const T& p3 = i + 2 < keys.size() ? keys[i + 2].value : b.value;
        return catmullRom(p0, a.value, b.value, p3, t);
    }
    default: return a.value + (b.value - a.value) * ease(a.ease, t);
    }
}

template struct Track<float>;
template struct Track<glm::vec3>;

BoneTRS mix(const BoneTRS& a, const BoneTRS& b, float w) {
    return {a.position + (b.position - a.position) * w, a.rotation + (b.rotation - a.rotation) * w,
            a.scale + (b.scale - a.scale) * w};
}

glm::quat eulerRotation(const glm::vec3& degrees) {
    // three.js Euler order 'ZYX' (Blockbench's): matrix Rz * Ry * Rx, so X turns first.
    const glm::vec3 r = glm::radians(degrees);
    return glm::angleAxis(r.z, glm::vec3(0, 0, 1)) * glm::angleAxis(r.y, glm::vec3(0, 1, 0)) *
           glm::angleAxis(r.x, glm::vec3(1, 0, 0));
}

BoneTRS Channel::sample(float time) const {
    BoneTRS out;
    out.position = position.sample(time, glm::vec3(0.0f));
    out.rotation = rotation.sample(time, glm::vec3(0.0f));
    out.scale = scale.sample(time, glm::vec3(1.0f));
    return out;
}

Channel& Clip::channel(std::string_view target) {
    for (Channel& c : channels) {
        if (c.target == target) return c;
    }
    channels.push_back(Channel{std::string(target), {}, {}, {}});
    return channels.back();
}

const Channel* Clip::find(std::string_view target) const {
    for (const Channel& c : channels) {
        if (c.target == target) return &c;
    }
    return nullptr;
}

BoneTRS Clip::sample(std::string_view target, float time) const {
    const Channel* c = find(target);
    return c ? c->sample(time) : BoneTRS{};
}

const Clip* ClipLibrary::find(std::string_view name) const {
    for (const Clip& c : clips) {
        if (c.name == name) return &c;
    }
    return nullptr;
}

void ClipLibrary::add(Clip clip) {
    for (Clip& c : clips) {
        if (c.name == clip.name) {
            c = std::move(clip);
            return;
        }
    }
    clips.push_back(std::move(clip));
}

void ClipPlayer::play(const Clip* clip, float speed, float startTime) {
    clip_ = clip;
    speed_ = speed;
    time_ = clip ? std::clamp(startTime, 0.0f, clip->duration) : 0.0f;
    finished_ = false;
}

void ClipPlayer::update(float dt, const std::function<void(const ClipEvent&)>& onEvent) {
    if (!clip_ || finished_) return;
    const float duration = clip_->duration;
    const float step = dt * speed_;
    // Events in [from, to) (or [from, to] when `closed`), in order.
    const auto fire = [&](float from, float to, bool closed) {
        if (!onEvent) return;
        for (const ClipEvent& e : clip_->events) {
            if (e.time >= from && (e.time < to || (closed && e.time <= to))) onEvent(e);
        }
    };
    if (step <= 0.0f || duration <= 0.0f) { // backwards or empty: no events
        time_ = std::clamp(time_ + step, 0.0f, std::max(duration, 0.0f));
        if (duration <= 0.0f && clip_->loop == Loop::Once) finished_ = true;
        return;
    }
    float next = time_ + step;
    if (clip_->loop == Loop::Loop) {
        while (next >= duration) {
            fire(time_, duration, true);
            time_ = 0.0f;
            next -= duration; // an event at 0 and one at the end both fire once per lap
        }
        fire(time_, next, false);
        time_ = next;
        return;
    }
    if (next >= duration) {
        fire(time_, duration, true);
        time_ = duration;
        if (clip_->loop == Loop::Once) finished_ = true;
        return;
    }
    fire(time_, next, false);
    time_ = next;
}

float ClipPlayer::progress() const {
    if (!clip_ || clip_->duration <= 0.0f) return finished_ ? 1.0f : 0.0f;
    return std::clamp(time_ / clip_->duration, 0.0f, 1.0f);
}

BoneTRS ClipPlayer::sample(std::string_view target) const {
    if (!playing()) return BoneTRS{};
    return clip_->sample(target, time_);
}

} // namespace dangine
