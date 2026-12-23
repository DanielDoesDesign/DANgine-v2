#pragma once
// Game-facing renderer interface. Backend-neutral: no GL or SDL_GPU types here.
// Everything is drawn into a low-resolution target that the engine scales up
// with nearest-neighbour filtering for the chunky retro look.
#include <glm/vec4.hpp>
#include <string>

namespace dangine {

class Renderer {
public:
    virtual ~Renderer() = default;

    virtual void clear(const glm::vec4& color) = 0;
    // Animated diagnostic pattern (palette bands, checker, moving disc, 1px border).
    virtual void drawTestPattern(float timeSeconds) = 0;

    virtual int targetWidth() const = 0;
    virtual int targetHeight() const = 0;
    virtual std::string backendName() const = 0; // "opengl" or "sdlgpu"
    virtual std::string apiInfo() const = 0;     // e.g. "OpenGL 4.6 / Adreno ..."
};

} // namespace dangine
