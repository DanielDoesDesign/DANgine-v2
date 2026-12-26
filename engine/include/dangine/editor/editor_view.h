#pragma once
// The editor's 3D viewport camera. The viewport owns its cameras, as camera entities of its own
// (ToolOnly; camera_lens.h), and switches between its modes: the camera type button and the fly key
// change the viewport's camera mode.
//   Iso   a locked-angle rig (pivot_control.h): the movement keys pan, a drag pans, the wheel zooms
//   Fly   a free camera (fly_control.h): the mouse looks, the keys fly
//   Body  the player's own first-person view (the sandbox's in-game editor walks)
// The game's editor layer picks the viewport's home mode (EditorLayer::view); the fly key goes from
// home to Fly and back. A level load (the editor's rebuild) wipes the scene's entities: the cameras are
// made again where they were.
#include <dangine/camera.h>
#include <dangine/camera/camera_lens.h>
#include <dangine/components.h>
#include <dangine/registry.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace dangine {

struct Scene;
class Input;

enum class EditorViewMode { Body, Fly, Iso };
const char* editorViewModeName(EditorViewMode mode);

class EditorView {
public:
    // Starts in `home`, from the player's view (Fly: at its eye; Iso: looking at its feet).
    void begin(Scene& scene, EditorViewMode home);
    void end(Scene& scene); // its camera entities go

    EditorViewMode mode() const { return mode_; }
    EditorViewMode home() const { return home_; }
    // Fly starts where the current view is; Iso and Body come back where they were.
    void setMode(Scene& scene, EditorViewMode mode);
    void toggleFly(Scene& scene) { setMode(scene, mode_ == EditorViewMode::Fly ? home_ : EditorViewMode::Fly); }

    // The iso rig looking at `focus` as a game's rig does (the F4 hand-off: the same view).
    void isoFrom(Scene& scene, const glm::vec3& focus, float yawDeg, float pitchDeg, float distance, const CameraLens& lens);
    // Flying from `eye`, looking (yaw, pitch) in degrees.
    void flyFrom(Scene& scene, const glm::vec3& eye, float yawDeg, float pitchDeg);

    // The viewport's view now (Body: the player's camera).
    Camera camera(const Scene& scene) const;

    // Each frame, in Fly or Iso: `keys` fly or pan, `mouseLook` turns (Fly) or pans (Iso, the mouse
    // captured), `wheelZoom` zooms (Iso).
    void update(Scene& scene, Input& in, float dt, bool keys, bool mouseLook, bool wheelZoom);
    // A drag of `pixels` on a picture `viewportHeight` tall (Iso): the ground follows the mouse.
    void pan(Scene& scene, glm::vec2 pixels, float viewportHeight);

    EntityId cameraEntity() const; // the entity looked through (kNoEntity in Body)

private:
    void ensure(Scene& scene); // (re)makes the camera entities a level load wiped
    void remember(const Scene& scene);

    EditorViewMode mode_ = EditorViewMode::Body, home_ = EditorViewMode::Body;
    EntityId fly_ = kNoEntity, pivot_ = kNoEntity, isoCam_ = kNoEntity;
    Transform flyPose_, pivotPose_{{0.0f, 0.0f, 0.0f}, 0.0f};
    CameraLens isoLens_{.ortho = true, .orthoHeight = 12.0f, .farPlane = 400.0f};
    float isoDistance_ = 50.0f;
    bool active_ = false;
};

} // namespace dangine
