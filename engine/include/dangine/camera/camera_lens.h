#pragma once
// A camera is an entity (docs/engine/cameras.md): a CameraLens on an entity whose world pose
// (scene_node.h) places it. It looks along its local -Z: the world yaw and pitch of its pose are the
// view's (Camera::yaw / pitch, in radians there). Parent it to move it with something: to a pivot
// for an iso rig (pivot_control.h), to an agent for first person. FlyControl (fly_control.h) flies it.
#include <dangine/camera.h>
#include <dangine/components.h>
#include <dangine/registry.h>

#include <glm/trigonometric.hpp>

namespace dangine {

struct Scene;

struct CameraLens {
    float fovY = glm::radians(75.0f);
    bool followFov = false; // fovY follows the r_fov cvar
    bool ortho = false;
    float orthoHeight = 20.0f; // world units shown top to bottom, when ortho
    float nearPlane = 0.05f;
    float farPlane = 200.0f;
};

// The view from a world pose through a lens.
Camera cameraFrom(const Transform& world, const CameraLens& lens);
// The camera entity's view now; a default Camera for an entity without a lens.
Camera cameraOf(const Registry& reg, EntityId camera);
// The same as drawn this frame: blended between ticks (an entity with a PrevPose, or under one).
Camera shownCameraOf(const Registry& reg, EntityId camera);

// A camera entity (Name `kind`) at `local` (relative to `parent`, if given). `smooth`: it moves in game
// ticks and is drawn blended between them (a PrevPose, kept by poseSnapshotSystem).
EntityId spawnCamera(Scene& scene, const Transform& local, const CameraLens& lens, const char* kind = "camera",
                     EntityId parent = kNoEntity, bool smooth = false);

// A moved entity should not glide from where it was (its PrevPose, and its children's, set to now).
void snapPose(Scene& scene, EntityId e);

} // namespace dangine
