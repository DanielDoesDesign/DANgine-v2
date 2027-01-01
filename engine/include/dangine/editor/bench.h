#pragma once
// The bench (docs/editor/bench.md): a black-box 3D view of its own for a studio tab, the Mockup's,
// the Weapons tab's, later the Agents tab's. It owns a little Scene (drawn by renderSystem, as the game
// draws its own), a sub-viewport (group A), a camera (perspective, or isometric in 45 degree steps,
// optionally at the game's pixels), a grid, and **points**: named positions with a frame in a
// subject's space (a gun's grip and muzzle), drawn as arrows, picked and dragged. The tab fills the
// scene and draws its own overlays through hooks; the bench knows nothing of what it shows.
//
//   Bench bench;                       // the tab's, kept
//   bench.hooks.beforeDraw = ...;      // put the subject into bench.scene(r)
//   bench.render(r, gameScene);        // in the frame's render (Editor::draw)
//   bench.viewPanel(r, "##weapons");   // in the tab's View window
#include <dangine/camera.h>
#include <dangine/camera/view_ray.h>
#include <dangine/pixelcam/pixel_math.h>
#include <dangine/registry.h>
#include <dangine/renderer.h>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace dangine {

struct Scene;

// A named point with a frame, in a subject's own space: +z its forward (where a muzzle shoots), +y its
// up. Rotation as Transform's: yaw about y, then pitch about the local x, then roll about the local z.
// The grid's cell: a metre, as the game's ground (its tiles). Every bench, always.
inline constexpr float kBenchCell = 1.0f;

struct BenchPoint {
    std::string name;
    glm::vec3 position{0.0f};
    float pitchDeg = 0.0f, yawDeg = 0.0f, rollDeg = 0.0f;
};
// The point's frame in its subject's space.
glm::mat4 benchPointMatrix(const BenchPoint& p);
// The point's name (read only), position and pitch / yaw / roll as ImGui controls; true when changed.
bool benchPointFields(BenchPoint& p, float step = 0.005f);

struct BenchView {
    bool iso = false;         // orthographic at isoPitchDeg; else perspective
    bool gamePixels = false;  // (iso only) drawn the pixel camera's way: the world's texels, snapped, upscaled
    float isoPitchDeg = -30.0f;
    float yaw = 0.6f, pitch = -0.45f; // radians (pitch only in perspective)
    float distance = 8.0f;    // perspective: metres from the target
    float orthoHeight = 8.0f; // iso: metres the view shows top to bottom
    glm::vec3 target{0.0f, 0.5f, 0.0f};
    bool grid = true;         // the grid and its x / z axis lines (together)
    bool markers = true;      // the pivot and the front arrow at the origin
    // With game pixels: drawn at the window's resolution (true) or on the game's texels (false). The
    // shapes, points and markers are always at the window's.
    bool gridHigh = false;
    bool characterHigh = false; // the scene's things (the subject)
    // The Light toggle: lit as a level lights it (ambient and a sun: the preview level's, test_box), so
    // models shade by their faces (and sprites with normals, later); off: flat, every colour as made.
    bool lit = false;
    // The Drift toggle: the subject (every root entity of the scene) slides 10 cm along x and back, very
    // slowly (kDriftPeriod a round trip), to watch it cross the texels.
    bool drift = false;
    bool matchGame = true;    // asked: take the game camera's pitch, yaw and zoom at the next render
};

class Bench {
public:
    Bench();
    ~Bench();
    Bench(const Bench&) = delete;
    Bench& operator=(const Bench&) = delete;

    BenchView view;
    int gridCells = 8;      // the backdrop grid: cells per side, each always 1 m (kBenchCell): the game's metre
    float snap = 0.25f;     // the step a dragged thing moves in on the grid; 0: free (points always move free)

    // The points shown, in `pointsSpace` (their subject's space to the bench's world); set by the tab
    // each frame (null: none). A drag moves the picked one; `selectedPoint` is the picked one (-1 none).
    std::vector<BenchPoint>* points = nullptr;
    glm::mat4 pointsSpace{1.0f};
    int selectedPoint = -1;

