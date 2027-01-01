#pragma once
// The pixel camera (docs/engine/pixelcam.md): an orthographic camera for pixel-art games that
//  - zooms by the frame's internal resolution (pc_zoom: 270 x 2^zoom lines, 64 texels a metre), in a
//    low-res target allocated once at the largest size (Renderer::reserveTarget);
//  - snaps to whole texels in its own plane, so static things never shimmer, and gives the part of
//    a texel back as a sub-pixel shift of the blit (with a 1-texel border), so motion stays smooth;
//  - scales the frame up with the smooth-pixel filter (pc_upscale);
//  - sets the hud's canvas (Renderer::hud, stage B7, pc_ui_height lines) for a HUD that keeps its
//    size and place whatever the zoom, and projects world points onto it (toScreen) for health
//    bars and damage numbers that follow the unsnapped camera.
//
// Use, in a Game:
//   init:   pixelCamera_.attach(ctx.renderer);            // cvars, watches, the frame-size hook
//   update: pixelCamera_.update(dt);                      // the zoom moves toward pc_zoom
//   render: const Camera cam = pixelCamera_.view(target, yaw, pitch); // in play; draw the world with cam
//           const Canvas2D hud = r.hud(); hud.drawText(...);  // in screenCanvas() pixels
// An editor viewport drawn the pixel way calls viewFrom(its camera) instead: the same snap and blit,
// framed by that camera's own ortho height (its zoom), not pc_zoom, at the game's zoom-0 lines.
// A frame without view() or viewFrom() is drawn as the engine sizes it, nearest, unshifted.
#include <dangine/camera.h>
#include <dangine/pixelcam/pixel_math.h>
#include <dangine/renderer.h>

#include <glm/glm.hpp>

namespace dangine {
class Renderer;
struct CVar;
} // namespace dangine

namespace dangine::pixelcam {

// The camera and its frame. One per game; attach once.
// A world point on the screen layer (PixelCamera::anchor).
struct ScreenAnchor {
    glm::vec2 at{0.0f};  // the point on the screen canvas
    float scale = 1.0f;  // canvas units per local pixel
    bool inFront = false; // in front of the camera (it may still be off the canvas)
    glm::vec2 map(glm::vec2 local) const { return at + local * scale; }
};

class PixelCamera {
public:
    PixelCamera() = default;
    PixelCamera(const PixelCamera&) = delete;
    PixelCamera& operator=(const PixelCamera&) = delete;
    ~PixelCamera(); // detaches

    // Registers the pc_ cvars, the pc_ watches, pc_peak_reset and the frame-size hook (setFrameSizeHook).
    void attach(Renderer& renderer, const ZoomConfig& config = {});
    // Removes the watches and the hook (the cvars stay registered).
    void detach();
    // This frame draws no world at all (the host: a tab without the game's view, a loading screen over
    // the level): it does not count, so the next frame keeps this camera's size instead of falling back
    // to the engine's for a frame (the view jumped, as if zooming out).
    static void skipFrame();

    // Once a frame (dt: the frame's time): the zoom level closes on pc_zoom (pc_zoom_speed). While it
    // moves the camera does not snap (the texel size changes every frame).
    void update(float dt);

    // This frame's camera, in play: looking at `target` from `distance` metres away along yaw and
    // pitch (Camera's angles, radians), orthographic, sized by the zoom. Returns the snapped camera
    // to draw the world with, and sets the blit (source shifted by the texel error, pc_upscale's
    // filter) and the screen canvas. Call once per frame, before drawing the world.
    Camera view(const glm::vec3& target, float yaw, float pitch, float distance = 40.0f);
    // The same for any orthographic camera (an editor viewport's): the frame's lines are the game's
    // zoom-0 lines, baseHeight x pc_res_scale, over its ortho height (from the next frame on, as the
    // frame is sized first): as chunky as the game whatever the viewport's zoom.
    Camera viewFrom(const Camera& camera);

    // The hud's canvas this frame (Renderer::hud: pc_ui_height lines, the shown picture's aspect).
    glm::vec2 screenCanvas() const { return canvas_; }
    // A world point on the screen canvas, through the unsnapped camera of the last view(). True when
    // in front of the camera (it may still be off the canvas).
    bool toScreen(const glm::vec3& world, glm::vec2& out) const;
    // A point in the world as a drawing space on the screen layer: draw at `at + local * scale`, local
    // in pixels of `density` per world texel (2: twice the world's resolution). With scaleWithZoom it
    // grows and shrinks with the zoom like the world; without, it keeps its zoom-0 size. After view().
    ScreenAnchor anchor(const glm::vec3& world, float density = 1.0f, bool scaleWithZoom = true) const;
    // A world point moved onto the texel grid the last view() snapped to (along the camera's right and
    // up, not the view): a sprite drawn there moves one texel of the low-res picture at a time, in
    // line with the background. Unchanged when the camera did not snap (pc_snap 0).
    glm::vec3 snapPoint(const glm::vec3& world) const;

