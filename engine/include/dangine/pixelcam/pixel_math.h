#pragma once
// The pixel camera's maths (docs/engine/pixelcam.md): pure functions, unit tested
// (tests/test_pixelcam.cpp). PixelCamera (pixel_camera.h) puts them together each frame.
//
// The picture is drawn at a small internal resolution and scaled up. Zoom changes how many texels
// are shown (more texels show more world), not their size: every texel is exactly 1/64 m and square.
// The frame is drawn a whole, even number of texels with a margin round it; the blit shows only the
// zoom's exact (fractional) part of it, so the zoom is smooth while the texels never change size.
// To keep static things from shimmering as the camera moves, the camera is snapped to whole texels
// in its own plane, and the part of a texel it was moved by is given back at the blit as a sub-pixel
// shift of the shown part (the margin hides the edge).
#include <dangine/camera.h>

#include <glm/glm.hpp>

namespace dangine::pixelcam {

// The sizes the zoom works with (Squadfare's values by default).
struct ZoomConfig {
    float baseHeight = 270.0f;    // internal height at zoom 0 (1080 / 4)
    float maxHeight = 540.0f;     // the resolution cap: the internal height never goes above this (the target is
                                  // allocated at it); zoomed out further the view still grows, its texels with it
                                  // (the source's max_internal_resolution). Half of 1080: low-res at any zoom-out
    float minHeight = 20.0f;      // ... nor below this
    float texelsPerMetre = 64.0f; // world scale: the ortho height is the internal height / this
    float zoomMin = -2.0f;        // the zoom range a camera starts with (zoom levels: each one doubles or halves
    float zoomMax = 1.0f;         // the lines shown); not a limit: setZoomRange takes any
};

// Texels kept round the shown part on each side, at least: the snap's sub-texel shift never shows an edge.
inline constexpr int kMargin = 1;

// The frame's texels for `shown` texels: rounded up to an even number (the frame's centre, where the
// camera looks, stays on a texel edge at every zoom), plus the margin on both sides.
int frameTexels(float shown);

// What a zoom level gives.
struct ZoomSize {
    glm::vec2 shown{0.0f};    // the texels the window shows (fractional: the zoom is smooth)
    glm::ivec2 internal{0};   // the frame drawn: frameTexels of each
    float orthoHeight = 0.0f; // the frame's height in metres (the camera's): internal.y texels, exact
    float shownHeight = 0.0f; // metres shown vertically
    float texelsPerMetre = 0.0f; // the world scale at this zoom: the config's x resScale, less past the cap
};

// Shown height = baseHeight x 2^zoom x resScale texels, clamped to [minHeight, maxHeight]; width =
// height x aspect. A texel is 1 / (texelsPerMetre x resScale) m: resScale changes the texels, not
// the view (the source's t_up / t_down: chunkier or finer pixels over the same picture). Past a
// clamp the view keeps the zoom's size and the texels change instead (the source's resolution cap).
ZoomSize zoomSize(float zoom, float aspect, const ZoomConfig& config = {}, float resScale = 1.0f);

// The storage the frame needs at the largest zoom-out: maxHeight shown lines at `aspect`.
glm::ivec2 zoomCapacity(float aspect, const ZoomConfig& config = {});

// The plane the camera is snapped in: the camera's frame (origin and axes) when its rotation last
// changed. Snapping in a fixed plane keeps the texel grid fixed to the world while the camera moves.
struct SnapSpace {
    glm::vec3 origin{0.0f};
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    float yaw = 0.0f, pitch = 0.0f;
    bool valid = false; // false: the next snap starts a new space
};

// One snap.
struct Snap {
    glm::vec3 position{0.0f}; // the camera's position, moved onto the texel grid
    glm::vec2 error{0.0f};    // how far it moved, in metres along the camera's right and up
    glm::vec2 texelError{0.0f}; // the same in screen texels, x right, y down: within [-0.5, 0.5]
    bool reset = false;       // the space was (re)started this time (the camera turned)
};

// Snaps `camera`'s position to whole texels (of `texelSize` metres) in `space`'s plane, restarting
// the space first when the camera's yaw or pitch differs from it. Along the view axis it is not moved.
Snap snapToTexels(SnapSpace& space, const Camera& camera, float texelSize);

// A world point moved onto the same texel grid as the snapped camera (`space`'s plane, texels of
// `texelSize` metres): along the camera's right and up to the nearest texel corner, not along the
// view. A moving sprite drawn there steps a whole texel at a time, in line with the background.
glm::vec3 snapPointToTexels(const SnapSpace& space, const glm::vec3& point, float texelSize);

// The part of an `internal`-sized frame the blit shows: `shown` texels, centred (the rest is the
// margin), moved by `texelError` (Snap::texelError) so that a picture drawn from the snapped camera
// appears where the unsnapped camera would have drawn it. MainSubViewport::shown.
glm::vec4 blitSource(glm::ivec2 internal, glm::vec2 shown, glm::vec2 texelError);

// A sub-viewport drawn the pixel way, apart from the main frame (a design preview, a minimap, a
// portrait): an orthographic `camera` framed by its orthoHeight (the metres shown down the picture),
// over an area of `aspect`. The texels are the world's (config.texelsPerMetre x resScale; past
// maxHeight lines shown they grow, below minHeight they shrink, as the zoom's do); the frame is
// frameTexels of the texels shown; the camera is snapped to them in `space` and, with `shift`, the shown
// part is moved back by the remainder (blitSource). Render the sub-viewport at `internal` with `camera`,
// then show its `source` part (Renderer::upscaleSubViewport).
struct PixelView {
    glm::ivec2 internal{0}; // the sub-viewport's size in texels
    glm::vec2 shown{0.0f};  // the texels shown (fractional)
    float texel = 0.0f;     // metres per texel
    Camera camera;          // draw with this: the whole frame, snapped
    Camera window;          // the shown part, unsnapped: for the cursor ray and picking
    glm::vec4 source{0.0f}; // the part shown, frame pixels from the top-left (as MainSubViewport::shown)
    Snap snap;
};
PixelView pixelView(const Camera& camera, float aspect, SnapSpace& space, const ZoomConfig& config = {}, float resScale = 1.0f,
                    bool snap = true, bool shift = true);
// The screen layer's canvas for `shown` texels: `height` UI pixels tall, as wide as their aspect.
glm::vec2 screenCanvasFor(glm::vec2 shown, float height);

// Projects a world point onto that canvas through the unsnapped camera, so a marker over a moving
// thing glides with it instead of stepping a texel at a time. As projectToCanvas (speech_bubble.h):
// true when in front of the camera.
bool projectToScreen(const Camera& unsnapped, glm::ivec2 internal, glm::vec2 shown, glm::vec2 canvas,
                     const glm::vec3& world, glm::vec2& out);

} // namespace dangine::pixelcam
