#pragma once
// Game-facing renderer interface. Backend-neutral: no GL or SDL_GPU types here.
// Everything is drawn into a low-resolution target that the engine scales up
// with nearest-neighbour filtering for the chunky retro look.
#include <dangine/camera.h>

#include <glm/glm.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace dangine {

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
    glm::vec4 color{1.0f}; // multiplied with the texture; use for baked lighting
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices; // triangle list
};

// Opaque handles; 0 is "none".
using MeshHandle = std::uint32_t;
using TextureHandle = std::uint32_t;

struct FogSettings {
    glm::vec3 color{0.0f};
    float start = 6.0f; // distance where fog begins
    float end = 30.0f;  // distance of full fog
};

struct RenderStats {
    std::uint32_t drawCalls = 0;
    std::uint32_t triangles = 0;
};

class Renderer {
public:
    virtual ~Renderer() = default;

    virtual void clear(const glm::vec4& color) = 0;
    // Animated diagnostic pattern (palette bands, checker, moving disc, 1px border).
    virtual void drawTestPattern(float timeSeconds) = 0;

    // Resources. Safe to call during onInit or any frame.
    virtual MeshHandle createMesh(const MeshData& mesh) = 0;
    virtual void destroyMesh(MeshHandle mesh) = 0;
    // RGBA8, top row first. Nearest filtering, repeat wrapping.
    virtual TextureHandle createTexture(int width, int height, const std::uint8_t* rgba) = 0;
    virtual void destroyTexture(TextureHandle texture) = 0;

    // 3D drawing (into the low-res target, depth tested).
    virtual void setCamera(const Camera& camera) = 0;
    virtual void setFog(const FogSettings& fog) = 0;
    // Light is quantised to this many levels for a banded, old-school look (0 = smooth).
    virtual void setLightLevels(int levels) = 0;
    virtual void drawMesh(MeshHandle mesh, TextureHandle texture, const glm::mat4& model) = 0;

    virtual RenderStats lastFrameStats() const = 0;
    virtual int targetWidth() const = 0;
    virtual int targetHeight() const = 0;
    virtual std::string apiInfo() const = 0; // e.g. "OpenGL 4.6 ... / Adreno ..."
};

// Loads a PNG/TGA/BMP (path relative to the executable) via stb_image. 0 on failure.
TextureHandle loadTexture(Renderer& renderer, const std::string& relativePath);

} // namespace dangine
