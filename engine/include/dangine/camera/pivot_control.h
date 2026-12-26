#pragma once
// The locked-angle (iso) camera as a scene graph: a pivot entity at the point looked at, turned by
// its yaw and pitch, with a camera entity (camera_lens.h) as its child `distance` behind it (local
// +Z), looking back at it. Moving the pivot moves the view; turning it swings the camera round.
//
//   IsoRig rig = spawnIsoRig(scene, {.focus = feet, .pitchDeg = -30, .lens = {.ortho = true}});
//   pivotFollow(scene, rig.pivot, feet);      // each tick: eased toward it (followRate)
//   pivotSetYaw(scene, rig.pivot, 45, 0.3f);  // an eased turn, the short way round
//
// PivotControl on the pivot holds the rules: following a point, the eased turn, pitch limits, and a
// tool's controls (pan keys, drag pan, wheel zoom). A game adds its own rules as its own components
// on the pivot (Squadfare: 8 directions).
#include <dangine/camera/camera_lens.h>
#include <dangine/registry.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace dangine {

struct Scene;
class Input;

struct PivotControl {
    float distance = 50.0f;     // the camera's distance behind the pivot
    float followRate = 0.0f;    // 0: on the target each tick; > 0: closes in at this rate (1/s)
    float snapDistance = 4.0f;  // a target farther than this is a teleport: no easing
    float pitchMinDeg = -90.0f, pitchMaxDeg = 0.0f; // straight down to level
    float zoomMin = 3.0f, zoomMax = 120.0f; // ortho height (ortho) or distance (perspective)
    bool panKeys = false;   // the movement keys pan along the ground (a tool's view; not while following)
    bool wheelZoom = false; // the mouse wheel zooms
    float panSpeed = 1.0f;  // views per second

    // State (through the functions below).
    bool following = false;
    glm::vec3 goal{0.0f};
    struct Turn { float from = 0, to = 0, t = 0, seconds = 0; bool active = false; } turn;
};

struct IsoRigSettings {
    glm::vec3 focus{0.0f};
    float yawDeg = 0.0f;
    float pitchDeg = -30.0f;
    float distance = 50.0f;
    CameraLens lens{.ortho = true, .orthoHeight = 12.0f, .farPlane = 400.0f};
    bool smooth = false;            // moved in game ticks, drawn blended (spawnCamera)
    const char* kind = "iso_rig";   // the pivot's Name; the camera's is "camera"
};

struct IsoRig {
    EntityId pivot = kNoEntity;
    EntityId camera = kNoEntity;
};

IsoRig spawnIsoRig(Scene& scene, const IsoRigSettings& settings);
// The pivot's camera: its first child with a CameraLens (kNoEntity if none).
EntityId rigCamera(const Scene& scene, EntityId pivot);
// The pivot above a camera that has one (its parent with a PivotControl), else kNoEntity.
EntityId cameraPivot(const Scene& scene, EntityId camera);

void pivotFollow(Scene& scene, EntityId pivot, const glm::vec3& point, bool snap = false);
void pivotStopFollowing(Scene& scene, EntityId pivot);
void pivotSetFocus(Scene& scene, EntityId pivot, const glm::vec3& point); // at once; stops following
glm::vec3 pivotFocus(const Scene& scene, EntityId pivot);
void pivotSetYaw(Scene& scene, EntityId pivot, float yawDeg, float seconds = 0.0f); // eased the short way
float pivotTargetYaw(const Scene& scene, EntityId pivot); // degrees: the turn's end while turning
bool pivotTurning(const Scene& scene, EntityId pivot);
void pivotSetPitch(Scene& scene, EntityId pivot, float pitchDeg); // clamped to the limits
// Along the ground under the view: x to the right, y "up the screen".
void pivotPan(Scene& scene, EntityId pivot, glm::vec2 metres);
// A drag of `pixels` on a picture `viewportHeight` pixels tall: the ground follows the mouse.
void pivotPanByPixels(Scene& scene, EntityId pivot, glm::vec2 pixels, float viewportHeight);
void pivotZoom(Scene& scene, EntityId pivot, float notches); // + in
void setPivotDistance(Scene& scene, EntityId pivot, float distance);

// One update of every PivotControl: the turn, following, the pan keys and the wheel where switched on.
void pivotControlSystem(Scene& scene, Input& in, float dt);

} // namespace dangine
