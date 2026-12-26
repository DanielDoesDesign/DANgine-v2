#pragma once
// The editor's 3D viewport camera, in its modes:
//   Game  F4 over the running game: the game's own view. Its camera (the scene's active camera, a
//         BaseCamera) leaves its parent (the game's rig) keeping the picture, and is free: its own
//         controls work (an iso camera pans and zooms). It goes back to its parent, where it was, when
//         editing ends. With no camera entity the view is the player's eyes (the sandbox walks).
//   Fly   Quake's noclip (an FpsCamera, fps_camera.h): spawned where the view is, facing the same way;
//         the camera it left waits, frozen, until the fly key goes back.
//   Iso   the studio's own iso camera (iso_camera.h).
// In game the home mode is Game; in the studio the game's editor layer picks it (EditorLayer::
// studioView). The fly key (F5) goes from home to Fly and back. Its own cameras are scene entities
// (ToolOnly), made again where they were after a rebuild wiped the scene.
#include <dangine/camera.h>
#include <dangine/camera/camera_lens.h>
#include <dangine/components.h>
#include <dangine/registry.h>

#include <glm/vec2.hpp>

namespace dangine {

struct Scene;
class Input;
class BaseCamera;
class FpsCamera;
class IsoCamera;

enum class EditorViewMode { Game, Fly, Iso };
const char* editorViewModeName(EditorViewMode mode);

class EditorView {
public:
    void begin(Scene& scene, EditorViewMode home);
    void end(Scene& scene); // its own cameras go; the game's camera goes back to its parent

    EditorViewMode mode() const { return mode_; }
    EditorViewMode home() const { return home_; }
    void setMode(Scene& scene, EditorViewMode mode); // Fly starts where the view is now
    void toggleFly(Scene& scene) { setMode(scene, mode_ == EditorViewMode::Fly ? home_ : EditorViewMode::Fly); }

    // The viewport's view now (Game: the camera the game drew with).
    Camera camera(const Scene& scene) const;
    // The game draws its own view (GameView::Edit): Game mode over a camera entity. Else the editor
    // draws through camera(), or (Game mode, no camera entity) the player's eyes.
    bool gameView(const Scene& scene) const;

    // Each frame: `keys` fly or pan, `mouseLook` turns the fly camera, `wheelZoom` zooms.
    void update(Scene& scene, Input& in, float dt, bool keys, bool mouseLook, bool wheelZoom);
    // A drag of `pixels` on a picture `viewportHeight` tall: the ground follows the mouse (an iso view).
    void pan(Scene& scene, glm::vec2 pixels, float viewportHeight);

private:
    void ensure(Scene& scene); // (re)makes its cameras a level load wiped
    void remember(const Scene& scene);
    BaseCamera* game(Scene& scene) const;
    void adopt(Scene& scene, BaseCamera& camera); // the game's camera, off its rig
    void rememberGame(Scene& scene);
    void restoreGame(Scene& scene); // a new game camera (a rebuild) shows what the old one did
    FpsCamera* fly(Scene& scene) const;
    IsoCamera* iso(Scene& scene) const;

    EditorViewMode mode_ = EditorViewMode::Game, home_ = EditorViewMode::Game;
    EntityId fly_ = kNoEntity, iso_ = kNoEntity;
    Transform flyPose_;
    Transform isoPose_; // focus (position) and angles
    CameraLens isoLens_{.ortho = true, .orthoHeight = 12.0f, .farPlane = 400.0f};
    float isoDistance_ = 50.0f;
    bool active_ = false;
    // The game's camera, and where it hung before editing (put back by end()).
    EntityId game_ = kNoEntity, gameParent_ = kNoEntity;
    Transform gameLocal_;
    CameraLens gameLens_;
    float gameDistance_ = 0.0f; // an iso camera's
    bool hadGame_ = false;
    // The game camera while free (an iso camera's position: its focus).
    Transform freePose_;
    CameraLens freeLens_;
    float freeDistance_ = 0.0f;
};

} // namespace dangine
