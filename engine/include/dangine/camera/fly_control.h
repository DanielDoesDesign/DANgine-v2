#pragma once
// Free flight for a camera entity (camera_lens.h): the mouse looks (in_mouse_sens, in_invert_y), the
// movement keys fly the way it looks, jump rises and down sinks, run is faster; through walls (no
// body). Scripted moves: an eased look, keeping a point in view, a glide, an orbit, a fly-through
// along a smooth curve. The mouse wins over a scripted move. It moves the entity's own Transform
// (local: give a flying camera no parent).
#include <dangine/registry.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <vector>

namespace dangine {

struct Scene;
class Input;

struct FlyControl {
    float speed = 8.0f;          // m/s
    float fastMultiplier = 3.0f; // while run is held
    bool input = true;           // off: no keys or mouse at all (another view has them)
    bool mouseLook = true;       // off: the mouse turns nothing (a tool's drag)
    bool moveKeys = true;        // off: the keys fly nothing (a tool's nudge)

    // The scripted moves (set through the functions below).
    struct Look { float fromYaw = 0, fromPitch = 0, toYaw = 0, toPitch = 0, t = 0, duration = 0; bool active = false; } look;
    struct Glide { glm::vec3 from{0.0f}, to{0.0f}; float t = 0, duration = 0; bool ease = true, active = false; } glide;
    struct Orbit { glm::vec3 centre{0.0f}; glm::vec2 radius{0.0f}; float height = 0, lapSeconds = 1, laps = 1, t = 0; bool active = false; } orbit;
    struct Path { std::vector<glm::vec3> points; std::vector<float> dist; float speed = 1.0f, s = 0.0f; bool active = false; } path;
    glm::vec3 trackPoint{0.0f};
    bool tracking = false;
};

// Placing it at once (no glide); angles in degrees, pitch clamped to +-89.
void flySetPosition(Scene& scene, EntityId camera, const glm::vec3& eye);
void flyLookAngles(Scene& scene, EntityId camera, float yawDeg, float pitchDeg, float duration = 0.0f);
void flyLookAt(Scene& scene, EntityId camera, const glm::vec3& point, float duration = 0.0f);
void flyTrack(Scene& scene, EntityId camera, const glm::vec3& point); // keep looking at it
void flyStopTracking(Scene& scene, EntityId camera);
void flyGlideTo(Scene& scene, EntityId camera, const glm::vec3& eye, float duration, bool ease = true);
// An ellipse round `centre` at `height`, looking at the centre.
void flyOrbit(Scene& scene, EntityId camera, const glm::vec3& centre, glm::vec2 radius, float height, float lapSeconds,
              float laps);
// Along a smooth curve through `points` at constant speed, looking ahead.
void flyThrough(Scene& scene, EntityId camera, const std::vector<glm::vec3>& points, float speed);
void flyStop(Scene& scene, EntityId camera); // any scripted move
bool flyScripted(const Scene& scene, EntityId camera);

// One update of every FlyControl entity: the keys and mouse for those with `input`, the scripted moves.
void flyControlSystem(Scene& scene, Input& in, float dt);

} // namespace dangine