    // The range pc_zoom is held in (any levels; the config's [zoomMin, zoomMax] at first): a game sets
    // its play camera's and widens it back for a tool's. Clamps pc_zoom.
    void setZoomRange(float min, float max);
    // The resolution cap (ZoomConfig::maxHeight, lines): the target grows to it when raised.
    void setMaxHeight(float lines);
    glm::vec2 zoomRange() const { return range_; } // x min, y max
    // Adds `levels` to pc_zoom (clamped to the zoom range): what a zoom key calls.
    void zoomBy(float levels);
    // The wheel: pc_zoom_step levels a notch; away from you zooms in.
    void zoomWheel(float notches);

    float zoom() const { return zoom_; }                 // the current zoom level
    bool zooming() const { return zooming_; }            // it moved this tick
    glm::ivec2 internalSize() const { return internal_; } // the frame's size at the last view()
    float orthoHeight() const { return orthoHeight_; }   // metres shown vertically
    bool framedByCamera() const { return sizedBy_ > 0.0f; } // the last frame was viewFrom's (its camera's height), not pc_zoom's
    glm::vec2 shownTexels() const { return shown_; }     // the texels the window shows (fractional)
    glm::vec2 texelError() const { return snap_.texelError; } // screen texels, x right, y down
    bool snapping() const { return snapping_; }          // the last view() snapped
    const Camera& unsnapped() const { return unsnapped_; } // the last view()'s camera before snapping (framing the whole frame)
    // The last view()'s camera as the window shows it: unsnapped, framing only the shown part. For the
    // cursor ray and picking (window pixels to the world).
    Camera windowCamera() const;
    const ZoomConfig& config() const { return config_; }
    // Its live settings (the pc_ cvars), for a pixel sub-viewport drawn like the game (pixelView).
    float resScale() const;    // pc_res_scale
    bool snapOn() const;       // pc_snap
    bool shiftOn() const;      // pc_shift
    Upscale upscale() const;   // pc_upscale
    // The pixel camera attached now (the game's, while it runs); null: none.
    static const PixelCamera* attached();

    static constexpr int kBorder = kMargin; // texels kept round the shown part, at least

private:
    Renderer* renderer_ = nullptr;
    ZoomConfig config_;
    glm::vec2 range_{-2.0f, 1.0f}; // setZoomRange; the config's at attach
    CVar* zoomTarget_ = nullptr;
    CVar* zoomSpeed_ = nullptr;
    CVar* zoomStep_ = nullptr;
    CVar* resScale_ = nullptr;
    CVar* snapOn_ = nullptr;
    CVar* shiftOn_ = nullptr;
    CVar* upscale_ = nullptr;
    CVar* uiHeight_ = nullptr;
    float zoom_ = 0.0f;
    bool zooming_ = false;
    bool viewed_ = false; // view() ran since the last frame-size hook
    bool active_ = true;  // the hook sizes this frame (the last frame that drew had a view()); attached: in charge
    bool skipped_ = false; // skipFrame: the last frame drew no world
    glm::ivec2 internal_{0};
    glm::vec2 shown_{0.0f};         // the texels shown at the last view()
    glm::ivec2 hookInternal_{-1};   // the frame size hook's last size and shown texels (the zoom's)
    glm::vec2 hookShown_{0.0f};
    float hookTexelsPerMetre_ = 64.0f;
    float orthoHeight_ = 0.0f;
    SnapSpace space_;
    Snap snap_;
    bool snapping_ = false;
    bool shifting_ = false; // the blit shifted by the snap's remainder this frame (pc_shift)
    float texel_ = 0.0f;   // a texel in metres at the last view()
    float errPeak_ = 0.0f; // the largest |texel error| since pc_peak_reset
    Camera unsnapped_;
    glm::vec2 canvas_{0.0f};
    glm::vec4 source_{0.0f};  // the blit's source at the last view()
    glm::vec3 target_{0.0f};  // what the last view() looked at
    float sizedBy_ = 0.0f;    // > 0: the last frame came from viewFrom, sized by this ortho height
    Camera finish(const Camera& cam, const glm::vec3& target); // the snap, the blit and the canvas
    glm::vec3 probePoint_{0.0f}; // pc_project's world point
    long long allocBase_ = -1; // target allocations before the first reservation (-1: not yet)
    bool probePending_ = false; // pc_probe asked for a window read
    double probeColours_ = 0.0, probeHash_ = 0.0; // what the last pc_probe found

    void takeProbe(); // finishes a pending pc_probe once the window has been read
};

} // namespace dangine::pixelcam