    // The components whose shapes are drawn (component_shapes.h), on `shapesEntity` of the bench's
    // scene, in its space: what the tab has picked (the Entity and Agents tabs: the component clicked).
    // None: kNoEntity or an empty list.
    EntityId shapesEntity = kNoEntity;
    std::vector<std::string> shapesComponents;

    struct Hooks {
        // Each render, before the scene is drawn: put the subject into `own` (and tick it) for `camera`.
        std::function<void(Renderer&, Scene& own, Scene* game, const Camera& camera)> beforeDraw;
        // After the scene, in the sub-viewport: the tab's overlays (an outline, colliders, a references row).
        std::function<void(Renderer&, Scene& own, Scene* game, const Camera& camera)> drawOver;
        // The tab's own things under the mouse (nearest first); -1: none. Points are picked before these.
        std::function<int(const ViewRay&)> pick;
        // A picked thing's position in the bench's world, moved over the grid at its height by a drag
        // (snapped); null: it does not move.
        std::function<glm::vec3*(int)> movable;
        // A click picked one of the tab's things (-1: a click on nothing).
        std::function<void(int)> picked;
        // A drag moved a thing or a point.
        std::function<void()> changed;
        // More controls at the end of the toolbar; and keys while the view is hovered.
        std::function<void()> toolbar;
        std::function<void()> keys;
    } hooks;

    // The bench's own scene, made for `r` (a new renderer: a new scene).
    Scene& scene(Renderer& r);
    // Its world's collision back to the floor alone: what a subject left there (a building's box) goes.
    void resetCollision();
    // The offscreen render: during the frame's render, while the tab shows. `game` may be null (no level).
    void render(Renderer& r, Scene* game);
    // The toolbar, the picture and the mouse, in the current window. `id` keeps two benches apart.
    void viewPanel(Renderer* r, const char* id);
    // The help line for the status bar.
    static std::string hint();

    // For overlays (drawOver): a white texel, and a box's twelve edges (`lo`..`hi` in the space of `m`).
    TextureHandle white() const { return white_; }
    void drawBox(Renderer& r, const glm::mat4& m, glm::vec3 lo, glm::vec3 hi, glm::vec4 colour) const;

    // The last render's picture (a readback for a probe), and the colour it is cleared to.
    TextureHandle picture() const { return target_; }
    static glm::vec4 background();

    // What the last render showed (the tab's describe lines).
    struct Shown {
        glm::ivec2 targetSize{0};
        bool pixels = false;     // drawn the pixel way
        bool upscaled = false;   // ... and upscaled (else the low frame shows, nearest)
        bool gameCamera = false; // the pixel settings came from the game's pixel camera (else the defaults)
        pixelcam::PixelView pixelView;
        Upscale upscale = Upscale::SmoothPixel;
        unsigned renders = 0;
        int shapes = 0; // shapes drawn (of shapesComponents)
        float drift = 0.0f; // the subject's slide along x, metres (0 .. 0.1)
    };
    const Shown& shown() const { return shown_; }

private:
    void ensureMeshes(Renderer& r);
    void drawPoints(Renderer& r, const Camera& cam) const;
    void drawShapes(Renderer& r, const Scene& own, const Camera& cam);
    void drawHelpers(Renderer& r, const Scene& own, const Camera& cam); // shapes, points, markers
    void applyLight(Renderer& r, Scene& own) const;                     // the Light toggle, before the scene is drawn
    int pickPoint(const ViewRay& ray, const Camera& cam, float shownHeight) const;

    std::unique_ptr<Scene> scene_;
    Renderer* for_ = nullptr;
    glm::vec2 viewSize_{64.0f};
    TextureHandle target_ = 0, low_ = 0, white_ = 0;
    glm::ivec2 lowSize_{0};
    pixelcam::SnapSpace space_;
    MeshHandle grid_ = 0, marker_ = 0, box_ = 0, frame_ = 0, ring_ = 0, cylinder_ = 0, cross_ = 0;
    int gridCellsMade_ = 0;
    Shown shown_;
    // The mouse.
    int dragging_ = -1;      // the tab's thing a left drag moves; -1: none
    int draggingPoint_ = -1; // the point a left drag moves; -1: none
    glm::vec3 grab_{0.0f};
    bool moved_ = false;
    float driftTime_ = 0.0f; // seconds into the drift
};

} // namespace dangine
