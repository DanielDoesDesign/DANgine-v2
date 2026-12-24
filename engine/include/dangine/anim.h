#pragma once
// Keyframe animation: easing curves, tracks of keys, clips that move named bones, and a player
// that runs a clip and reports its events. Game-agnostic: a clip only knows bone names.
//
// Clips usually come from Blockbench (bbmodel.h): every animation in a .bbmodel becomes a Clip
// whose channels target the model's groups (bones) by name. Code can build them too:
//
//   dangine::Clip c{"nod", 0.6f};
//   auto& head = c.channel("head");
//   head.rotation.keys = {{0.0f, {0, 0, 0}}, {0.3f, {20, 0, 0}, dangine::Ease::OutQuad}, {0.6f, {0, 0, 0}}};
//   c.events.push_back({0.3f, "sound", "nod.wav"});
//
//   dangine::ClipPlayer p; p.play(&c);
//   p.update(dt, [](const dangine::ClipEvent& e) { ... });   // events crossed this step
//   dangine::BoneTRS head = p.sample("head");                 // add to the bone's rest pose
//
// Conventions (Blockbench's): positions in model units (bbmodel: 16 per metre, converted by the
// loader to metres), rotations as Euler angles in degrees (see
// eulerRotation: X first, then Y, then Z), scale as a factor (1 = unchanged). Rotation keys are interpolated per angle,
// not as quaternions, so a 0 -> 360 key spins a full turn.
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// Shape of the change from one key to the next.
enum class Ease {
    Linear,
    Step,       // hold the value, jump at the next key
    Smooth,     // smoothstep
    CatmullRom, // smooth curve through the neighbouring keys (Blockbench "smooth")
    InQuad, OutQuad, InOutQuad,
    InCubic, OutCubic, InOutCubic,
    InBack, OutBack, // overshoot (anticipation, settle)
};

// Remaps t (0..1) through the curve. CatmullRom behaves as Smooth here (it needs neighbours: Track does it).
float ease(Ease e, float t);
const char* easeName(Ease e);                  // "linear", "out_quad", ...
bool easeFromName(std::string_view name, Ease& out); // accepts the names above and Blockbench's "linear", "step", "catmullrom", "bezier" (treated as smooth)

// One key: the value at `time` seconds; `ease` shapes the segment from this key to the next.
template <class T>
struct Keyframe {
    float time = 0.0f;
    T value{};
    Ease ease = Ease::Linear;
};

// Keys sorted by time. Before the first key: its value; after the last: the last's.
template <class T>
struct Track {
    std::vector<Keyframe<T>> keys;
    bool empty() const { return keys.empty(); }
    float duration() const { return keys.empty() ? 0.0f : keys.back().time; }
    T sample(float time, const T& fallback = T{}) const; // fallback when empty
};

using FloatTrack = Track<float>;
using Vec3Track = Track<glm::vec3>;

// A bone's offset from its rest pose: position added, rotation (degrees) added, scale multiplied.
struct BoneTRS {
    glm::vec3 position{0.0f};
    glm::vec3 rotation{0.0f}; // Euler degrees
    glm::vec3 scale{1.0f};
};
BoneTRS mix(const BoneTRS& a, const BoneTRS& b, float w); // blends (w = 0: a, 1: b)

// Rotation of Euler degrees in Blockbench's order: R = Rz * Ry * Rx (X applied first), as Blockbench 5 composes bone rotations; no sign flips.
glm::quat eulerRotation(const glm::vec3& degrees);

// The tracks that move one bone (by name).
struct Channel {
    std::string target;
    Vec3Track position, rotation, scale;
    BoneTRS sample(float time) const;
};

// A moment in a clip that game code reacts to: "hit" (a weapon connects), "step", "sound"...
// Blockbench: keyframes on the animation's effects animator. A "timeline" (instruction) keyframe
// with the script "hit" gives {name "hit", data ""}; "sound swing" gives {name "sound", data "swing"}
// (first word = name, the rest = data; one event per line of the script). "sound" and "particle"
// keyframes give {name "sound" / "particle", data = the effect's name or file}.
struct ClipEvent {
    float time = 0.0f;
    std::string name;
    std::string data;
};

enum class Loop { Once, Loop, Hold }; // Once: ends (finished); Hold: stays on the last frame

struct Clip {
    std::string name;
    float duration = 0.0f; // seconds
    Loop loop = Loop::Once;
    std::vector<Channel> channels;
    std::vector<ClipEvent> events; // sorted by time

    Channel& channel(std::string_view target); // finds or adds
    const Channel* find(std::string_view target) const;
    BoneTRS sample(std::string_view target, float time) const; // identity if the clip does not move it
};

// Named clips, e.g. every animation of a .bbmodel, or an "animation library" file whose clips
// any rig with the same bone names can play (weapon attacks target the bone "grip").
struct ClipLibrary {
    std::vector<Clip> clips;
    const Clip* find(std::string_view name) const;
    void add(Clip clip); // replaces one with the same name
};

// Runs one clip: time, looping, speed, events.
class ClipPlayer {
public:
    void play(const Clip* clip, float speed = 1.0f, float startTime = 0.0f);
    void stop() { clip_ = nullptr; }
    // Advances time; calls `onEvent` for each event crossed (in order, also across a loop wrap).
    void update(float dt, const std::function<void(const ClipEvent&)>& onEvent = {});

    const Clip* clip() const { return clip_; }
    float time() const { return time_; }
    float speed() const { return speed_; }
    void setSpeed(float s) { speed_ = s; }
    bool playing() const { return clip_ && !finished_; }
    bool finished() const { return finished_; } // a Once clip that reached its end (a Hold clip never finishes)
    float progress() const; // 0..1 through the clip
    BoneTRS sample(std::string_view target) const; // identity when nothing plays

private:
    const Clip* clip_ = nullptr;
    float time_ = 0.0f, speed_ = 1.0f;
    bool finished_ = false;
};

// Code-driven motion: from a to b over t in 0..1, shaped by `e`.
inline float tween(float a, float b, float t, Ease e) { return a + (b - a) * ease(e, t); }
inline glm::vec3 tween(const glm::vec3& a, const glm::vec3& b, float t, Ease e) { return a + (b - a) * ease(e, t); }

} // namespace dangine
