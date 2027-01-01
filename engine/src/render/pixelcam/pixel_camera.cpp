#include <dangine/pixelcam/pixel_camera.h>

#include <dangine/app.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/renderer.h>

#include <algorithm>
#include <utility>
#include <cmath>
#include <cstdint>
#include <exception>
#include <string>
#include <format>
#include <initializer_list>
#include <unordered_set>
#include <vector>

namespace dangine::pixelcam {
namespace {

PixelCamera* g_attached = nullptr; // what pc_peak_reset and the watches read

// The frame's shape is held to this range (width / height): 1:4 tall to 4:1 wide covers every real
// window and panel, 32:9 included.
constexpr float kMinAspect = 0.25f;
constexpr float kMaxAspect = 4.0f;

constexpr std::initializer_list<const char*> kWatches = {
    "pc_active", "pc_zoom", "pc_internal_w", "pc_internal_h", "pc_shown_w", "pc_shown_h", "pc_ortho_h", "pc_texel_err_x", "pc_texel_err_y",
    "pc_texel_err_peak", "pc_snap", "pc_upscale", "pc_capacity_w", "pc_capacity_h", "pc_target_allocs",
    "pc_src_x", "pc_src_y", "pc_src_w", "pc_src_h", "pc_canvas_w", "pc_canvas_h", "pc_target_sx", "pc_target_sy",
    "pc_proj_x", "pc_proj_y", "pc_proj_ok", "pc_probe_colours", "pc_probe_hash"};

// A point on the screen canvas through the unsnapped camera: x or y (axis), or 1/0 in front (axis 2).
double screenCoord(const PixelCamera& c, const glm::vec3& world, int axis) {
    glm::vec2 p(0.0f);
    const bool ok = c.toScreen(world, p);
    return axis == 2 ? (ok ? 1.0 : 0.0) : static_cast<double>(axis == 0 ? p.x : p.y);
}

} // namespace

PixelCamera::~PixelCamera() { detach(); }

void PixelCamera::attach(Renderer& renderer, const ZoomConfig& config) {
    detach();
    renderer_ = &renderer;
    config_ = config;
    g_attached = this;
    active_ = true, viewed_ = false, skipped_ = false; // in charge from its first frame (no engine-sized frame after loading)
    CVarRegistry& r = cvars();
    zoomTarget_ = r.add("pc_zoom", "0", "pixel camera zoom level: the view is 270 x 2^zoom lines high (more show more world; past the resolution cap the texels grow)");
    zoomSpeed_ = r.add("pc_zoom_speed", "18", "pixel camera zoom: how fast it closes on pc_zoom (1/s; 18: most of the way in 0.1 s; 0: at once)");
    zoomStep_ = r.add("pc_zoom_step", "0.1", "pixel camera zoom: levels per wheel notch (0.1: ten notches to double the view)");
    resScale_ = r.add("pc_res_scale", "1", "pixel camera pixel density: the internal resolution x this, the view the same (0.25..2; below 1 chunkier texels)");
    snapOn_ = r.add("pc_snap", "1", "pixel camera: snap to whole texels and hide the snap with a sub-pixel blit shift");
    shiftOn_ = r.add("pc_shift", "1", "pixel camera: with pc_snap, shift the blit by the snap's remainder (1: the world glides; 0: it steps a texel at a time and what the camera follows stands still)");
    upscale_ = r.add("pc_upscale", "1", "pixel camera upscale: 0 nearest, 1 smooth pixel (hard texels, antialiased edges)");
    uiHeight_ = r.add("pc_ui_height", "360", "pixel camera screen layer (HUD after the upscale): canvas height in UI pixels");
    range_ = {config_.zoomMin, config_.zoomMax};
    zoom_ = std::clamp(zoomTarget_->asFloat(), range_.x, range_.y);

    const auto pc = [](auto get) {
        return [get]() -> double { return g_attached ? static_cast<double>(get(*g_attached)) : 0.0; };
    };
    watch("pc_active", pc([](PixelCamera& c) { return c.active_ ? 1 : 0; }), "the pixel camera sized this frame (in play)");
    watch("pc_zoom", pc([](PixelCamera& c) { return c.zoom_; }), "pixel camera zoom level now (moves toward pc_zoom)");
    watch("pc_internal_w", pc([](PixelCamera& c) { return c.internal_.x; }), "pixel camera internal resolution: width in texels");
    watch("pc_internal_h", pc([](PixelCamera& c) { return c.internal_.y; }), "pixel camera internal resolution: height in texels");
    watch("pc_shown_w", pc([](PixelCamera& c) { return c.shown_.x; }), "pixel camera: texels the window shows, across (fractional: the zoom)");
    watch("pc_shown_h", pc([](PixelCamera& c) { return c.shown_.y; }), "pixel camera: texels the window shows, down");
    watch("pc_ortho_h", pc([](PixelCamera& c) { return c.orthoHeight_; }), "metres the pixel camera shows vertically");
    watch("pc_texel_err_x", pc([](PixelCamera& c) { return c.snap_.texelError.x; }), "pixel camera snap error, screen texels right (-0.5..0.5)");
    watch("pc_texel_err_y", pc([](PixelCamera& c) { return c.snap_.texelError.y; }), "pixel camera snap error, screen texels down (-0.5..0.5)");
    watch("pc_texel_err_peak", pc([](PixelCamera& c) { return c.errPeak_; }), "largest |texel error| since pc_peak_reset");
    watch("pc_snap", pc([](PixelCamera& c) { return c.snapping_ ? 1 : 0; }), "the pixel camera snapped this frame (zooming too; off with pc_snap 0)");
    watch("pc_shift", pc([](PixelCamera& c) { return c.shifting_ ? 1 : 0; }), "the blit was shifted by the snap's remainder this frame (pc_shift)");
    watch("pc_upscale", pc([](PixelCamera& c) { return c.renderer_->mainSubViewport().upscale == Upscale::SmoothPixel ? 1 : 0; }),
          "the filter the frame on screen was upscaled with: 0 nearest, 1 smooth pixel (pc_upscale, in play)");
    watch("pc_capacity_w", pc([](PixelCamera& c) { return c.renderer_->targetCapacity().x; }), "low-res target storage width");
    watch("pc_capacity_h", pc([](PixelCamera& c) { return c.renderer_->targetCapacity().y; }), "low-res target storage height");
    watch("pc_target_allocs", pc([](PixelCamera& c) {
              return c.allocBase_ < 0 ? 0LL : static_cast<long long>(c.renderer_->targetAllocations()) - c.allocBase_;
          }), "times the low-res target was allocated since the pixel camera reserved it (1: only that once, never on zoom)");
    watch("pc_src_x", pc([](PixelCamera& c) { return c.source_.x; }), "blit source (the sub-rectangle shown): left, frame pixels");
    watch("pc_src_y", pc([](PixelCamera& c) { return c.source_.y; }), "blit source: top, frame pixels");
    watch("pc_src_w", pc([](PixelCamera& c) { return c.source_.z; }), "blit source: width (the internal width less the border)");
    watch("pc_src_h", pc([](PixelCamera& c) { return c.source_.w; }), "blit source: height");
    watch("pc_canvas_w", pc([](PixelCamera& c) { return c.canvas_.x; }), "screen layer canvas width");
    watch("pc_canvas_h", pc([](PixelCamera& c) { return c.canvas_.y; }), "screen layer canvas height (pc_ui_height)");
    watch("pc_target_sx", pc([](PixelCamera& c) { return screenCoord(c, c.target_, 0); }), "what the camera looks at, on the screen canvas: x (the canvas centre)");
    watch("pc_target_sy", pc([](PixelCamera& c) { return screenCoord(c, c.target_, 1); }), "what the camera looks at, on the screen canvas: y");
    watch("pc_proj_x", pc([](PixelCamera& c) { return screenCoord(c, c.probePoint_, 0); }), "pc_project's world point on the screen canvas: x");
    watch("pc_proj_y", pc([](PixelCamera& c) { return screenCoord(c, c.probePoint_, 1); }), "pc_project's world point on the screen canvas: y");
    watch("pc_proj_ok", pc([](PixelCamera& c) { return screenCoord(c, c.probePoint_, 2); }), "pc_project's point is in front of the camera");
    watch("pc_probe_colours", pc([](PixelCamera& c) { c.takeProbe(); return c.probeColours_; }),
          "pc_probe: distinct colours in the lower middle of the shown picture (nearest: the texture's few; smooth pixel: many blends)");
    watch("pc_probe_hash", pc([](PixelCamera& c) { c.takeProbe(); return c.probeHash_; }), "pc_probe: FNV-1a hash of that region's pixels");
    console().addCommand("pc_project", "pc_project x y z: the world point pc_proj_x / pc_proj_y project onto the screen canvas",
                         [](const Console::Args& a, std::string& out) {
        if (!g_attached || a.size() < 4) { out = "usage: pc_project x y z"; return; }
        try {
            g_attached->probePoint_ = {std::stof(a[1]), std::stof(a[2]), std::stof(a[3])};
        } catch (const std::exception&) {
            out = "usage: pc_project x y z (numbers)";
            return;
        }
        glm::vec2 p(0.0f);
        const bool ok = g_attached->toScreen(g_attached->probePoint_, p);
        out = std::format("({}, {}) on the screen canvas{}", p.x, p.y, ok ? "" : " (behind the camera)");
    });
    console().addCommand("pc_probe", "pixel camera: read the next presented frame back and count its colours (pc_probe_colours, pc_probe_hash)",
                         [](const Console::Args&, std::string& out) {
        if (!g_attached) return;
        g_attached->renderer_->requestWindowRead();
        g_attached->probePending_ = true;
        g_attached->probeColours_ = g_attached->probeHash_ = 0.0;
        out = "probing the next frame";
    });
    console().addCommand("pc_peak_reset", "pixel camera: reset pc_texel_err_peak", [](const Console::Args&, std::string& out) {
        if (g_attached) g_attached->errPeak_ = 0.0f;
        out = "pc_texel_err_peak reset";
    });

    setFrameSizeHook([this](glm::ivec2 engineSize, glm::vec2 area) {
        // Only frames the game draws through view(): the editor's are the engine's. A frame that drew no
        // world (skipFrame) leaves it as it was.
        if (!std::exchange(skipped_, false) || viewed_) active_ = viewed_;
        viewed_ = false;
        if (!active_) return engineSize;
        // The area's shape, kept sane: while a window or a docked view is being laid out it can be a
        // sliver (4096 x 768 was seen in the editor), and the frame would follow it.
        const float aspect = std::clamp(area.x > 0.0f && area.y > 0.0f ? area.x / area.y
                                                                       : static_cast<float>(engineSize.x) / static_cast<float>(std::max(engineSize.y, 1)),
                                        kMinAspect, kMaxAspect);
        const glm::ivec2 cap = zoomCapacity(aspect, config_);
        if (allocBase_ < 0) allocBase_ = static_cast<long long>(renderer_->targetAllocations());
        renderer_->reserveTarget(cap.x, cap.y); // allocated once, at the largest zoom-out
        // A viewport's own camera (the studio's iso view): the zoom level its ortho height would be in
        // the game, so its texels are the game's (texelsPerMetre, then the resolution cap).
        const float zoom = sizedBy_ > 0.0f ? std::log2(sizedBy_ * config_.texelsPerMetre / std::max(config_.baseHeight, 1.0f)) : zoom_;
        const ZoomSize zs = zoomSize(zoom, aspect, config_, resScale_->asFloat());
        hookInternal_ = zs.internal;
        hookShown_ = zs.shown;
        hookTexelsPerMetre_ = zs.texelsPerMetre;
        return zs.internal;
    });
}

void PixelCamera::skipFrame() {
    if (g_attached) g_attached->skipped_ = true;
}

void PixelCamera::detach() {
    if (!renderer_) return;
    setFrameSizeHook({});
    renderer_->setMainSubViewport({}); // the next state (a 2D menu) shows its whole frame
    renderer_->setScreenCanvas({0.0f, 0.0f});
    for (const char* name : kWatches) unwatch(name);
    if (g_attached == this) g_attached = nullptr;
    renderer_ = nullptr;
}

void PixelCamera::update(float dt) {
    if (!zoomTarget_) return;
    const float target = std::clamp(zoomTarget_->asFloat(), range_.x, range_.y);
    const float rate = std::max(zoomSpeed_->asFloat(), 0.0f);
    zooming_ = zoom_ != target;
    // Closes on the target fast (a wheel notch lands in a few frames), then lands on it exactly.
    if (rate <= 0.0f || std::abs(target - zoom_) < 0.005f) zoom_ = target;
    else zoom_ += (target - zoom_) * (1.0f - std::exp(-rate * dt));
}

Camera PixelCamera::view(const glm::vec3& target, float yaw, float pitch, float distance) {
    if (!renderer_) return {};
    viewed_ = true;
    internal_ = {renderer_->targetWidth(), renderer_->targetHeight()};
    // The texels shown: the zoom's, as the frame was sized for it (a frame sized otherwise: all but the margin).
    shown_ = internal_ == hookInternal_ ? hookShown_ : glm::vec2(internal_ - 2 * kBorder);
    const float texelsPerMetre = internal_ == hookInternal_ ? hookTexelsPerMetre_ : config_.texelsPerMetre * std::max(resScale_->asFloat(), 0.01f);
    orthoHeight_ = shown_.y / texelsPerMetre;
    sizedBy_ = 0.0f;

    Camera cam;
    cam.ortho = true;
    cam.orthoHeight = static_cast<float>(internal_.y) / texelsPerMetre; // the whole frame: every texel 1/64 m (below the cap)
    cam.yaw = yaw;
    cam.pitch = pitch;
    cam.farPlane = distance * 2.0f + 100.0f;
    cam.nearPlane = -cam.farPlane; // ortho: behind the eye too (a level wider than the distance is not cut)
    cam.position = target - cam.forward() * distance;
    return finish(cam, target);
}

Camera PixelCamera::viewFrom(const Camera& camera) {
    if (!renderer_) return camera;
    viewed_ = true;
    internal_ = {renderer_->targetWidth(), renderer_->targetHeight()};
    Camera cam = camera;
    cam.ortho = true;
    sizedBy_ = std::max(cam.orthoHeight, 0.01f); // the frame-size hook sizes the next frame by it
    if (internal_ == hookInternal_) { // sized for it: the game's texels, the camera's height shown
        shown_ = hookShown_;
        cam.orthoHeight = static_cast<float>(internal_.y) / hookTexelsPerMetre_;
    } else {
        shown_ = glm::vec2(internal_ - 2 * kBorder);
    }
    orthoHeight_ = cam.orthoHeight * shown_.y / static_cast<float>(std::max(internal_.y, 1));
    return finish(cam, cam.position + cam.forward() * 40.0f);
}

Camera PixelCamera::finish(const Camera& cam, const glm::vec3& target) {
    unsnapped_ = cam;

    // Snap in the camera's plane (the space restarts when it turns). Zooming too: the texels keep
    // their size and the frame's centre stays on a texel edge, so the grid holds while the view grows.
    texel_ = cam.orthoHeight / static_cast<float>(std::max(internal_.y, 1));
    snap_ = snapToTexels(space_, cam, texel_);
    snapping_ = snapOn_->asBool();
    if (!snapping_) snap_.position = cam.position, snap_.error = {}, snap_.texelError = {};
    errPeak_ = std::max({errPeak_, std::abs(snap_.texelError.x), std::abs(snap_.texelError.y)});
    target_ = target;
    takeProbe();

    // The main sub-viewport's settings: the zoom's sub-rectangle, shifted by the snap's remainder, and the upscale.
    MainSubViewport main;
    shifting_ = snapping_ && shiftOn_->asBool();
    main.shown = source_ = blitSource(internal_, shown_, shifting_ ? snap_.texelError : glm::vec2(0.0f));
    main.upscale = upscale_->asInt() == 1 ? Upscale::SmoothPixel : Upscale::Nearest;
    renderer_->setMainSubViewport(main);
    canvas_ = screenCanvasFor(shown_, std::max(uiHeight_->asFloat(), 1.0f));
    renderer_->setScreenCanvas(canvas_);

    Camera drawn = cam;
    drawn.position = snap_.position;
    return drawn;
}

void PixelCamera::takeProbe() {
    if (!probePending_ || !renderer_) return;
    int w = 0, h = 0;
    std::vector<std::uint8_t> rgba;
    if (!renderer_->takeWindowRead(w, h, rgba)) return;
    probePending_ = false;
    // The lower middle of the shown picture: clear of the HUD's corners, the marker and any banner.
    const ScreenRect pic = sceneRect();
    const int x0 = std::clamp(static_cast<int>(pic.x + pic.w * 0.1f), 0, w), x1 = std::clamp(static_cast<int>(pic.x + pic.w * 0.9f), 0, w);
    const int y0 = std::clamp(static_cast<int>(pic.y + pic.h * 0.6f), 0, h), y1 = std::clamp(static_cast<int>(pic.y + pic.h * 0.9f), 0, h);
    std::unordered_set<std::uint32_t> colours;
    std::uint32_t hash = 2166136261u;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const std::uint8_t* px = &rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4];
            colours.insert(static_cast<std::uint32_t>(px[0]) | static_cast<std::uint32_t>(px[1]) << 8 | static_cast<std::uint32_t>(px[2]) << 16);
            for (int k = 0; k < 3; ++k) hash = (hash ^ px[k]) * 16777619u;
        }
    }
    probeColours_ = static_cast<double>(colours.size());
    probeHash_ = static_cast<double>(hash);
}

