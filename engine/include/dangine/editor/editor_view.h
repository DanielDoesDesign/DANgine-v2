#pragma once
// The editor's 3D viewport camera, in its modes:
//   Game  Tab over the running game: the game's own view. Its camera (the scene's active camera) leaves
//         its parent (the game's rig) keeping the picture. An iso camera hangs on the editor's rig
//         instead (below); another kind is free, its own controls on. It goes back to its parent,
//         where it was, when editing ends. With no camera entity the view is the player's eyes (the
//         sandbox walks).
//   Fly   Quake's noclip (an FpsCamera, fps_camera.h): spawned where the view is, facing the same way;
//         the camera it left waits, frozen, until the fly key goes back.
//   Iso   the studio's own iso camera (iso_camera.h), on the editor's rig.
// The editor's rig: an empty entity at the point the iso view looks at, as the game's rig is. Its
// iso camera hangs under it (its own yaw 0, its pitch and distance). A drag pans the rig along the
// ground; with free rotation on, a middle drag turns it (yaw) and tilts the camera (pitch), the
// camera still looking at the rig, and the right drag pans.
// In game the home mode is Game; in the studio the game's editor layer picks it (EditorLayer::
// studioView). The fly key (F5) goes from home to Fly and back. Its own entities are ToolOnly, made
// again where they were after a rebuild wiped the scene.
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
    void end(Scene& scene); // its own entities go; the game's camera goes back to its parent

    EditorViewMode mode() const { return mode_; }
    EditorViewMode home() const { return home_; }
    void setMode(Scene& scene, EditorViewMode mode); // Fly starts where the view is now
    void toggleFly(Scene& scene) { setMode(scene, mode_ == EditorViewMode::Fly ? home_ : EditorViewMode::Fly); }

    // The viewport's view now (Game: the camera the game drew with).
    Camera camera(const Scene& scene) const;
    // The game draws its own view (GameView::Edit): Game mode over a camera entity. Else the editor
    // draws through camera(), or (Game mode, no camera entity) the player's eyes.
    bool gameView(const Scene& scene) const;

    // Each frame: `keys` fly (or reach a free camera), `mouseLook` turns the fly camera, `wheelZoom` zooms.
    void update(Scene& scene, Input& in, float dt, bool keys, bool mouseLook, bool wheelZoom);
    // The iso camera the view looks through (on the editor's rig), or null.
    IsoCamera* isoView(Scene& scene) const;
    bool onRig(Scene& scene) const; // the iso view hangs on the editor's rig
    // A drag of `pixels` on a picture `viewportHeight` tall: the rig moves so the ground follows the mouse.
    void pan(Scene& scene, glm::vec2 pixels, float viewportHeight);
    // Free rotation (the source's): a drag turns the rig and tilts its camera, 0.3 degrees a pixel.
    bool freeRotation() const { return freeRotation_; }
    void setFreeRotation(bool on) { freeRotation_ = on; }
    void rotate(Scene& scene, glm::vec2 pixels);
    // Focusing (a scene tree pick): the rig glides onto `focus` in `seconds`, eased; `metres` > 0
    // also brings the iso view's picture to that height (its lens) in the same glide. A drag, a turn
    // or the wheel stops it. Nothing happens off the rig (Fly, a free game camera).
    void glideTo(Scene& scene, const glm::vec3& focus, float metres, float seconds = 0.25f);

private:
    void glideStep(Scene& scene, float dt);
    void ensure(Scene& scene); // (re)makes its entities a level load wiped
    void remember(const Scene& scene);
    BaseCamera* game(Scene& scene) const;
    FpsCamera* fly(Scene& scene) const;
    IsoCamera* iso(Scene& scene) const;
    Transform* rig(Scene& scene) const;
    void placeRig(Scene& scene, const glm::vec3& focus, float yawDeg);
    void hang(Scene& scene, IsoCamera& camera, float pitchDeg); // on the rig, looking at its origin
    void adopt(Scene& scene, BaseCamera& camera);              // the game's camera, off its rig

    EditorViewMode mode_ = EditorViewMode::Game, home_ = EditorViewMode::Game;
    bool active_ = false, freeRotation_ = false;
    EntityId fly_ = kNoEntity, iso_ = kNoEntity, rig_ = kNoEntity;
    Transform flyPose_;
    Transform rigPose_; // the editor's rig: the point looked at, the yaw
    struct Glide {
        bool on = false;
        glm::vec3 from{0.0f}, to{0.0f};
        float fromMetres = 0.0f, toMetres = 0.0f; // toMetres 0: the zoom left alone
        float t = 0.0f, seconds = 0.25f;
    } glide_;
    float isoPitch_ = -30.0f, isoDistance_ = 50.0f;
    CameraLens isoLens_{.ortho = true, .orthoHeight = 12.0f, .farPlane = 400.0f};
    // The game's camera, and where it hung before editing (put back by end()).
    EntityId game_ = kNoEntity, gameParent_ = kNoEntity;
    Transform gameLocal_;
    CameraLens gameLens_;
    float gameDistance_ = 0.0f;
    bool hadGame_ = false;
    // The game camera as edited (a rebuild hands the editor a new one: it takes these).
    Transform freePose_;
    CameraLens freeLens_;
    float freePitch_ = -30.0f, freeDistance_ = 0.0f;
};

} // namespace dangine
