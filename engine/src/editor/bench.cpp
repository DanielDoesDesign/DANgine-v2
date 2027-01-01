// The bench (bench.h): a black-box view with its own scene, camera, grid and points, for studio tabs.
#include <dangine/editor/bench.h>

#include <dangine/component_shapes.h>
#include <dangine/components.h>
#include <dangine/core_systems.h>
#include <dangine/grid_map.h>
#include <dangine/pixelcam/pixel_camera.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/editor/frames.h>

#include <imgui.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

namespace dangine {

namespace {

constexpr float kFovY = glm::radians(45.0f);
const glm::vec4 kBackground{0.13f, 0.14f, 0.16f, 1.0f};
constexpr float kPickPixels = 9.0f;   // a point is picked this near the mouse, in window pixels
constexpr float kFramePixels = 40.0f; // a point's arrows, this long on screen
constexpr float kDriftDistance = 0.1f; // the Drift toggle: metres along x, there and back
constexpr float kDriftPeriod = 40.0f;  // ... in this many seconds (0.5 cm a second)

float snapIsoYaw(float yaw) {
    const float step = glm::radians(45.0f);
    return std::round(yaw / step) * step;
}

float snapped(float v, float step) { return step > 0.0f ? std::round(v / step) * step : v; }

Camera viewCamera(const BenchView& v) {
    Camera c;
    c.yaw = v.yaw;
    if (v.iso) {
        c.ortho = true;
        c.yaw = snapIsoYaw(v.yaw); // isometric always looks along one of the eight 45 degree directions
        c.pitch = glm::radians(v.isoPitchDeg);
        c.orthoHeight = v.orthoHeight;
        c.position = v.target - c.forward() * 150.0f;
        c.nearPlane = 0.1f, c.farPlane = 400.0f;
    } else {
        c.pitch = v.pitch;
        c.fovY = kFovY;
        c.position = v.target - c.forward() * v.distance;
        c.nearPlane = std::max(0.002f, v.distance * 0.005f), c.farPlane = v.distance + 500.0f;
    }
    return c;
}

void line(MeshData& m, glm::vec3 a, glm::vec3 b, glm::vec4 colour) {
    const auto i = static_cast<std::uint32_t>(m.vertices.size());
    m.vertices.push_back({a, {0, 1, 0}, {0, 0}, colour});
    m.vertices.push_back({b, {0, 1, 0}, {0, 0}, colour});
    m.indices.push_back(i), m.indices.push_back(i + 1);
}

// The backdrop: `cells` x `cells` on the ground round the origin, every fifth line brighter, the x axis
// red and the z axis blue through the origin.
MeshData gridLines(int cells, float cell) {
    MeshData m;
    m.lines = true;
    const float half = cells * cell * 0.5f;
    const glm::vec4 minor(0.32f, 0.33f, 0.36f, 1.0f), major(0.5f, 0.51f, 0.55f, 1.0f);
    for (int i = 0; i <= cells; ++i) {
        const float at = -half + i * cell;
        const glm::vec4 c = (i % 5 == 0 || i == cells) ? major : minor;
        line(m, {at, 0, -half}, {at, 0, half}, c);
        line(m, {-half, 0, at}, {half, 0, at}, c);
    }
    line(m, {-half, 0.002f, 0}, {half, 0.002f, 0}, {0.85f, 0.3f, 0.3f, 1.0f}); // x
    line(m, {0, 0.002f, -half}, {0, 0.002f, half}, {0.3f, 0.45f, 0.9f, 1.0f}); // z
    return m;
}

// The pivot (a small cross: x red, y green, z blue) and the front: an arrow along -z, a metre long.
MeshData markerLines() {
    MeshData m;
    m.lines = true;
    const float s = 0.2f;
    line(m, {-s, 0, 0}, {s, 0, 0}, {0.95f, 0.35f, 0.35f, 1.0f});
    line(m, {0, 0, 0}, {0, s * 2.0f, 0}, {0.4f, 0.95f, 0.4f, 1.0f});
    line(m, {0, 0, -s}, {0, 0, s}, {0.4f, 0.55f, 1.0f, 1.0f});
    const glm::vec4 front(1.0f, 0.8f, 0.25f, 1.0f);
    const float y = 0.01f;
    line(m, {0, y, 0}, {0, y, -1.0f}, front);
    line(m, {0, y, -1.0f}, {-0.12f, y, -0.82f}, front);
    line(m, {0, y, -1.0f}, {0.12f, y, -0.82f}, front);
    return m;
}

// A unit box's twelve edges round the origin.
MeshData boxLines() {
    MeshData m;
    m.lines = true;
    const glm::vec4 c(1.0f);
    for (int a = 0; a < 3; ++a) {
        const int b = (a + 1) % 3, d = (a + 2) % 3;
        for (int i = 0; i < 4; ++i) {
            glm::vec3 p(0.0f), q(0.0f);
            p[a] = -0.5f, q[a] = 0.5f;
            p[b] = q[b] = (i & 1) ? 0.5f : -0.5f;
            p[d] = q[d] = (i & 2) ? 0.5f : -0.5f;
            line(m, p, q, c);
        }
    }
    return m;
}

// A circle of radius 1 on the ground round the origin, at height `y`.
void circle(MeshData& m, float y) {
    constexpr int kSegments = 32;
    for (int i = 0; i < kSegments; ++i) {
        const float a0 = glm::two_pi<float>() * i / kSegments, a1 = glm::two_pi<float>() * (i + 1) / kSegments;
        line(m, {std::cos(a0), y, std::sin(a0)}, {std::cos(a1), y, std::sin(a1)}, glm::vec4(1.0f));
    }
}

// A unit ring (radius 1, flat); a unit cylinder (radius 1, height 1, its base at the origin); a cross
// a unit wide.
MeshData ringLines() {
    MeshData m;
    m.lines = true;
    circle(m, 0.0f);
    return m;
}
MeshData cylinderLines() {
    MeshData m;
    m.lines = true;
    circle(m, 0.0f), circle(m, 1.0f);
    for (int i = 0; i < 4; ++i) {
        const float a = glm::half_pi<float>() * i;
        line(m, {std::cos(a), 0.0f, std::sin(a)}, {std::cos(a), 1.0f, std::sin(a)}, glm::vec4(1.0f));
    }
    return m;
}
MeshData crossLines() {
    MeshData m;
    m.lines = true;
    line(m, {-0.5f, 0, 0}, {0.5f, 0, 0}, glm::vec4(1.0f));
    line(m, {0, -0.5f, 0}, {0, 0.5f, 0}, glm::vec4(1.0f));
    line(m, {0, 0, -0.5f}, {0, 0, 0.5f}, glm::vec4(1.0f));
    return m;
}

// A point's frame, a unit long: forward (+z) an orange arrow, up (+y) green, right (+x) a short red
// stub, and a small cross at its centre. White-tinted per draw for the picked one.
MeshData frameLines() {
    MeshData m;
    m.lines = true;
    const glm::vec4 fwd(1.0f, 0.6f, 0.15f, 1.0f), up(0.35f, 0.95f, 0.35f, 1.0f), right(0.95f, 0.3f, 0.3f, 1.0f);
    line(m, {0, 0, 0}, {0, 0, 1.0f}, fwd);
    line(m, {0, 0, 1.0f}, {0.12f, 0, 0.8f}, fwd);
    line(m, {0, 0, 1.0f}, {-0.12f, 0, 0.8f}, fwd);
    line(m, {0, 0, 0}, {0, 0.7f, 0}, up);
    line(m, {0, 0.7f, 0}, {0.08f, 0.58f, 0}, up);
    line(m, {0, 0.7f, 0}, {-0.08f, 0.58f, 0}, up);
    line(m, {0, 0, 0}, {0.35f, 0, 0}, right);
    const glm::vec4 c(1.0f);
    line(m, {-0.08f, 0, 0}, {0.08f, 0, 0}, c);
    line(m, {0, -0.08f, 0}, {0, 0.08f, 0}, c);
    line(m, {0, 0, -0.08f}, {0, 0, 0.08f}, c);
    return m;
}

// A point's world frame (position, unit axes) from its subject's space.
glm::mat4 pointWorld(const glm::mat4& space, const BenchPoint& p) {
    const glm::mat4 m = space * benchPointMatrix(p);
    glm::mat4 out(1.0f);
    for (int a = 0; a < 3; ++a) {
        const glm::vec3 axis(m[a]);
        out[a] = glm::vec4(glm::dot(axis, axis) > 0.0f ? glm::normalize(axis) : axis, 0.0f);
    }
    out[3] = m[3];
    return out;
}

// Metres a window pixel covers at `at` in `cam`'s view, `shownHeight` pixels tall.
float metresPerPixel(const Camera& cam, glm::vec3 at, float shownHeight) {
    const float h = cam.ortho ? cam.orthoHeight : 2.0f * std::max(glm::dot(at - cam.position, cam.forward()), 0.01f) * std::tan(cam.fovY * 0.5f);
    return h / std::max(shownHeight, 1.0f);
}

} // namespace

glm::mat4 benchPointMatrix(const BenchPoint& p) {
    Transform t;
    t.position = p.position, t.yawDeg = p.yawDeg, t.pitchDeg = p.pitchDeg, t.rollDeg = p.rollDeg;
    return modelMatrix(t);
}

bool benchPointFields(BenchPoint& p, float step) {
    ImGui::PushID(&p);
    bool changed = ImGui::DragFloat3("position", &p.position.x, step, -100.0f, 100.0f, "%.3f");
    glm::vec3 rot(p.pitchDeg, p.yawDeg, p.rollDeg);
    if (ImGui::DragFloat3("pitch yaw roll", &rot.x, 1.0f, -360.0f, 360.0f, "%.0f")) p.pitchDeg = rot.x, p.yawDeg = rot.y, p.rollDeg = rot.z, changed = true;
    ImGui::SetItemTooltip("Its frame: forward (+z, the orange arrow) and up (+y, green). A muzzle shoots along forward; a projectile's up is its up");
    if (ImGui::SmallButton("Reset rotation")) p.pitchDeg = p.yawDeg = p.rollDeg = 0.0f, changed = true;
    ImGui::PopID();
    return changed;
}

glm::vec4 Bench::background() { return kBackground; }

Bench::Bench() = default;
Bench::~Bench() = default;

Scene& Bench::scene(Renderer& r) {
    if (!scene_ || scene_->renderer != &r) {
        scene_ = std::make_unique<Scene>();
        scene_->renderer = &r;
        resetCollision();
    }
    return *scene_;
}

void Bench::resetCollision() {
    if (!scene_) return;
    scene_->world.collision.clear();
    // An invisible floor at y 0, the grid's: blob shadows land on it (they look down for the ground).
    scene_->world.collision.addBox({{-64.0f, -1.0f, -64.0f}, {64.0f, 0.0f, 64.0f}});
}

// Lit: the preview level's environment (test_box: ambient 0.3, a low sun), on lit meshes by the renderer
// and on sprites as one light each (sampleGridLight, as a level's static sprites); flat: none.
void Bench::applyLight(Renderer& r, Scene& own) const {
    const glm::vec3 ambient(0.3f, 0.3f, 0.33f), sunColor(0.35f, 0.34f, 0.32f);
    const glm::vec3 toSun = glm::normalize(glm::vec3(0.37f, 0.84f, 0.4f));
    own.world.view.environmentLit = view.lit;
    own.world.view.light = view.lit ? WorldLight{ambient, sunColor, toSun} : WorldLight{};
    own.world.lighting.ambient = view.lit ? ambient : glm::vec3(1.0f);
    own.world.lighting.sunColor = view.lit ? sunColor : glm::vec3(0.0f);
    own.world.lighting.sunDirection = toSun;
    own.world.lighting.lineOfSight = [](const glm::vec3&, const glm::vec3&) { return true; };
    r.setWorldLight(own.world.view.light);
    Registry& reg = own.registry;
    std::vector<EntityId> sprites;
    reg.each<SpriteVisual, Transform>([&](EntityId e, SpriteVisual&, Transform&) { sprites.push_back(e); });
    for (EntityId e : sprites) {
        if (!view.lit) {
            if (reg.has<LitTint>(e)) reg.remove<LitTint>(e);
            continue;
        }
        const glm::vec3 at = glm::vec3(worldTransform(own, e)[3]) + glm::vec3(0.0f, 0.5f, 0.0f);
        const glm::vec3 light = sampleGridLight(own.world.map, own.world.lighting, at);
        if (LitTint* t = reg.get<LitTint>(e)) t->light = light;
        else reg.add<LitTint>(e, {light});
    }
}

void Bench::ensureMeshes(Renderer& r) {
    if (for_ != &r) { // a new renderer: the old handles mean nothing to it
        grid_ = marker_ = box_ = frame_ = ring_ = cylinder_ = cross_ = 0, white_ = target_ = low_ = 0, lowSize_ = {0, 0}, shown_.targetSize = {0, 0}, gridCellsMade_ = 0;
        for_ = &r;
    }
    if (!white_) {
        const std::uint8_t px[4] = {255, 255, 255, 255};
        white_ = r.createTexture(1, 1, px);
    }
    if (!grid_ || gridCellsMade_ != gridCells) {
        if (grid_) r.destroyMesh(grid_);
        grid_ = r.createMesh(gridLines(gridCells, kBenchCell));
        gridCellsMade_ = gridCells;
    }
    if (!marker_) marker_ = r.createMesh(markerLines());
    if (!box_) box_ = r.createMesh(boxLines());
    if (!frame_) frame_ = r.createMesh(frameLines());
    if (!ring_) ring_ = r.createMesh(ringLines());
    if (!cylinder_) cylinder_ = r.createMesh(cylinderLines());
    if (!cross_) cross_ = r.createMesh(crossLines());
}

// The picked components' shapes (component_shapes.h) on `shapesEntity`, in its space: where it is in
// the world and the way it faces (no scale or tilt: colliders stay upright).
void Bench::drawShapes(Renderer& r, const Scene& own, const Camera& cam) {
    shown_.shapes = 0;
    if (shapesEntity == kNoEntity || shapesComponents.empty() || !own.registry.alive(shapesEntity)) return;
    glm::mat4 m = worldTransform(own, shapesEntity);
    for (int c = 0; c < 3; ++c) {
        const float len = glm::length(glm::vec3(m[c]));
        if (len > 0.0f) m[c] /= len;
    }
    for (const ShapesOf& c : componentShapesOf(own.registry, shapesEntity)) {
        if (std::ranges::find(shapesComponents, c.name) == shapesComponents.end()) continue;
        shown_.shapes += static_cast<int>(c.shapes.size());
        for (const ComponentShape& sh : c.shapes) switch (sh.kind) {
            case ComponentShape::Kind::Box: drawBox(r, m, sh.a, sh.b, sh.colour); break;
            case ComponentShape::Kind::Cylinder:
                r.world().drawMesh(cylinder_, white_, glm::scale(glm::translate(m, sh.a), {sh.radius, std::max(sh.height, 0.001f), sh.radius}), sh.colour);
                break;
            case ComponentShape::Kind::Ring:
                r.world().drawMesh(ring_, white_, glm::scale(glm::translate(m, sh.a), {sh.radius, 1.0f, sh.radius}), sh.colour);
                break;
            case ComponentShape::Kind::Point: {
                const glm::vec3 at(m * glm::vec4(sh.a, 1.0f));
                const float size = kFramePixels * 0.4f * metresPerPixel(cam, at, viewSize_.y);
                r.world().drawMesh(cross_, white_, glm::scale(glm::translate(m, sh.a), glm::vec3(size)), sh.colour);
                break;
            }
        }
    }
}

void Bench::drawBox(Renderer& r, const glm::mat4& m, glm::vec3 lo, glm::vec3 hi, glm::vec4 colour) const {
    if (!box_) return;
    const glm::vec3 centre = (lo + hi) * 0.5f, extent = hi - lo + glm::vec3(0.02f);
    r.world().drawMesh(box_, white_, glm::scale(glm::translate(m, centre), extent), colour);
}

void Bench::drawPoints(Renderer& r, const Camera& cam) const {
    if (!points) return;
    for (int i = 0; i < static_cast<int>(points->size()); ++i) {
        const glm::mat4 w = pointWorld(pointsSpace, (*points)[static_cast<std::size_t>(i)]);
        const float size = kFramePixels * metresPerPixel(cam, glm::vec3(w[3]), viewSize_.y);
        const glm::vec4 tint = i == selectedPoint ? glm::vec4(1.6f, 1.6f, 1.6f, 1.0f) : glm::vec4(1.0f);
        r.world().drawMesh(frame_, white_, glm::scale(w, glm::vec3(size)), tint);
    }
}

int Bench::pickPoint(const ViewRay& ray, const Camera& cam, float shownHeight) const {
    if (!points) return -1;
    int best = -1;
    float bestD = kPickPixels;
    for (int i = 0; i < static_cast<int>(points->size()); ++i) {
        const glm::vec3 p(pointWorld(pointsSpace, (*points)[static_cast<std::size_t>(i)])[3]);
        const float t = glm::dot(p - ray.origin, ray.dir);
        if (t < 0.0f) continue;
        const float d = glm::length(ray.origin + ray.dir * t - p) / metresPerPixel(cam, p, shownHeight); // in window pixels
        if (d < bestD) bestD = d, best = i;
    }
    return best;
}

// The tools' lines, always at the window's resolution: the picked component's shapes, the points and
// the markers.
void Bench::drawHelpers(Renderer& r, const Scene& own, const Camera& cam) {
    drawShapes(r, own, cam);
    drawPoints(r, cam);
    if (view.markers) r.world().drawMesh(marker_, white_, glm::mat4(1.0f));
}

void Bench::render(Renderer& r, Scene* game) {
    BenchView& v = view;
    ensureMeshes(r);
    // The game's pixel camera (engine core: pixel_camera.h), while a pixel game runs: its texels, snap
    // and upscale draw Game pixels as the game draws its world. Without one, the defaults (64 a metre).
    const pixelcam::PixelCamera* pc = pixelcam::PixelCamera::attached();
    shown_.gameCamera = pc != nullptr;
    if (v.matchGame) { // the game camera's angles and the metres it shows: the same texels on screen as in play
        v.matchGame = false;
        // The game's resolution: zoom 0 of its pixel camera (baseHeight lines, 270 by default), not the
        // zoom the camera runs at now (a tab's preview game sits at its own, zoomed in: few lines).
        const pixelcam::ZoomConfig config = pc ? pc->config() : pixelcam::ZoomConfig{};
        v.isoPitchDeg = -30.0f, v.orthoHeight = config.baseHeight / config.texelsPerMetre;
        if (pc && pc->orthoHeight() > 0.0f) { // its angles
            v.isoPitchDeg = glm::degrees(pc->unsnapped().pitch);
            v.yaw = pc->unsnapped().yaw;
        } else if (game && game->drawnCamera.ortho) {
            v.isoPitchDeg = glm::degrees(game->drawnCamera.pitch);
        }
        v.iso = v.gamePixels = true;
    }
    const auto subViewport = [&](TextureHandle& tex, glm::ivec2& had, glm::ivec2 size) {
        size = glm::clamp(size, glm::ivec2(16), glm::ivec2(4096));
        if (size == had && tex) return;
        if (tex) r.destroyTexture(tex);
        tex = r.createSubViewport(size.x, size.y), had = size;
    };
    subViewport(target_, shown_.targetSize, glm::ivec2(glm::ceil(viewSize_)));
    // The pixel way unless everything is sharp (the toolbar's Grid / Subject toggles).
    shown_.pixels = v.iso && v.gamePixels && (!v.characterHigh || (v.grid && !v.gridHigh));
    shown_.upscaled = false;
    Camera cam = viewCamera(v);
    const Camera fullCam = cam; // the window's resolution: what the upscaled pixel picture shows
    TextureHandle into = target_;
    if (shown_.pixels) { // the pixel way: the world's texels, snapped, then upscaled into the view as the game's blit
        const float aspect = viewSize_.x / std::max(viewSize_.y, 1.0f);
        shown_.pixelView = pixelcam::pixelView(cam, aspect, space_, pc ? pc->config() : pixelcam::ZoomConfig{}, pc ? pc->resScale() : 1.0f,
                                               pc ? pc->snapOn() : true, pc ? pc->shiftOn() : true);
        shown_.upscale = pc ? pc->upscale() : Upscale::SmoothPixel;
        subViewport(low_, lowSize_, shown_.pixelView.internal);
        cam = shown_.pixelView.camera;
        cam.nearPlane = 0.1f, cam.farPlane = 400.0f;
        into = low_;
    }
    Scene& own = scene(r);
    if (hooks.beforeDraw) hooks.beforeDraw(r, own, game, cam);
    if (!into) return;
    applyLight(r, own);
    // The drift: the scene's roots slid along x for this render (their Transform and PrevPose), put back after.
    if (v.drift) driftTime_ = std::fmod(driftTime_ + ImGui::GetIO().DeltaTime, kDriftPeriod);
    else driftTime_ = 0.0f;
    const float phase = driftTime_ / kDriftPeriod; // 0..1: out, then back
    shown_.drift = kDriftDistance * (phase < 0.5f ? phase * 2.0f : 2.0f - phase * 2.0f);
    std::vector<EntityId> roots;
    if (shown_.drift != 0.0f)
        own.registry.each<Transform>([&](EntityId e, Transform&) {
            const SceneNode* n = own.registry.get<SceneNode>(e);
            if (!n || n->parent == kNoEntity) roots.push_back(e);
        });
    const auto slide = [&](float by) {
        for (EntityId e : roots) {
            if (Transform* t = own.registry.get<Transform>(e)) t->position.x += by;
            if (PrevPose* p = own.registry.get<PrevPose>(e)) p->position.x += by;
        }
    };
    slide(shown_.drift);
    const WorldLight gameLight = game ? game->world.view.light : WorldLight{};
    struct Restore { // the frame's world light back, and the drift undone, whatever path the render takes
        Renderer& r;
        WorldLight light;
        std::function<void()> undo;
        ~Restore() {
            r.setWorldLight(light);
            undo();
        }
    } restore{r, gameLight, [&] { slide(-shown_.drift); }};
    if (!shown_.pixels) { // one pass at the window's resolution
        own.drawSnap = nullptr; // sharp: nothing on texels
        if (!r.beginSubViewport(into, kBackground)) return;
        r.setCamera(cam);
        r.setFog({});
        if (v.grid) r.world().drawMesh(grid_, white_, glm::mat4(1.0f));
        renderSystem(own, r, ImGui::GetTime());
        if (hooks.drawOver) hooks.drawOver(r, own, game, cam);
        drawHelpers(r, own, cam);
        r.endSubViewport();
        ++shown_.renders;
        return;
    }
    // The pixel way: what is on the game's texels into the low frame, upscaled into the view (over the
    // grid when the grid is at the window's resolution: the low frame is then cleared see-through),
    // then what is at the window's resolution over it.
    // Things drawn on the texels snap to them as in the game (drawSnap: sprites and models, the pixel
    // camera's snapPoint): the bench's own snap space and texel.
    const float texel = shown_.pixelView.texel;
    own.drawSnap = [this, texel](const glm::vec3& p) { return pixelcam::snapPointToTexels(space_, p, texel); };
    const bool gridLow = v.grid && !v.gridHigh, gridHigh = v.grid && v.gridHigh;
    if (!r.beginSubViewport(into, gridHigh ? glm::vec4(0.0f) : kBackground)) return;
    r.setCamera(cam);
    r.setFog({});
    if (gridLow) r.world().drawMesh(grid_, white_, glm::mat4(1.0f));
    if (!v.characterHigh) renderSystem(own, r, ImGui::GetTime());
    if (hooks.drawOver) hooks.drawOver(r, own, game, cam);
    r.endSubViewport();
    if (gridHigh && r.beginSubViewport(target_, kBackground)) {
        r.setCamera(fullCam);
        r.setFog({});
        r.world().drawMesh(grid_, white_, glm::mat4(1.0f));
        r.endSubViewport();
    }
    // The source rect is in the low frame's pixels; it is clamped to 4096 like the frame, so scale it.
    glm::vec4 src = shown_.pixelView.source;
    const glm::vec2 k = glm::vec2(lowSize_) / glm::vec2(glm::max(shown_.pixelView.internal, glm::ivec2(1)));
    src *= glm::vec4(k, k);
    shown_.upscaled = r.upscaleSubViewport(low_, src, shown_.upscale, target_, gridHigh);
    if (r.beginSubViewport(target_, kBackground, true)) {
        r.setCamera(fullCam);
        r.setFog({});
        own.drawSnap = nullptr; // the sharp pass: off the texels
        if (v.characterHigh) renderSystem(own, r, ImGui::GetTime());
        drawHelpers(r, own, fullCam);
        r.endSubViewport();
    }
    ++shown_.renders;
}

void Bench::viewPanel(Renderer* r, const char* id) {
    BenchView& v = view;
    ImGui::PushID(id);
    // The toolbar.
    if (ImGui::RadioButton("Perspective", !v.iso)) v.iso = false;
    ImGui::SameLine();
    if (ImGui::RadioButton("Isometric", v.iso)) v.iso = true;
    if (v.iso) {
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5.0f);
        ImGui::DragFloat("##pitch", &v.isoPitchDeg, 0.5f, -90.0f, -5.0f, "pitch %.0f");
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) v.matchGame = true;
        ImGui::SetItemTooltip("The view's pitch. Right click: back to the game camera (its pitch and turn, at the game's resolution: zoom 0)");
        ImGui::SameLine();
        if (ImGui::SmallButton("<")) v.yaw = snapIsoYaw(v.yaw) + glm::radians(45.0f);
        ImGui::SameLine();
        if (ImGui::SmallButton(">")) v.yaw = snapIsoYaw(v.yaw) - glm::radians(45.0f);
        ImGui::SetItemTooltip("Turn the view 45 degrees");
    }
    // Small toggles: lit when on.
    const auto toggle = [](const char* label, bool& on, const char* tip) {
        ImGui::SameLine();
        if (on) ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        const bool clicked = ImGui::SmallButton(label);
        if (on) ImGui::PopStyleColor();
        if (clicked) on = !on;
        ImGui::SetItemTooltip("%s", tip);
    };
    toggle("Grid", v.grid, "The grid and its axis lines (x red, z blue): off to see what sits on them");
    toggle("Markers", v.markers, "The pivot (the origin) and the front: the arrow along -z");
    toggle("Drift", v.drift, "The subject slides 10 cm along x and back, very slowly (40 s a round trip): watch how it lands on the "
                             "texels as it moves (a 3D model re-rasterises; a sprite steps a texel at a time)");
    toggle("Light", v.lit, "Lit as the preview level lights it (test_box: dim ambient and a low sun): models shade by their faces, "
                           "sprites take the light where they stand. Off: flat, every colour as made");
    if (v.iso) { // the pixel way: what is drawn sharp, what on the game's texels
        v.gamePixels = true;
        toggle(v.gridHigh ? "Grid: sharp" : "Grid: texels", v.gridHigh,
               "The grid at the window's resolution (sharp, lit) or on the game's texels as the game draws its world");
        toggle(v.characterHigh ? "Subject: sharp" : "Subject: texels", v.characterHigh,
               "The subject (the agent, the gun) at the window's resolution (sharp, lit) or on the game's texels as in play");
    }
    if (hooks.toolbar) hooks.toolbar();
    ImGui::SameLine();
    if (ImGui::Button("Reset view")) {
        const BenchView fresh;
        v.yaw = fresh.yaw, v.pitch = fresh.pitch, v.distance = fresh.distance, v.orthoHeight = fresh.orthoHeight, v.target = fresh.target;
    }
    const float extent = gridCells * kBenchCell;
    const Shown& sh = shown_;
    if (sh.pixels)
        ImGui::TextDisabled("grid %.2f x %.2f m | %.0f x %.0f texels of %.1f mm (%s), each %.2f px, %s%s", extent, extent, sh.pixelView.shown.x,
                            sh.pixelView.shown.y, sh.pixelView.texel * 1000.0f, sh.gameCamera ? "the game's pixel camera" : "defaults: no pixel camera running",
                            viewSize_.y / std::max(sh.pixelView.shown.y, 1.0f), sh.upscale == Upscale::SmoothPixel ? "smooth pixel" : "nearest",
                            sh.upscaled ? "" : " (shown unfiltered)");
    else ImGui::TextDisabled("grid %.2f x %.2f m, rendered %d x %d", extent, extent, sh.targetSize.x, sh.targetSize.y);
    if (v.drift) { // where the slide is: millimetres, and texels when on them
        ImGui::SameLine();
        if (sh.pixels) ImGui::TextDisabled("| drift x +%.1f mm (%.2f texels)", sh.drift * 1000.0f, sh.drift / std::max(sh.pixelView.texel, 1e-6f));
        else ImGui::TextDisabled("| drift x +%.1f mm", sh.drift * 1000.0f);
        editor::keepFramesComing(); // it moves on its own: no idling for input
    }

    // The picture, and the mouse on it.
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    viewSize_ = {std::max(64.0f, avail.x), std::max(64.0f, avail.y)};
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##view", ImVec2(viewSize_.x, viewSize_.y), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    const ImVec2 size(static_cast<float>(sh.targetSize.x), static_cast<float>(sh.targetSize.y));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (r && target_ && sh.renders > 0) {
        if (sh.pixels && !sh.upscaled && low_) { // no upscale pass (another backend): the shown part of the low frame, nearest
            const glm::vec4 src = sh.pixelView.source;
            const glm::vec2 frame(glm::max(sh.pixelView.internal, glm::ivec2(1)));
            r->imguiNearest(dl, true);
            dl->AddImage(static_cast<ImTextureID>(r->imguiTexture(low_)), at, {at.x + size.x, at.y + size.y}, {src.x / frame.x, 1.0f - src.y / frame.y},
                         {(src.x + src.z) / frame.x, 1.0f - (src.y + src.w) / frame.y});
            r->imguiNearest(dl, false);
        } else {
            dl->AddImage(static_cast<ImTextureID>(r->imguiTexture(target_)), at, {at.x + size.x, at.y + size.y}, {0, 1}, {1, 0});
        }
    }
    if (size.x <= 0.0f || size.y <= 0.0f) return ImGui::PopID();

    const ImGuiIO& io = ImGui::GetIO();
    const Camera cam = sh.pixels ? sh.pixelView.window : viewCamera(v); // the pixel way: the shown part, unsnapped
    const auto rayAt = [&](ImVec2 mouse) {
        const glm::vec2 uv((mouse.x - at.x) / size.x, (mouse.y - at.y) / size.y);
        return cameraRay(cam, uv, size.x / std::max(size.y, 1.0f));
    };
    const auto changed = [&] {
        if (hooks.changed) hooks.changed();
    };
    if (ImGui::IsItemActivated() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        const ViewRay ray = rayAt(io.MousePos);
        moved_ = false, dragging_ = -1, draggingPoint_ = -1;
        // Points first: they are small and sit on things.
        if (const int i = pickPoint(ray, cam, size.y); i >= 0) {
            selectedPoint = draggingPoint_ = i;
            const glm::vec3 p(pointWorld(pointsSpace, (*points)[static_cast<std::size_t>(i)])[3]);
            if (const std::optional<glm::vec3> g = groundPoint(ray, p.y)) grab_ = p - *g;
            else draggingPoint_ = -1;
        }
        if (draggingPoint_ < 0 && hooks.pick) {
            dragging_ = hooks.pick(ray);
            if (dragging_ >= 0) selectedPoint = -1;
            if (hooks.picked && dragging_ >= 0) hooks.picked(dragging_);
            const glm::vec3* pos = dragging_ >= 0 && hooks.movable ? hooks.movable(dragging_) : nullptr;
            if (pos) {
                if (const std::optional<glm::vec3> g = groundPoint(ray, pos->y)) grab_ = *pos - *g;
                else dragging_ = -1; // looking along the plane: orbit instead
            } else {
                dragging_ = -1;
            }
        }
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left) && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        if (draggingPoint_ >= 0 && points && draggingPoint_ < static_cast<int>(points->size())) { // a point over the plane at its height, free
            BenchPoint& p = (*points)[static_cast<std::size_t>(draggingPoint_)];
            const glm::vec3 world(pointWorld(pointsSpace, p)[3]);
            if (const std::optional<glm::vec3> g = groundPoint(rayAt(io.MousePos), world.y)) {
                const glm::vec3 want = *g + grab_;
                const glm::vec3 local(glm::inverse(pointsSpace) * glm::vec4(want, 1.0f));
                if (local != p.position) p.position = local, changed();
            }
        } else if (glm::vec3* pos = dragging_ >= 0 && hooks.movable ? hooks.movable(dragging_) : nullptr) { // the tab's thing, snapped
            if (const std::optional<glm::vec3> g = groundPoint(rayAt(io.MousePos), pos->y)) {
                const glm::vec3 want = *g + grab_;
                const float x = snapped(want.x, snap), z = snapped(want.z, snap);
                if (x != pos->x || z != pos->z) pos->x = x, pos->z = z, changed();
            }
        } else { // orbits
            v.yaw -= io.MouseDelta.x * 0.01f;
            if (!v.iso) v.pitch = std::clamp(v.pitch - io.MouseDelta.y * 0.01f, -1.5f, 1.5f);
        }
        moved_ = true;
    }
    if (ImGui::IsItemDeactivated() && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (!moved_ && dragging_ < 0 && draggingPoint_ < 0) { // a click on nothing
            selectedPoint = -1;
            if (hooks.picked && (!hooks.pick || hooks.pick(rayAt(io.MousePos)) < 0)) hooks.picked(-1);
        }
        if (v.iso) v.yaw = snapIsoYaw(v.yaw); // an orbit ends on the 45 degree step it shows
        dragging_ = draggingPoint_ = -1;
    }
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Middle)) { // pans
        const float perPixel = (v.iso ? cam.orthoHeight : 2.0f * v.distance * std::tan(kFovY * 0.5f)) / size.y;
        v.target += (-cam.right() * io.MouseDelta.x + cam.up() * io.MouseDelta.y) * perPixel;
    }
    if (ImGui::IsItemHovered()) {
        if (io.MouseWheel != 0.0f) {
            const float f = std::pow(0.88f, io.MouseWheel);
            if (v.iso) v.orthoHeight = std::clamp(v.orthoHeight * f, 0.05f, 400.0f);
            else v.distance = std::clamp(v.distance * f, 0.05f, 400.0f);
        }
        if (hooks.keys) hooks.keys();
    }
    ImGui::PopID();
}

std::string Bench::hint() { return "drag to orbit, drag a thing or a point to move it, wheel zooms, middle drag pans"; }

} // namespace dangine