bool PixelCamera::toScreen(const glm::vec3& world, glm::vec2& out) const {
    return projectToScreen(unsnapped_, internal_, shown_, canvas_, world, out);
}

ScreenAnchor PixelCamera::anchor(const glm::vec3& world, float density, bool scaleWithZoom) const {
    ScreenAnchor a;
    a.inFront = toScreen(world, a.at);
    // Canvas units per world texel: the canvas over the texels shown now, or at zoom 0.
    const float res = std::max(resScale_ ? resScale_->asFloat() : 1.0f, 0.01f);
    const float texels = scaleWithZoom ? std::max(shown_.y, 1.0f) : config_.baseHeight * res;
    a.scale = canvas_.y / texels / std::max(density, 0.01f);
    return a;
}

glm::vec3 PixelCamera::snapPoint(const glm::vec3& world) const {
    return snapping_ ? snapPointToTexels(space_, world, texel_) : world;
}

Camera PixelCamera::windowCamera() const {
    Camera cam = unsnapped_;
    if (internal_.y > 0) cam.orthoHeight *= shown_.y / static_cast<float>(internal_.y); // the shown part is centred
    return cam;
}

float PixelCamera::resScale() const { return resScale_ ? std::max(resScale_->asFloat(), 0.01f) : 1.0f; }
bool PixelCamera::snapOn() const { return !snapOn_ || snapOn_->asBool(); }
bool PixelCamera::shiftOn() const { return !shiftOn_ || shiftOn_->asBool(); }
Upscale PixelCamera::upscale() const { return upscale_ && upscale_->asInt() == 0 ? Upscale::Nearest : Upscale::SmoothPixel; }
const PixelCamera* PixelCamera::attached() { return g_attached; }

void PixelCamera::zoomWheel(float notches) { zoomBy(-(zoomStep_ ? zoomStep_->asFloat() : 0.1f) * notches); }

void PixelCamera::setZoomRange(float min, float max) {
    max = std::max(max, min);
    if (range_ == glm::vec2(min, max)) return;
    range_ = {min, max};
    if (zoomTarget_) {
        const float z = zoomTarget_->asFloat();
        if (z < min || z > max) cvars().set("pc_zoom", std::format("{}", std::clamp(z, min, max)));
    }
}

void PixelCamera::setMaxHeight(float lines) {
    config_.maxHeight = std::clamp(lines, config_.minHeight, 2160.0f); // the next frame reserves its target (4096 wide at most)
}

void PixelCamera::zoomBy(float levels) {
    if (!zoomTarget_) return;
    const float z = std::clamp(zoomTarget_->asFloat() + levels, range_.x, range_.y);
    cvars().set("pc_zoom", std::format("{}", z));
}

} // namespace dangine::pixelcam
