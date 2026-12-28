#pragma once
// Backend-independent helpers (pure functions, unit tested).
#include <glm/vec4.hpp>
#include <string>

namespace dangine {

struct Viewport {
    int x = 0, y = 0, width = 0, height = 0;
};

// Fits a low-res target into a window, preserving aspect ratio and centring it.
// With integerScale, uses the largest whole-number scale that fits (if >= 1).
Viewport computeLetterbox(int targetW, int targetH, int windowW, int windowH, bool integerScale);

// Where the blit puts the frame in an area of the window when it shows only `source` of it (x, y
// from the top, w, h in frame pixels, fractions allowed; w or h <= 0: the whole frame), letterboxed.
struct BlitPlacement {
    Viewport picture;      // the shown part, in area pixels, origin bottom-left (as GL)
    glm::vec4 frame{0.0f}; // the whole frame mapped the same way (x, y bottom-left, w, h): may reach
                           // past `picture` (the overlay and the UI canvas line up with it)
};
BlitPlacement placeBlit(int frameW, int frameH, glm::vec4 source, int areaW, int areaH, bool integerScale);

// Reads a file next to the executable (e.g. "shaders/blit.frag"). Empty on failure.
std::string readAssetFile(const std::string& relativePath, bool* ok = nullptr);

} // namespace dangine

#include <dangine/camera.h>
#include <glm/mat4x4.hpp>

namespace dangine {

// Right-handed perspective (or orthographic, see Camera::ortho) with 0..1 clip depth (the GL renderer sets glClipControl to match).
glm::mat4 cameraProjection(const Camera& camera, float aspect);

// Uniform blocks (std140 layouts, must match world.vert / world.frag).
struct alignas(16) WorldVertexUniforms { // per camera (the model matrix is a plain uniform, location 0)
    glm::mat4 viewProj;
};
struct alignas(16) SkyUniforms {
    float invViewProj[16];
    float zenith[4], horizon[4], ground[4], sunDir[4], sunColor[4], clouds[4], cameraPos[4], cloudColor[4];
    float mode[4]; // x = 1: the backdrop (a screen gradient)
};

struct alignas(16) WorldFragmentUniforms {
    float fogColor[4];  // rgb, unused
    float fogParams[4]; // start, end, lightLevels, brightness
    float ambient[4];   // rgb (the world light, on lit meshes)
    float sunColor[4];  // rgb
    float toSun[4];     // xyz
    float view[4];      // xyz the camera's forward, w = 1: fog measured along it (an orthographic view's)
};                      // (the per-draw tint is a plain uniform, location 1)

// Per frame (binding 6): the point and spot lights on lit meshes (world.frag's Lights).
struct alignas(16) LightsUniforms {
    float count[4];       // x = lights
    float pos[32][4];     // xyz, w = radius
    float color[32][4];   // rgb, w = 1 spot
    float dir[32][4];     // xyz (spot), w = cos outer
    float cone[32][4];    // x = cos inner
};

// Per frame (binding 5): the camera, the haze and the lights it scatters.
struct alignas(16) VolumeUniforms {
    float cameraPos[4];   // xyz, w = time (seconds) for flicker
    float volume[4];      // density, heightBase, heightFalloff, scatter
    float counts[4];      // x = number of lights
    float lightPos[16][4];   // xyz, w = radius
    float lightColor[16][4]; // rgb
};

} // namespace dangine
