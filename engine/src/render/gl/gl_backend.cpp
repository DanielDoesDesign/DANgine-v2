// OpenGL 4.6 core renderer. Uses direct state access (DSA) throughout and
// glClipControl(LOWER_LEFT, ZERO_TO_ONE) for better depth precision.
// Requires 4.6: no fallback paths until a target machine actually needs one.
#include "render/handle_pool.h"
#include "render/pipeline_guards.h"
#include "render/render_backend.h"
#include "render/render_util.h"
#include "render/sprite_batch.h"
#include "render/ui_batch.h"

#include <array>
#include <dangine/guard.h>
#include <dangine/log.h>
#include <dangine/profiler.h>
#include <dangine/render/stages.h>

#include <glad/glad.h>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/matrix.hpp>
#include <format>
#include <unordered_set>

namespace dangine {
namespace {

// Uniform buffer binding points (must match `binding =` in the shaders).
constexpr GLuint kBindingParams = 0;
constexpr GLuint kBindingWorldVS = 1;
constexpr GLuint kBindingWorldFS = 2;
constexpr GLuint kBindingUI = 3;
constexpr GLuint kBindingSky = 4;
constexpr GLuint kBindingVolume = 5;
constexpr GLuint kBindingLights = 6;
constexpr float kSmoothDepthSlack = 0.4f; // metres a smooth-sprites pixel may lie behind the world frame's depth there

void APIENTRY glDebugCallback(GLenum /*source*/, GLenum type, GLuint id, GLenum severity, GLsizei /*length*/,
                              const GLchar* message, const void* /*user*/) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) {
        return;
    }
    if (type == GL_DEBUG_TYPE_ERROR || severity == GL_DEBUG_SEVERITY_HIGH) {
        log::error("GL [{}]: {}", id, message);
    } else {
        log::warn("GL [{}]: {}", id, message);
    }
}

GLuint compileStage(GLenum stage, const std::string& source, const std::string& name) {
    GLuint shader = glCreateShader(stage);
    const char* src = source.c_str();
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char info[2048] = {};
        glGetShaderInfoLog(shader, sizeof(info), nullptr, info);
        log::error("GL shader '{}' failed to compile:\n{}", name, info);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

// Loads shaders/<vert> + shaders/<frag> from next to the executable and links them.
GLuint loadProgram(const std::string& vertName, const std::string& fragName) {
    bool okVert = false, okFrag = false;
    const std::string vert = readAssetFile("shaders/" + vertName, &okVert);
    const std::string frag = readAssetFile("shaders/" + fragName, &okFrag);
    if (!okVert || !okFrag) {
        log::error("GL: missing shader files ({}, {}) next to the executable", vertName, fragName);
        return 0;
    }
    GLuint vs = compileStage(GL_VERTEX_SHADER, vert, vertName);
    GLuint fs = compileStage(GL_FRAGMENT_SHADER, frag, fragName);
    if (!vs || !fs) {
        return 0;
    }
    GLuint program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char info[2048] = {};
        glGetProgramInfoLog(program, sizeof(info), nullptr, info);
        log::error("GL program ({}, {}) failed to link:\n{}", vertName, fragName, info);
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

GLuint makeUniformBuffer(GLsizeiptr size) {
    GLuint buffer = 0;
    glCreateBuffers(1, &buffer);
    glNamedBufferStorage(buffer, size, nullptr, GL_DYNAMIC_STORAGE_BIT);
    return buffer;
}

struct GLMesh {
    GLuint vao = 0, vbo = 0, ibo = 0;
    GLsizei indexCount = 0;
    GLenum mode = GL_TRIANGLES; // GL_LINES for MeshData::lines
    bool lit = false;           // MeshData::lit: the world light on it
    std::uint64_t bytes = 0;    // vertex + index buffers (resourceStats)
};

void deleteMesh(GLMesh& m) {
    glDeleteVertexArrays(1, &m.vao);
    glDeleteBuffers(1, &m.vbo);
    glDeleteBuffers(1, &m.ibo);
}

class GLRenderer final : public RenderBackend {
public:
    bool init(SDL_Window* window) override {
        window_ = window;
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifndef NDEBUG
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
#endif
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
        context_ = SDL_GL_CreateContext(window_);
        if (!context_) {
            log::error("GL: OpenGL 4.6 core context unavailable: {}", SDL_GetError());
            return false;
        }
        SDL_GL_MakeCurrent(window_, context_);
        if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(SDL_GL_GetProcAddress))) {
            log::error("GL: glad failed to load function pointers");
            return false;
        }

        const auto str = [](GLenum e) {
            const auto* s = reinterpret_cast<const char*>(glGetString(e));
            return std::string(s ? s : "?");
        };
        renderer_ = str(GL_RENDERER);
        version_ = str(GL_VERSION);
        log::info("GL {} / {} / {}", version_, renderer_, str(GL_VENDOR));

#ifndef NDEBUG
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(glDebugCallback, nullptr);
#endif
        glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE); // depth 0..1, matches cameraProjection()

        testProgram_ = loadProgram("fullscreen.vert", "test_pattern.frag");
        blitProgram_ = loadProgram("fullscreen.vert", "blit.frag");
        worldProgram_ = loadProgram("world.vert", "world.frag");
        uiProgram_ = loadProgram("ui.vert", "ui.frag");
        skyProgram_ = loadProgram("fullscreen.vert", "sky.frag");
        overlayProgram_ = loadProgram("overlay.vert", "overlay.frag");
        compositeProgram_ = loadProgram("fullscreen.vert", "overlay_composite.frag");
        if (!testProgram_ || !blitProgram_ || !worldProgram_ || !uiProgram_ || !skyProgram_ || !overlayProgram_ ||
            !compositeProgram_) {
            return false;
        }

        glCreateVertexArrays(1, &emptyVao_); // core profile needs a VAO even without attributes
        paramsUbo_ = makeUniformBuffer(16);
        worldVsUbo_ = makeUniformBuffer(sizeof(WorldVertexUniforms));
        worldFsUbo_ = makeUniformBuffer(sizeof(WorldFragmentUniforms));
        volumeUbo_ = makeUniformBuffer(sizeof(VolumeUniforms));
        glBindBufferBase(GL_UNIFORM_BUFFER, kBindingVolume, volumeUbo_);
        lightsUbo_ = makeUniformBuffer(sizeof(LightsUniforms));
        glBindBufferBase(GL_UNIFORM_BUFFER, kBindingLights, lightsUbo_);
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAnisotropy_);
        glBindBufferBase(GL_UNIFORM_BUFFER, kBindingParams, paramsUbo_);
        glBindBufferBase(GL_UNIFORM_BUFFER, kBindingWorldVS, worldVsUbo_);
        glBindBufferBase(GL_UNIFORM_BUFFER, kBindingWorldFS, worldFsUbo_);
        // Sprites: world vertex layout in one streamed buffer.
        glCreateBuffers(1, &spriteVbo_);
        glCreateVertexArrays(1, &spriteVao_);
        glVertexArrayVertexBuffer(spriteVao_, 0, spriteVbo_, 0, sizeof(Vertex));
        setWorldAttribs(spriteVao_);
        skyUbo_ = makeUniformBuffer(sizeof(SkyUniforms));
        glBindBufferBase(GL_UNIFORM_BUFFER, kBindingSky, skyUbo_);
        uiUbo_ = makeUniformBuffer(16);
        glBindBufferBase(GL_UNIFORM_BUFFER, kBindingUI, uiUbo_);

        // 2D overlay: one streamed vertex buffer, re-filled each frame.
        glCreateBuffers(1, &uiVbo_);
        glCreateVertexArrays(1, &uiVao_);
        glVertexArrayVertexBuffer(uiVao_, 0, uiVbo_, 0, sizeof(UIVertex));
        glEnableVertexArrayAttrib(uiVao_, 0);
        glVertexArrayAttribFormat(uiVao_, 0, 2, GL_FLOAT, GL_FALSE, offsetof(UIVertex, x));
        glVertexArrayAttribBinding(uiVao_, 0, 0);
        glEnableVertexArrayAttrib(uiVao_, 1);
        glVertexArrayAttribFormat(uiVao_, 1, 4, GL_FLOAT, GL_FALSE, offsetof(UIVertex, r));
        glVertexArrayAttribBinding(uiVao_, 1, 0);
        glEnableVertexArrayAttrib(uiVao_, 2);
        glVertexArrayAttribFormat(uiVao_, 2, 2, GL_FLOAT, GL_FALSE, offsetof(UIVertex, u));
        glVertexArrayAttribBinding(uiVao_, 2, 0);

        // Overlay, debug, the viewport and the display: created now so their ids are known before the first endFrame.
        glCreateFramebuffers(1, &ovFbo_);
        glCreateFramebuffers(1, &ovResolveFbo_);
        glCreateFramebuffers(1, &debugFbo_);
        glCreateFramebuffers(1, &viewFbo_);
        glCreateFramebuffers(1, &displayFbo_);
        glCreateRenderbuffers(1, &ovColorRb_);
        glCreateRenderbuffers(1, &ovDepthRb_);
        for (GLuint* t : {&ovResolveTex_, &debugTex_, &viewTex_, &displayTex_}) {
            glCreateTextures(GL_TEXTURE_2D, 1, t);
            glTextureParameteri(*t, GL_TEXTURE_MAX_LEVEL, 0);
            glTextureParameteri(*t, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTextureParameteri(*t, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTextureParameteri(*t, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(*t, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        glCreateFramebuffers(1, &smoothFbo_); // the smooth sprites stage
        glCreateTextures(GL_TEXTURE_2D, 1, &smoothTex_);
        { // a mesh drawn without a texture (an OBJ's untextured material, a .vox) samples white, not GL's black
            const std::uint8_t px[4] = {255, 255, 255, 255};
            glCreateTextures(GL_TEXTURE_2D, 1, &whiteTex_);
            glTextureStorage2D(whiteTex_, 1, GL_RGBA8, 1, 1);
            glTextureSubImage2D(whiteTex_, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
        }
        glCreateSamplers(1, &nearestSampler_); // ImGui images of pixel art (imguiNearest): no mipmaps, no blend
        glSamplerParameteri(nearestSampler_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glSamplerParameteri(nearestSampler_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glCreateSamplers(1, &linearSampler_); // the smooth-pixel blit samples the frame bilinearly
        glSamplerParameteri(linearSampler_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glSamplerParameteri(linearSampler_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glSamplerParameteri(linearSampler_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(linearSampler_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        GLint maxSamples = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
        ovSamples_ = std::clamp(maxSamples, 0, 4);
        return true;
    }

    void shutdown() override {
        if (!context_) {
            return;
        }
        destroyTarget();
        glDeleteFramebuffers(1, &offFbo_);
        glDeleteRenderbuffers(1, &offDepth_);
        for (GLuint f : {ovFbo_, ovResolveFbo_, debugFbo_, viewFbo_, displayFbo_}) glDeleteFramebuffers(1, &f);
        for (GLuint r : {ovColorRb_, ovDepthRb_}) glDeleteRenderbuffers(1, &r);
        for (GLuint t : {ovResolveTex_, debugTex_, viewTex_, displayTex_}) glDeleteTextures(1, &t);
        glDeleteFramebuffers(1, &smoothFbo_);
        for (PixelQueries& q : pixelQueries_) if (q.ids[0]) glDeleteQueries(static_cast<GLsizei>(q.ids.size()), q.ids.data());
        glDeleteTextures(1, &smoothTex_);
        glDeleteSamplers(1, &linearSampler_);
        glDeleteTextures(1, &whiteTex_);
        meshes_.forEach([](GLMesh& m) { deleteMesh(m); });
        meshes_.clear();
        textures_.forEach([](GLuint& t) { glDeleteTextures(1, &t); });
        textures_.clear();
        for (GLuint b : {paramsUbo_, worldVsUbo_, worldFsUbo_, volumeUbo_, uiUbo_, uiVbo_, spriteVbo_, skyUbo_, lightsUbo_}) glDeleteBuffers(1, &b);
        for (GLuint v : {emptyVao_, uiVao_, spriteVao_}) glDeleteVertexArrays(1, &v);
        for (GLuint p : {testProgram_, blitProgram_, worldProgram_, uiProgram_, skyProgram_, overlayProgram_, compositeProgram_})
            glDeleteProgram(p);
        SDL_GL_DestroyContext(context_);
        context_ = nullptr;
    }

    bool imguiInit() override {
        return ImGui_ImplSDL3_InitForOpenGL(window_, context_) && ImGui_ImplOpenGL3_Init("#version 460 core");
    }
    void imguiNewFrame() override { ImGui_ImplOpenGL3_NewFrame(); }
    void imguiShutdown() override { ImGui_ImplOpenGL3_Shutdown(); }

    void beginFrame(int w, int h, int uiScale) override {
        ensureTarget(w, h);
        uiScale_ = std::max(1, uiScale);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        drawFbo_ = fbo_, drawW_ = width_, drawH_ = height_;
        vp_ = {0, 0, width_, height_};
        applyViewport();
        stats_ = {};
        main_ = {};
        pass_.openFrame(); // guard 3: A and B draws are taken until endFrame
    }

    void clear(const glm::vec4& c) override {
        glDepthMask(GL_TRUE);
        glClearNamedFramebufferfv(drawFbo_, GL_COLOR, 0, &c.r);
        const float depth = 1.0f;
        glClearNamedFramebufferfv(drawFbo_, GL_DEPTH, 0, &depth);
    }

    void drawTestPattern(float time) override {
        const float params[4] = {time, static_cast<float>(width_), static_cast<float>(height_), 0.0f};
        glNamedBufferSubData(paramsUbo_, 0, sizeof(params), params);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glUseProgram(testProgram_);
        glBindVertexArray(emptyVao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        ++stats_.drawCalls;
        ++stats_.triangles;
    }

    void setViewport(int x, int y, int w, int h) override {
        flushSprites(); // queued sprites belong to the previous view
        vp_.x = std::clamp(x, 0, drawW_ - 1);
        vp_.y = std::clamp(y, 0, drawH_ - 1);
        vp_.width = std::clamp(w, 1, drawW_ - vp_.x);
        vp_.height = std::clamp(h, 1, drawH_ - vp_.y);
        applyViewport();
    }
    void resetViewport() override { setViewport(0, 0, drawW_, drawH_); }
    void clearViewport(const glm::vec4& c) override {
        glEnable(GL_SCISSOR_TEST); // framebuffer clears ignore the viewport but honour the scissor
        glScissor(vp_.x, drawH_ - vp_.y - vp_.height, vp_.width, vp_.height);
        clear(c);
        glDisable(GL_SCISSOR_TEST);
    }

    // The built-in stages' ids, for their eyes (render::stageShown: the scene tree hides a stage).
    struct StageIds {
        render::StageId sky = render::findStage(render::stage::kSky), world = render::findStage(render::stage::kWorld),
                        sprites = render::findStage(render::stage::kSprites), pixel2d = render::findStage(render::stage::kPixel2d),
                        picture = render::findStage(render::stage::kPicture), smooth = render::findStage(render::stage::kSmoothSprites),
                        hud = render::findStage(render::stage::kHud), overlays = render::findStage(render::stage::kOverlays), editorOverlay = render::findStage(render::stage::kEditorOverlay),
                        worldDebug = render::findStage(render::stage::kWorldDebug);
    } stageIds_;
    render::PassGuard pass_; // guard 3 (pipeline_guards.h)
    // Guard 3 for a 2D draw: C2's canvas inside its hook, pixel 2d and hud within the frame.
    render::StageId canvasStage(Canvas2DStage stage) const {
        return stage == Canvas2DStage::Hud ? stageIds_.hud : stage == Canvas2DStage::Overlays ? stageIds_.overlays : stageIds_.pixel2d;
    }
    void canvasPass(Canvas2DStage stage) const {
        if (stage == Canvas2DStage::ScreenDebug) pass_.screenDebugDraw();
        else pass_.draw(canvasStage(stage));
    }
    // A stage hidden in the view; offscreen renders (thumbnails) draw everything.
    bool passHidden(render::StageId stage) const { return !offscreen_.texture && !render::stageShown(stage); }
    bool uiHidden(Canvas2DStage stage) const {
        if (stage == Canvas2DStage::ScreenDebug) return false; // r_debug_draw and r_fps decide, not the scene tree
        return !render::stageShown(canvasStage(stage));
    }

    void drawSky(const SkySettings& sky) override {
        pass_.draw(stageIds_.sky);
        if ((camera_.ortho && !sky.backdrop) || passHidden(stageIds_.sky)) return; // no view rays to shade: every pixel looks the same way
        DANGINE_ZONE(render::stage::kSky); // A1
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        const glm::mat4 inv = glm::inverse(cameraProjection(camera_, viewAspect()) * camera_.view());
        SkyUniforms u{};
        std::memcpy(u.invViewProj, &inv[0][0], sizeof(u.invViewProj));
        const auto put = [](float* dst, const glm::vec3& v, float w) { dst[0] = v.x, dst[1] = v.y, dst[2] = v.z, dst[3] = w; };
        put(u.zenith, sky.zenith, 1.0f);
        put(u.horizon, sky.horizon, 1.0f);
        put(u.ground, sky.ground, 1.0f);
        put(u.sunDir, glm::normalize(sky.sunDirection), sky.sunSize);
        put(u.sunColor, sky.sunColor, brightness_); // w: the brightness (gamma)
        put(u.clouds, {sky.cloudCover, sky.cloudHeight, sky.time}, static_cast<float>(sky.bands));
        put(u.cameraPos, camera_.position, 1.0f);
        put(u.cloudColor, sky.cloudColor, 1.0f);
        put(u.mode, {sky.backdrop ? 1.0f : 0.0f, 0.0f, 0.0f}, 0.0f);
        glNamedBufferSubData(skyUbo_, 0, sizeof(u), &u);
        glBindFramebuffer(GL_FRAMEBUFFER, drawFbo_);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glUseProgram(skyProgram_);
        glBindVertexArray(emptyVao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glDepthMask(GL_TRUE);
        ++stats_.drawCalls;
    }

    MeshHandle createMesh(const MeshData& data) override {
        GLMesh m;
        glCreateBuffers(1, &m.vbo);
        glNamedBufferStorage(m.vbo, static_cast<GLsizeiptr>(data.vertices.size() * sizeof(Vertex)),
                             data.vertices.data(), 0);
        glCreateBuffers(1, &m.ibo);
        glNamedBufferStorage(m.ibo, static_cast<GLsizeiptr>(data.indices.size() * sizeof(std::uint32_t)),
                             data.indices.data(), 0);

        glCreateVertexArrays(1, &m.vao);
        glVertexArrayVertexBuffer(m.vao, 0, m.vbo, 0, sizeof(Vertex));
        glVertexArrayElementBuffer(m.vao, m.ibo);
        setWorldAttribs(m.vao);
        m.indexCount = static_cast<GLsizei>(data.indices.size());
        m.mode = data.lines ? GL_LINES : GL_TRIANGLES;
        m.lit = data.lit;
        m.bytes = data.vertices.size() * sizeof(Vertex) + data.indices.size() * sizeof(std::uint32_t);
        resources_.meshBytes += m.bytes;
        ++resources_.meshes;
        return meshes_.add(m);
    }

    void destroyMesh(MeshHandle handle) override {
        if (auto m = meshes_.remove(handle)) {
            resources_.meshBytes -= m->bytes;
            --resources_.meshes;
            deleteMesh(*m);
        }
    }

    // Counts a new texture of w x h texels (with a mip chain: 4/3 of the top level).
    TextureHandle addTexture(GLuint tex, int w, int h, bool mips) {
        const std::uint64_t bytes = static_cast<std::uint64_t>(w) * static_cast<std::uint64_t>(h) * 4u * (mips ? 4u : 3u) / 3u;
        const TextureHandle handle = textures_.add(tex);
        textureBytes_[handle] = bytes;
        resources_.textureBytes += bytes;
        ++resources_.textures;
        return handle;
    }

    TextureHandle createTexture(int w, int h, const std::uint8_t* rgba) override {
        GLuint tex = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &tex);
        const int levels = 1 + static_cast<int>(std::floor(std::log2(std::max(w, h))));
        glTextureStorage2D(tex, levels, GL_RGBA8, w, h);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        // Row 0 of the data lands at t = 0, so v = 0 samples the image's top row.
        glTextureSubImage2D(tex, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        glGenerateTextureMipmap(tex);
        // Magnified: hard nearest texels (the low-res look at any screen resolution).
        // Minified: mipmaps, so distant surfaces do not shimmer.
        glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, mipmaps_ ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST);
        glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTextureParameterf(tex, GL_TEXTURE_MAX_ANISOTROPY, anisotropy_);
        glTextureParameterf(tex, GL_TEXTURE_LOD_BIAS, lodBias_);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_REPEAT);
        return addTexture(tex, w, h, true);
    }

    TextureHandle createDynamicTexture(int w, int h) override {
        if (w <= 0 || h <= 0) return 0;
        GLuint tex = 0;
        glCreateTextures(GL_TEXTURE_2D, 1, &tex);
        glTextureStorage2D(tex, 1, GL_RGBA8, w, h);
        glTextureParameteri(tex, GL_TEXTURE_MAX_LEVEL, 0); // complete whatever filter setMipmaps sets
        glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return addTexture(tex, w, h, false);
    }

    void updateTexture(TextureHandle handle, int w, int h, const std::uint8_t* pixels, bool bgra) override {
        const GLuint* tex = textures_.get(handle);
        if (!tex || !pixels) return;
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTextureSubImage2D(*tex, 0, 0, 0, w, h, bgra ? GL_BGRA : GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    }

    void destroyTexture(TextureHandle handle) override {
        renderTextures_.erase(handle);
        if (auto t = textures_.remove(handle)) {
            if (auto it = textureBytes_.find(handle); it != textureBytes_.end()) {
                resources_.textureBytes -= it->second;
                textureBytes_.erase(it);
            }
            --resources_.textures;
            glDeleteTextures(1, &*t);
        }
    }

    std::uintptr_t imguiTexture(TextureHandle handle) const override {
        const GLuint* tex = textures_.get(handle);
        return tex ? *tex : 0;
    }

    void imguiNearest(void* drawList, bool on) override {
        auto* dl = static_cast<ImDrawList*>(drawList);
        if (!dl) return;
        if (!on) return dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr); // the backend's own sampler (none) again
        // The OpenGL3 backend binds each command's texture to unit 0 and leaves the sampler alone.
        dl->AddCallback([](const ImDrawList*, const ImDrawCmd* cmd) { glBindSampler(0, static_cast<GLuint>(reinterpret_cast<std::uintptr_t>(cmd->UserCallbackData))); },
                        reinterpret_cast<void*>(static_cast<std::uintptr_t>(nearestSampler_)));
    }

    TextureHandle createSubViewport(int w, int h) override {
        w = std::clamp(w, 1, 4096);
        h = std::clamp(h, 1, 4096);
        // Full mip chain (regenerated by endSubViewport) so setMipmaps' filter keeps it complete.
        std::vector<std::uint8_t> blank(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 0);
        const TextureHandle handle = createTexture(w, h, blank.data());
        if (GLuint* tex = textures_.get(handle)) {
            glTextureParameteri(*tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(*tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            renderTextures_.insert(handle);
        }
        return handle;
    }

    bool beginSubViewport(TextureHandle target, const glm::vec4& clearColor, bool keep = false) override {
        const GLuint* tex = textures_.get(target);
        pass_.draw(stageIds_.world); // a sub-viewport is A's: drawn within the frame
        DANGINE_ASSERT(!offscreen_.texture, "beginSubViewport inside another sub-viewport: sub-viewports do not nest (endSubViewport first)");
        DANGINE_ASSERT(tex && renderTextures_.contains(target), "beginSubViewport({}): not a sub-viewport (createSubViewport makes one)", target);
        if (offscreen_.texture || !tex || !renderTextures_.contains(target)) return false;
        DANGINE_ZONE("sub-viewport begin");
        ++stats_.subViewports;
        GLint w = 0, h = 0;
        glGetTextureLevelParameteriv(*tex, 0, GL_TEXTURE_WIDTH, &w);
        glGetTextureLevelParameteriv(*tex, 0, GL_TEXTURE_HEIGHT, &h);
        flushSprites(); // queued under the frame's camera and viewport
        offscreen_ = {*tex, camera_, fog_, vp_, wireframe_, scatterLights_, lightLevels_};
        if (!offFbo_) glCreateFramebuffers(1, &offFbo_);
        if (w > offDepthW_ || h > offDepthH_) { // one shared depth buffer, grown to the largest target
            offDepthW_ = std::max<int>(offDepthW_, w), offDepthH_ = std::max<int>(offDepthH_, h);
            glDeleteRenderbuffers(1, &offDepth_);
            glCreateRenderbuffers(1, &offDepth_);
            glNamedRenderbufferStorage(offDepth_, GL_DEPTH_COMPONENT32F, offDepthW_, offDepthH_);
            glNamedFramebufferRenderbuffer(offFbo_, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, offDepth_);
        }
        glNamedFramebufferTexture(offFbo_, GL_COLOR_ATTACHMENT0, *tex, 0);
        drawFbo_ = offFbo_, drawW_ = w, drawH_ = h;
        glBindFramebuffer(GL_FRAMEBUFFER, drawFbo_);
        wireframe_ = false;
        scatterLights_.clear();
        volumeDirty_ = true;
        vp_ = {0, 0, w, h};
        applyViewport();
        if (keep) { // a second pass over its picture: depth only
            glDepthMask(GL_TRUE);
            const float depth = 1.0f;
            glClearNamedFramebufferfv(drawFbo_, GL_DEPTH, 0, &depth);
        } else {
            clear(clearColor);
        }
        return true;
    }

    void endSubViewport() override {
        DANGINE_ASSERT(offscreen_.texture, "endSubViewport without beginSubViewport");
        if (!offscreen_.texture) return;
        DANGINE_ZONE("sub-viewport end");
        flushSprites(); // with the sub-viewport's camera, into it
        glGenerateTextureMipmap(offscreen_.texture);
        camera_ = offscreen_.camera;
        fog_ = offscreen_.fog;
        vp_ = offscreen_.vp;
        wireframe_ = offscreen_.wireframe;
        scatterLights_ = std::move(offscreen_.scatterLights);
        lightLevels_ = offscreen_.lightLevels;
        offscreen_ = {};
        volumeDirty_ = true;
        drawFbo_ = fbo_, drawW_ = width_, drawH_ = height_;
        glBindFramebuffer(GL_FRAMEBUFFER, drawFbo_);
        applyViewport();
    }

    bool upscaleSubViewport(TextureHandle source, const glm::vec4& shown, Upscale filter, TextureHandle target, bool blend = false) override {
        const GLuint* src = textures_.get(source);
        const GLuint* dst = textures_.get(target);
        pass_.draw(stageIds_.world); // A's, as beginSubViewport
        DANGINE_ASSERT(!offscreen_.texture, "upscaleSubViewport inside a sub-viewport (endSubViewport first)");
        DANGINE_ASSERT(src && dst && renderTextures_.contains(source) && renderTextures_.contains(target),
                       "upscaleSubViewport({}, {}): not sub-viewports (createSubViewport makes them)", source, target);
        if (offscreen_.texture || !src || !dst || source == target || !renderTextures_.contains(source) || !renderTextures_.contains(target))
            return false;
        DANGINE_ZONE("sub-viewport upscale");
        GLint sw = 0, sh = 0, dw = 0, dh = 0;
        glGetTextureLevelParameteriv(*src, 0, GL_TEXTURE_WIDTH, &sw);
        glGetTextureLevelParameteriv(*src, 0, GL_TEXTURE_HEIGHT, &sh);
        glGetTextureLevelParameteriv(*dst, 0, GL_TEXTURE_WIDTH, &dw);
        glGetTextureLevelParameteriv(*dst, 0, GL_TEXTURE_HEIGHT, &dh);
        flushSprites(); // queued under the frame's camera and viewport
        if (!offFbo_) glCreateFramebuffers(1, &offFbo_);
        glNamedFramebufferTexture(offFbo_, GL_COLOR_ATTACHMENT0, *dst, 0);
        // No depth: the shared depth buffer may be smaller than `target`, and would clip the draw to it.
        glNamedFramebufferRenderbuffer(offFbo_, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, offFbo_);
        glViewport(0, 0, dw, dh);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        if (blend) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        } else {
            glDisable(GL_BLEND);
        }
        glDisable(GL_SCISSOR_TEST);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glm::vec4 part = shown;
        if (part.z <= 0.0f || part.w <= 0.0f) part = {0.0f, 0.0f, static_cast<float>(sw), static_cast<float>(sh)};
        const bool smooth = filter == Upscale::SmoothPixel;
        glProgramUniform4f(blitProgram_, 0, part.x, static_cast<float>(sh) - part.y - part.w, part.z, part.w); // GL rows
        glProgramUniform2f(blitProgram_, 1, static_cast<float>(sw), static_cast<float>(sh));
        glProgramUniform1i(blitProgram_, 2, smooth ? 1 : 0);
        glProgramUniform1f(blitProgram_, 3, contrast_);
        glProgramUniform1i(blitProgram_, 4, blend ? 1 : 0);
        glUseProgram(blitProgram_);
        glBindTextureUnit(0, *src);
        glBindSampler(0, smooth ? linearSampler_ : 0);
        glBindVertexArray(emptyVao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindSampler(0, 0);
        glProgramUniform1i(blitProgram_, 4, 0);
        if (blend) glDisable(GL_BLEND);
        glGenerateTextureMipmap(*dst);
        if (offDepth_) glNamedFramebufferRenderbuffer(offFbo_, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, offDepth_);
        glBindFramebuffer(GL_FRAMEBUFFER, drawFbo_); // back to the frame
        applyViewport();
        return true;
    }

    bool readTexture(TextureHandle handle, int& w, int& h, std::vector<std::uint8_t>& rgba) override {
        const GLuint* tex = textures_.get(handle);
        if (!tex) return false;
        glGetTextureLevelParameteriv(*tex, 0, GL_TEXTURE_WIDTH, &w);
        glGetTextureLevelParameteriv(*tex, 0, GL_TEXTURE_HEIGHT, &h);
        const std::size_t row = static_cast<std::size_t>(w) * 4;
        rgba.resize(row * static_cast<std::size_t>(h));
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTextureImage(*tex, 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(rgba.size()), rgba.data());
        if (renderTextures_.contains(handle)) { // rendered rows start at the bottom
            for (int y = 0; y < h / 2; ++y) {
                std::swap_ranges(rgba.begin() + static_cast<std::ptrdiff_t>(y * row),
                                 rgba.begin() + static_cast<std::ptrdiff_t>((y + 1) * row),
                                 rgba.begin() + static_cast<std::ptrdiff_t>((h - 1 - y) * row));
            }
        }
        return true;
    }

    void setCamera(const Camera& camera) override {
        flushSprites(); // billboarded and projected with the camera they were queued under
        camera_ = camera;
        volumeDirty_ = true;
    }
    void setWorldLight(const WorldLight& light) override { light_ = light; }
    void setSceneLights(const std::vector<SceneLight>& lights) override {
        flushSprites(); // drawn with the lights they were queued under
        LightsUniforms u{};
        const int n = std::min<int>(static_cast<int>(lights.size()), kMaxSceneLights);
        u.count[0] = static_cast<float>(n);
        for (int i = 0; i < n; ++i) {
            const SceneLight& l = lights[static_cast<std::size_t>(i)];
            u.pos[i][0] = l.position.x, u.pos[i][1] = l.position.y, u.pos[i][2] = l.position.z, u.pos[i][3] = std::max(l.radius, 0.01f);
            u.color[i][0] = l.color.r, u.color[i][1] = l.color.g, u.color[i][2] = l.color.b, u.color[i][3] = l.spot ? 1.0f : 0.0f;
            u.dir[i][0] = l.direction.x, u.dir[i][1] = l.direction.y, u.dir[i][2] = l.direction.z, u.dir[i][3] = l.cosOuter;
            u.cone[i][0] = std::max(l.cosInner, l.cosOuter + 1e-3f);
        }
        if (std::memcmp(&u, &lastLights_, sizeof(u)) != 0) lastLights_ = u, glNamedBufferSubData(lightsUbo_, 0, sizeof(u), &u);
    }
    void setFog(const FogSettings& fog) override {
        fog_ = fog;
        volumeDirty_ = true;
    }
    void setScatterLights(const std::vector<ScatterLight>& lights) override {
        scatterLights_ = lights;
        volumeDirty_ = true;
    }
    void setAnisotropy(float samples) override {
        anisotropy_ = std::clamp(samples, 1.0f, std::max(1.0f, maxAnisotropy_));
        textures_.forEach([&](GLuint tex) { glTextureParameterf(tex, GL_TEXTURE_MAX_ANISOTROPY, anisotropy_); });
    }
    void setMipmaps(bool on) override {
        mipmaps_ = on;
        textures_.forEach([&](GLuint tex) {
            glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, mipmaps_ ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST);
        });
    }
    void setLodBias(float bias) override {
        lodBias_ = std::clamp(bias, -4.0f, 4.0f);
        textures_.forEach([&](GLuint tex) { glTextureParameterf(tex, GL_TEXTURE_LOD_BIAS, lodBias_); });
    }
    void setLightLevels(int levels) override { lightLevels_ = levels; }
    void setBrightness(float gamma) override { brightness_ = std::clamp(gamma, 0.2f, 4.0f); }
    void setContrast(float factor) override { contrast_ = std::clamp(factor, 0.0f, 16.0f); }
    void setEffectsTime(float seconds) override {
        if (seconds != effectsTime_) effectsTime_ = seconds, volumeDirty_ = true;
    }

    void drawMesh(MeshHandle meshHandle, TextureHandle textureHandle, const glm::mat4& model,
                  const glm::vec4& tint) override {
        drawWorldMesh(meshHandle, textureHandle, model, tint, 1.0f);
    }
    void drawMeshDithered(MeshHandle meshHandle, TextureHandle textureHandle, const glm::mat4& model,
                          const glm::vec4& tint, float coverage) override {
        drawWorldMesh(meshHandle, textureHandle, model, tint, std::clamp(coverage, 0.0f, 1.0f));
    }
    void drawMeshLit(MeshHandle meshHandle, TextureHandle textureHandle, const glm::mat4& model, const glm::vec4& tint,
                     float coverage) override {
        drawWorldMesh(meshHandle, textureHandle, model, tint, std::clamp(coverage, 0.0f, 1.0f), true);
    }
    void drawMeshBlended(MeshHandle meshHandle, TextureHandle textureHandle, const glm::mat4& model, const glm::vec4& tint,
                         float opacity, bool lit) override {
        pass_.draw(stageIds_.world);
        if (opacity <= 0.0f || !meshes_.get(meshHandle) || passHidden(stageIds_.world)) return;
        if (opacity >= 1.0f) return drawWorldMesh(meshHandle, textureHandle, model, tint, 1.0f, lit);
        const float depth = glm::dot(glm::vec3(model[3]) - camera_.position, camera_.forward());
        blended_.push_back({meshHandle, textureHandle, model, tint, opacity, lit, depth});
    }
    // The queued blended meshes, farthest first, over everything solid drawn so far in this view; they
    // test depth but do not write it, and keep the target's alpha (blending colour only).
    void flushBlended() {
        if (blended_.empty()) return;
        DANGINE_ZONE(render::stage::kWorld);
        std::stable_sort(blended_.begin(), blended_.end(), [](const BlendedItem& a, const BlendedItem& b) { return a.depth > b.depth; });
        glBindFramebuffer(GL_FRAMEBUFFER, drawFbo_);
        applyViewport();
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
        for (const BlendedItem& it : blended_) {
            drawWorldMesh(it.mesh, it.texture, it.model, it.tint, 1.0f, it.lit, it.opacity);
            ++stats_.blendedMeshes;
        }
        blended_.clear();
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        glProgramUniform1f(worldProgram_, 9, 1.0f);
    }
    void drawWorldMesh(MeshHandle meshHandle, TextureHandle textureHandle, const glm::mat4& model,
                       const glm::vec4& tint, float coverage, bool forceLit = false, float opacity = 1.0f) {
        pass_.draw(stageIds_.world);
        GLMesh* mesh = meshes_.get(meshHandle);
        if (!mesh || passHidden(stageIds_.world)) return;
        GLuint* tex = textures_.get(textureHandle);

        // A line mesh (MeshData::lines) is drawn as lines, a few centimetres toward the eye so lines lying
        // on a surface (a grid on the ground) do not fight it for depth.
        const bool lines = mesh->mode == GL_LINES;
        setWorldUniforms(lines ? glm::translate(glm::mat4(1.0f), -camera_.forward() * 0.04f) * model : model, tint);
        glProgramUniform1f(worldProgram_, 3, coverage);
        glProgramUniform1f(worldProgram_, 4, mesh->lit || forceLit ? 1.0f : 0.0f);
        glProgramUniform1f(worldProgram_, 9, opacity);
        glPolygonMode(GL_FRONT_AND_BACK, wireframe_ ? GL_LINE : GL_FILL);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(opacity < 1.0f ? GL_FALSE : GL_TRUE); // a blended mesh hides nothing behind it
        glEnable(GL_CULL_FACE); // counter-clockwise front faces (GL default; grid-map winding is unit tested)
        glCullFace(GL_BACK);
        glUseProgram(worldProgram_);
        glBindTextureUnit(0, tex ? *tex : whiteTex_);
        glBindVertexArray(mesh->vao);
        glDrawElements(mesh->mode, mesh->indexCount, GL_UNSIGNED_INT, nullptr);
        ++stats_.drawCalls;
        if (!lines) stats_.triangles += static_cast<std::uint32_t>(mesh->indexCount / 3);
    }

    glm::mat4 viewProjection() const override { return cameraProjection(camera_, viewAspect()) * camera_.view(); }

    // Queues an overlay item as the world is drawn now (the camera, the viewport's place in the frame) into
    // the debug target's list (C1) or the editor target's (D1). Ignored inside a sub-viewport
    // (documented) or for an unknown mesh.
    void queueOverlay(bool debug, MeshHandle mesh, const glm::mat4& model, const glm::vec4& color, bool wire, MeshHandle edges, TextureHandle texture = 0) {
        if (offscreen_.texture || !meshes_.get(mesh)) return;
        OverlayItem it;
        it.mesh = mesh;
        it.model = model;
        it.color = color;
        it.viewProj = cameraProjection(camera_, viewAspect()) * camera_.view(); // as the world is drawn
        // The light sits over the viewer's left shoulder, so handles look alike from every side.
        it.light = glm::normalize(-0.35f * camera_.right() + 0.8f * camera_.up() - 0.5f * camera_.forward());
        const float fw = static_cast<float>(drawW_), fh = static_cast<float>(drawH_);
        it.rect = {vp_.x / fw, (drawH_ - vp_.y - vp_.height) / fh, vp_.width / fw, vp_.height / fh}; // GL, bottom-up
        it.depth = glm::dot(glm::vec3(model[3]) - camera_.position, camera_.forward());
        it.wire = wire, it.edges = edges, it.texture = texture;
        (debug ? debug_ : overlay_).push_back(it);
    }
    void editorMesh(MeshHandle mesh, const glm::mat4& model, const glm::vec4& color) override { // D1 (EditorOverlay::mesh)
        pass_.draw(stageIds_.editorOverlay);
        if (render::stageShown(stageIds_.editorOverlay)) queueOverlay(false, mesh, model, color, false, 0);
    }
    void editorMeshTextured(MeshHandle mesh, TextureHandle texture, const glm::mat4& model, const glm::vec4& color) override { // D1 (EditorOverlay::textured)
        pass_.draw(stageIds_.editorOverlay);
        if (render::stageShown(stageIds_.editorOverlay)) queueOverlay(false, mesh, model, color, false, 0, texture);
    }
    void editorWire(MeshHandle mesh, const glm::mat4& model, const glm::vec4& color, MeshHandle edges) override { // D1 (EditorOverlay::wire)
        pass_.draw(stageIds_.editorOverlay);
        if (render::stageShown(stageIds_.editorOverlay)) queueOverlay(false, mesh, model, color, true, edges);
    }
    void drawDebugWire(MeshHandle mesh, const glm::mat4& model, const glm::vec4& color, MeshHandle edges) override {
        pass_.draw(stageIds_.worldDebug);
        queueOverlay(true, mesh, model, color, true, edges); // r_debug_draw and r_show_collision decide, not the scene tree
    }
    void setScreenDebug(std::function<void(const ScreenDebugFrame&)> draw) override { screenDebug_ = std::move(draw); }

    // C2 screen debug: the hook draws on its canvas (the engine's 2D batch, debugUi_), which goes into the
    // debug target over C1's wires (`clear`: C1 drew nothing, so clear it first). `picture` is in area
    // pixels (GL rows), `frame` where the whole frame lies in them. The canvas is the target's pixels, one
    // to one (window pixels, or the studio view's); only the text is drawn larger, kScreenDebugText window
    // points a text pixel, rounded to whole pixels so its strokes stay square. False when it drew nothing.
    static constexpr float kScreenDebugText = 2.0f;
    bool drawScreenDebug(const Viewport& picture, const glm::vec4& frame, bool clear) {
        const int w = picture.width, h = picture.height;
        const float density = SDL_GetWindowPixelDensity(window_);
        const float textScale = std::max(1.0f, std::round(kScreenDebugText * (density > 0.0f ? density : 1.0f)));
        const glm::vec2 canvas(static_cast<float>(w), static_cast<float>(h));
        const float fx = frame.x - static_cast<float>(picture.x), fyGl = frame.y - static_cast<float>(picture.y);
        const glm::vec4 shown(fx, static_cast<float>(h) - fyGl - frame.w, frame.z, frame.w); // from the top
        debugUi_.clear();
        debugUi_.keepTexts(false); // nothing reads its texts (ui_text reads the HUD and UI batches)
        screenDebugCanvas_ = canvas;
        {
            DANGINE_ZONE("screen debug hook");
            pass_.openScreenDebug(); // guard 3: C2's canvas takes draws only in here
            screenDebug_({canvas2D(Canvas2DStage::ScreenDebug), canvas, shown, textScale});
            pass_.closeScreenDebug();
        }
        if (debugUi_.vertices().empty()) return false;
        ensureOverlayTarget(w, h);
        if (!render::PassGuard::devTarget(render::Group::Debug, debugFbo_, viewFbo_, fbo_)) return false;
        glBindFramebuffer(GL_FRAMEBUFFER, debugFbo_);
        glViewport(0, 0, w, h);
        if (clear) {
            const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            glClearNamedFramebufferfv(debugFbo_, GL_COLOR, 0, zero);
        }
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        drawUI(debugUi_, canvas, true); // premultiplied, as the wires accumulate
        debugUi_.clear();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return true;
    }
    std::uintptr_t viewportTexture() const override { return viewTex_; }
    std::uintptr_t displayTexture() const override { return displayChosen_ ? displayTex_ : viewTex_; }

    void drawSprite(TextureHandle texture, const glm::vec3& position, glm::vec2 size, const glm::vec4& uvRect,
                    const glm::vec4& tint, const SpriteStyle& style) override {
        pass_.draw(style.smooth ? stageIds_.smooth : stageIds_.sprites);
        if (passHidden(style.smooth ? stageIds_.smooth : stageIds_.sprites)) return;
        (style.smooth ? smoothSprites_ : sprites_).push_back({texture, position, size, uvRect, tint, style});
    }

    void drawRect2D(Canvas2DStage stage, float x, float y, float w, float h, const glm::vec4& color) override {
        canvasPass(stage);
        if (!uiHidden(stage)) ui(stage).rect(x, y, w, h, color);
    }
    void drawText2D(Canvas2DStage stage, float x, float y, std::string_view text, const glm::vec4& color, float scale) override {
        canvasPass(stage);
        if (!uiHidden(stage)) ui(stage).text(x, y, text, color, scale);
    }
    void drawImage2D(Canvas2DStage stage, TextureHandle texture, float x, float y, float w, float h, const glm::vec4& uvRect,
                     const glm::vec4& tint, bool blended) override {
        canvasPass(stage);
        if (texture && !uiHidden(stage)) ui(stage).image(texture, x, y, w, h, uvRect, tint, blended);
    }
    void drawTriangles2D(Canvas2DStage stage, TextureHandle texture, std::span<const Vertex2D> vertices, std::span<const int> indices,
                         glm::vec2 offset) override {
        canvasPass(stage);
        if (!uiHidden(stage)) ui(stage).triangles(texture, vertices, indices, offset);
    }
    void setClip2D(Canvas2DStage stage, const glm::vec4& rect) override { ui(stage).setClip(rect); }
    void setScreenCanvas(glm::vec2 size) override { screenCanvas_ = glm::max(size, glm::vec2(0.0f)); }
    glm::vec2 screenCanvas() const override { return screenCanvas_; }
    glm::vec2 screenLayerPixels() const override { return screenLayerPx_; }
    void setMainSubViewport(const MainSubViewport& settings) override { main_ = settings; }
    MainSubViewport mainSubViewport() const override { return main_; }
    void reserveTarget(int w, int h) override {
        reserveW_ = std::clamp(w, 0, 4096), reserveH_ = std::clamp(h, 0, 4096);
    }
    glm::ivec2 targetCapacity() const override { return {texW_, texH_}; }
    std::uint32_t targetAllocations() const override { return targetAllocs_; }
    glm::vec2 frameTextureExtent() const override {
        return {texW_ > 0 ? static_cast<float>(width_) / static_cast<float>(texW_) : 1.0f,
                texH_ > 0 ? static_cast<float>(height_) / static_cast<float>(texH_) : 1.0f};
    }
    std::vector<UITextItem> lastFrameText() const override { return lastText_; }

    RenderStats lastFrameStats() const override { return lastStats_; }
    ResourceStats resourceStats() const override { return resources_; }

    void endFrame(ImDrawData* imgui, bool integerScale, const Viewport& area, bool toWindow) override {
        pass_.closeFrame(); // guard 3: the frame's draws are in; none until the next beginFrame
        DANGINE_ASSERT(!offscreen_.texture, "a sub-viewport left open at the end of the frame: call endSubViewport after its draws");
        if (offscreen_.texture) endSubViewport(); // a forgotten endSubViewport
        // The viewport (B): every frame with an area renders its picture into viewTex_ at the area's
        // size; the game window gets a copy of it (toWindow), or the app shows viewTex_ itself.
        const bool picture = area.width > 0 && area.height > 0;
        if (!picture) { // no picture to put the smooth sprites stage over: drawn into the frame like any sprite
            for (SpriteItem& it : smoothSprites_) it.style.smooth = false, sprites_.push_back(std::move(it));
            smoothSprites_.clear();
        }
        flushSprites();
        const Camera frameCamera = camera_; // the frame's (snapped) camera, for the smooth sprites stage
        flushUI(); // (back to solid polygons for the blit and ImGui)
        stats_.hudVertices = static_cast<std::uint32_t>(screenUi_.vertices().size()); // drawn after the blit
        stats_.overlayVertices = static_cast<std::uint32_t>(overlaysUi_.vertices().size());
        stats_.debugItems = picture ? static_cast<std::uint32_t>(debug_.size()) : 0;
        lastStats_ = stats_;
        int ww = 0, wh = 0;
        SDL_GetWindowSizeInPixels(window_, &ww, &wh);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, ww, wh);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);

        // The shown part of the frame (setMainSubViewport) letterboxed into the area, and the whole frame mapped
        // the same way: the overlay is drawn at the whole frame's size so it lines up with the world.
        const BlitPlacement place = placeBlit(width_, height_, main_.shown, area.width, area.height, integerScale);
        const Viewport& vp = place.picture; // in the viewport's pixels (GL rows)
        const int frameW = static_cast<int>(std::lround(place.frame.z)), frameH = static_cast<int>(std::lround(place.frame.w));
        if (picture) ensureViewport(area.width, area.height);
        // Overlay meshes: over the picture, drawn at its own size, where the whole frame lies (exactly,
        // sub-pixel offsets included: they track the picture as it zooms and shifts).
        const bool overlay = !overlay_.empty() && picture && frameW > 0 && frameH > 0;
        const bool wires = !debug_.empty() && picture && frameW > 0 && frameH > 0;
        if (wires) { // C1 world debug into the debug target: never into B, composited for display below
            DANGINE_ZONE(render::stage::kWorldDebug);
            renderOverlay(debug_, debugFbo_, vp, place.frame);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
        }
        bool screen = false;
        if (screenDebug_ && picture && vp.width > 0 && vp.height > 0) { // C2 screen debug over them
            DANGINE_ZONE(render::stage::kScreenDebug);
            screen = drawScreenDebug(vp, place.frame, !wires);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glDisable(GL_SCISSOR_TEST);
        }
        const bool debug = wires || screen; // C has something to show this frame
        debugDrawn_ = debug;
        if (overlay) { // D1 editor overlay into the editor target: never into B, composited for display below
            DANGINE_ZONE(render::stage::kEditorOverlay);
            renderOverlay(overlay_, ovResolveFbo_, vp, place.frame);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
        }
        editorDrawn_ = overlay;
        if (picture) {
            glBindFramebuffer(GL_FRAMEBUFFER, viewFbo_);
            glViewport(0, 0, viewW_, viewH_);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            if (render::stageShown(stageIds_.picture)) { // B5; hidden: B is black under its other stages
                DANGINE_ZONE(render::stage::kPicture);
                glViewport(vp.x, vp.y, vp.width, vp.height);
                glm::vec4 src = main_.shown;
                if (src.z <= 0.0f || src.w <= 0.0f) src = {0.0f, 0.0f, static_cast<float>(width_), static_cast<float>(height_)};
                const bool smooth = main_.upscale == Upscale::SmoothPixel;
                glProgramUniform4f(blitProgram_, 0, src.x, static_cast<float>(height_) - src.y - src.w, src.z, src.w); // GL rows
                glProgramUniform2f(blitProgram_, 1, static_cast<float>(width_), static_cast<float>(height_));
                glProgramUniform1i(blitProgram_, 2, smooth ? 1 : 0);
                glProgramUniform1f(blitProgram_, 3, contrast_);
                glUseProgram(blitProgram_);
                glBindTextureUnit(0, colorTex_);
                glBindSampler(0, smooth ? linearSampler_ : 0);
                glBindVertexArray(emptyVao_);
                glDrawArrays(GL_TRIANGLES, 0, 3);
                glBindSampler(0, 0);
            }
            if (!smoothSprites_.empty() && vp.width > 0 && vp.height > 0) { // the smooth sprites stage over the world
                DANGINE_ZONE(render::stage::kSmoothSprites); // B6
                renderSmoothSprites(vp, place.frame, frameCamera);
                glBindFramebuffer(GL_FRAMEBUFFER, viewFbo_);
                glViewport(vp.x, vp.y, vp.width, vp.height);
                glDisable(GL_DEPTH_TEST);
                glDisable(GL_CULL_FACE);
                glEnable(GL_BLEND);
                glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // premultiplied (cut-out: alpha 0 or 1)
                composite(smoothTex_, false, contrast_);
                glDisable(GL_BLEND);
            }
            // The screen layers: the whole area at their own canvas, whatever the picture does; the world's
            // overlays first, the hud over them.
            const glm::vec2 screenCanvas = screenCanvas_.x > 0.0f && screenCanvas_.y > 0.0f
                                               ? screenCanvas_ : glm::vec2(static_cast<float>(area.width), static_cast<float>(area.height));
            if (!overlaysUi_.vertices().empty()) {
                DANGINE_ZONE(render::stage::kOverlays);
                glViewport(0, 0, viewW_, viewH_);
                screenLayerPx_ = {static_cast<float>(viewW_), static_cast<float>(viewH_)};
                drawUI(overlaysUi_, screenCanvas);
            }
            if (!screenUi_.vertices().empty()) {
                DANGINE_ZONE(render::stage::kHud); // B7
                glViewport(0, 0, viewW_, viewH_);
                screenLayerPx_ = {static_cast<float>(viewW_), static_cast<float>(viewH_)};
                drawUI(screenUi_, screenCanvas);
            }
            // The display: B as shown, the debug target (C) over it, then the editor target (D) over both.
            // Neither lands in B, so B stays the game's picture alone (captureViewport, a release build).
            // C and D are the picture's size and place.
            const auto compositeOver = [&](GLuint fbo, int x, int y, GLuint texture) {
                glBindFramebuffer(GL_FRAMEBUFFER, fbo);
                glViewport(x + vp.x, y + vp.y, vp.width, vp.height);
                glEnable(GL_BLEND);
                glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // premultiplied
                composite(texture);
                glDisable(GL_BLEND);
            };
            const auto compositeDevTargets = [&](GLuint fbo, int x, int y) {
                if (debug) {
                    DANGINE_ZONE(render::stage::kWorldDebug);
                    compositeOver(fbo, x, y, debugTex_);
                }
                if (overlay) {
                    DANGINE_ZONE(render::stage::kEditorOverlay);
                    compositeOver(fbo, x, y, ovResolveTex_);
                }
            };
            const bool dev = debug || overlay; // C or D has something to show over B this frame
            if (toWindow) { // the game: the viewport, pixel for pixel, at its place in the window; C and D straight over it
                glBlitNamedFramebuffer(viewFbo_, 0, 0, 0, viewW_, viewH_, area.x, area.y, area.x + viewW_, area.y + viewH_,
                                       GL_COLOR_BUFFER_BIT, GL_NEAREST);
                compositeDevTargets(0, area.x, area.y);
                displayChosen_ = false;
            } else if (dev || displayChosen_) { // the app shows displayTexture: B copied, C and D over it (and once more after
                                                // the last such frame, as ImGui recorded displayTex_ for this one)
                ensureDisplay(viewW_, viewH_);
                glBlitNamedFramebuffer(viewFbo_, displayFbo_, 0, 0, viewW_, viewH_, 0, 0, viewW_, viewH_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                compositeDevTargets(displayFbo_, 0, 0);
                displayChosen_ = dev;
            }
        } else {
            displayChosen_ = false;
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        for (UITextItem t : overlaysUi_.texts()) t.screen = true, lastText_.push_back(std::move(t));
        for (UITextItem t : screenUi_.texts()) t.screen = true, lastText_.push_back(std::move(t));
        overlaysUi_.clear();
        screenUi_.clear();
        overlay_.clear();
        debug_.clear();
        smoothSprites_.clear();

        glViewport(0, 0, ww, wh);
        if (imgui) {
            DANGINE_ZONE("imgui draw"); // C3 dev tools ui + D2 editor ui (and, until steps 8 and 9, C2 and the log HUD)
            ImGui_ImplOpenGL3_RenderDrawData(imgui);
        }
        if (wantWindow_ && ww > 0 && wh > 0) { // the back buffer, before it is presented
            wantWindow_ = false;
            const std::size_t row = static_cast<std::size_t>(ww) * 4;
            std::vector<std::uint8_t> bottomUp(row * static_cast<std::size_t>(wh));
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            glReadPixels(0, 0, ww, wh, GL_RGBA, GL_UNSIGNED_BYTE, bottomUp.data());
            windowShot_ = {};
            windowShot_.width = ww;
            windowShot_.height = wh;
            windowShot_.rgba.resize(bottomUp.size());
            for (int y = 0; y < wh; ++y) std::copy_n(bottomUp.data() + (wh - 1 - y) * row, row, windowShot_.rgba.data() + y * row);
            haveWindow_ = true;
        }
        // The swap blocks until the display takes the frame: with vsync that is mostly waiting.
        DANGINE_WAIT_ZONE(vsync_ ? "vsync wait" : "swap wait");
        SDL_GL_SwapWindow(window_);
    }

    void setVsync(bool enabled) override {
        vsync_ = enabled;
        if (!SDL_GL_SetSwapInterval(enabled ? 1 : 0)) {
            log::warn("GL: could not set swap interval: {}", SDL_GetError());
        }
    }

    void requestWindowCapture() override { wantWindow_ = true; }
    void requestWindowRead() override { wantWindow_ = true; }
    bool takeWindowRead(int& w, int& h, std::vector<std::uint8_t>& rgba) override {
        if (!haveWindow_) return false;
        haveWindow_ = false;
        w = windowShot_.width, h = windowShot_.height;
        rgba = std::move(windowShot_.rgba);
        windowShot_ = {};
        return true;
    }
    bool takeWindowCapture(CapturedImage& out) override {
        if (!haveWindow_) return false;
        haveWindow_ = false;
        out = std::move(windowShot_);
        return true;
    }

    bool capture(CapturedImage& out) override {
        if (!colorTex_) {
            return false;
        }
        out.width = width_;
        out.height = height_;
        const std::size_t row = static_cast<std::size_t>(width_) * 4;
        std::vector<std::uint8_t> bottomUp(row * static_cast<std::size_t>(height_));
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTextureSubImage(colorTex_, 0, 0, 0, 0, width_, height_, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                             static_cast<GLsizei>(bottomUp.size()), bottomUp.data()); // the frame only
        out.rgba.resize(bottomUp.size());
        for (int y = 0; y < height_; ++y) { // GL rows start at the bottom
            std::copy_n(bottomUp.data() + (height_ - 1 - y) * row, row, out.rgba.data() + y * row);
        }
        return true;
    }

    bool captureViewport(CapturedImage& out) override {
        if (!viewTex_ || viewW_ <= 0 || viewH_ <= 0) return false;
        out.width = viewW_;
        out.height = viewH_;
        const std::size_t row = static_cast<std::size_t>(viewW_) * 4;
        std::vector<std::uint8_t> bottomUp(row * static_cast<std::size_t>(viewH_));
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTextureSubImage(viewTex_, 0, 0, 0, 0, viewW_, viewH_, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                             static_cast<GLsizei>(bottomUp.size()), bottomUp.data());
        out.rgba.resize(bottomUp.size());
        for (int y = 0; y < viewH_; ++y) std::copy_n(bottomUp.data() + (viewH_ - 1 - y) * row, row, out.rgba.data() + y * row);
        return true;
    }

    bool captureDisplay(CapturedImage& out) override {
        if (!displayChosen_ || displayW_ <= 0 || displayH_ <= 0) return false; // the display is B itself
        out.width = displayW_;
        out.height = displayH_;
        const std::size_t row = static_cast<std::size_t>(displayW_) * 4;
        std::vector<std::uint8_t> bottomUp(row * static_cast<std::size_t>(displayH_));
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTextureSubImage(displayTex_, 0, 0, 0, 0, displayW_, displayH_, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                             static_cast<GLsizei>(bottomUp.size()), bottomUp.data());
        out.rgba.resize(bottomUp.size());
        for (int y = 0; y < displayH_; ++y) std::copy_n(bottomUp.data() + (displayH_ - 1 - y) * row, row, out.rgba.data() + y * row);
        return true;
    }

    bool captureDebug(CapturedImage& out) override { return debugDrawn_ && readTarget(debugTex_, out); }   // nothing in C last frame: false
    bool captureEditor(CapturedImage& out) override { return editorDrawn_ && readTarget(ovResolveTex_, out); } // nothing in D: false
    // A dev target (C's or D's texture, the picture's size) read back, top row first.
    bool readTarget(GLuint texture, CapturedImage& out) {
        if (ovW_ <= 0 || ovH_ <= 0) return false;
        out.width = ovW_;
        out.height = ovH_;
        const std::size_t row = static_cast<std::size_t>(ovW_) * 4;
        std::vector<std::uint8_t> bottomUp(row * static_cast<std::size_t>(ovH_));
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glGetTextureSubImage(texture, 0, 0, 0, 0, ovW_, ovH_, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                             static_cast<GLsizei>(bottomUp.size()), bottomUp.data());
        out.rgba.resize(bottomUp.size());
        for (int y = 0; y < ovH_; ++y) std::copy_n(bottomUp.data() + (ovH_ - 1 - y) * row, row, out.rgba.data() + y * row);
        return true;
    }

    void setSmoothProbe(bool on) override { smoothProbe_ = on; }
    void setWireframe(bool on) override {
        if (on != wireframe_) flushSprites();
        wireframe_ = on;
    }
    std::uintptr_t frameTexture() const override { return colorTex_; }
    int targetWidth() const override { return width_; }
    int targetHeight() const override { return height_; }
    glm::vec2 uiSize() const override {
        return {static_cast<float>(width_) / static_cast<float>(uiScale_),
                static_cast<float>(height_) / static_cast<float>(uiScale_)};
    }
    std::string apiInfo() const override { return std::format("OpenGL {} / {}", version_, renderer_); }

private:
    static void setWorldAttribs(GLuint vao) {
        const auto attrib = [&](GLuint index, GLint size, std::size_t offset) {
            glEnableVertexArrayAttrib(vao, index);
            glVertexArrayAttribFormat(vao, index, size, GL_FLOAT, GL_FALSE, static_cast<GLuint>(offset));
            glVertexArrayAttribBinding(vao, index, 0);
        };
        attrib(0, 3, offsetof(Vertex, position));
        attrib(1, 3, offsetof(Vertex, normal));
        attrib(2, 2, offsetof(Vertex, uv));
        attrib(3, 4, offsetof(Vertex, color));
    }

    float viewAspect() const { return static_cast<float>(vp_.width) / static_cast<float>(std::max(vp_.height, 1)); }
    // vp_ is top-left based like the UI; GL counts rows from the bottom.
    void applyViewport() { glViewport(vp_.x, drawH_ - vp_.y - vp_.height, vp_.width, vp_.height); }

    void setWorldUniforms(const glm::mat4& model, const glm::vec4& tint = glm::vec4(1.0f)) {
        // Per-camera blocks are rewritten only when they change: rewriting a buffer the GPU may
        // still read is a copy or a stall on some drivers (Mesa over D3D12: ~55 us a draw).
        const WorldVertexUniforms vs{cameraProjection(camera_, viewAspect()) * camera_.view()};
        // Orthographic views get no fog (it measures distance from the eye, see Camera::ortho) unless the
        // fog asks for it (an iso game's camera): then measured along the view axis.
        const bool orthoFog = camera_.ortho && fog_.inOrtho;
        const float fogStart = camera_.ortho && !orthoFog ? 1e9f : fog_.start, fogEnd = camera_.ortho && !orthoFog ? 2e9f : fog_.end;
        const glm::vec3 fwd = camera_.forward();
        const WorldFragmentUniforms fs{{fog_.color.r, fog_.color.g, fog_.color.b, 1.0f},
                                       {fogStart, fogEnd, static_cast<float>(lightLevels_), brightness_},
                                       {light_.ambient.r, light_.ambient.g, light_.ambient.b, 1.0f},
                                       {light_.sunColor.r, light_.sunColor.g, light_.sunColor.b, 1.0f},
                                       {light_.toSun.x, light_.toSun.y, light_.toSun.z, 0.0f},
                                       {fwd.x, fwd.y, fwd.z, orthoFog ? 1.0f : 0.0f}};
        if (std::memcmp(&vs, &lastVs_, sizeof(vs)) != 0) lastVs_ = vs, glNamedBufferSubData(worldVsUbo_, 0, sizeof(vs), &vs);
        if (std::memcmp(&fs, &lastFs_, sizeof(fs)) != 0) lastFs_ = fs, glNamedBufferSubData(worldFsUbo_, 0, sizeof(fs), &fs);
        glProgramUniformMatrix4fv(worldProgram_, 0, 1, GL_FALSE, &model[0][0]);
        glProgramUniform4f(worldProgram_, 1, tint.r, tint.g, tint.b, tint.a);
        glProgramUniform1f(worldProgram_, 2, 0.0f); // no flash (sprite ranges set their own)
        glProgramUniform1f(worldProgram_, 3, 1.0f); // solid (drawMeshDithered sets its own)
        glProgramUniform1f(worldProgram_, 4, 0.0f); // not lit (drawWorldMesh sets a lit mesh's)
        glProgramUniform1f(worldProgram_, 9, 1.0f); // opaque (flushBlended's draws set their own)
        if (volumeDirty_) {
            volumeDirty_ = false;
            VolumeUniforms v{};
            const float t = effectsTime_ >= 0.0f ? effectsTime_ : std::chrono::duration<float>(std::chrono::steady_clock::now() - started_).count();
            v.cameraPos[0] = camera_.position.x, v.cameraPos[1] = camera_.position.y, v.cameraPos[2] = camera_.position.z;
            v.cameraPos[3] = t;
            v.volume[0] = camera_.ortho ? 0.0f : fog_.density, v.volume[1] = fog_.heightBase;
            v.volume[2] = fog_.heightFalloff, v.volume[3] = camera_.ortho ? 0.0f : fog_.scatter;
            const int n = std::min<int>(static_cast<int>(scatterLights_.size()), kMaxScatterLights);
            v.counts[0] = static_cast<float>(n);
            for (int i = 0; i < n; ++i) {
                const ScatterLight& l = scatterLights_[static_cast<std::size_t>(i)];
                v.lightPos[i][0] = l.position.x, v.lightPos[i][1] = l.position.y, v.lightPos[i][2] = l.position.z;
                v.lightPos[i][3] = l.radius;
                v.lightColor[i][0] = l.color.r, v.lightColor[i][1] = l.color.g, v.lightColor[i][2] = l.color.b;
            }
            glNamedBufferSubData(volumeUbo_, 0, sizeof(v), &v);
        }
    }

    // The view's queued sprites, then its blended meshes over them (both drawn under the camera, lights
    // and target they were queued under: every change of those flushes first).
    void flushSprites() {
        drawQueuedSprites();
        flushBlended();
    }
    void drawQueuedSprites() {
        if (sprites_.empty()) return;
        DANGINE_ZONE(render::stage::kSprites); // A3
        stats_.sprites += static_cast<std::uint32_t>(sprites_.size());
        buildSpriteVertices(std::move(sprites_), camera_, spriteVerts_, spriteRanges_);
        sprites_.clear();
        glBindFramebuffer(GL_FRAMEBUFFER, drawFbo_);
        applyViewport();
        glNamedBufferData(spriteVbo_, static_cast<GLsizeiptr>(spriteVerts_.size() * sizeof(Vertex)),
                          spriteVerts_.data(), GL_STREAM_DRAW);
        setWorldUniforms(glm::mat4(1.0f));
        glPolygonMode(GL_FRONT_AND_BACK, wireframe_ ? GL_LINE : GL_FILL);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        glDisable(GL_CULL_FACE);
        glUseProgram(worldProgram_);
        glBindVertexArray(spriteVao_);
        for (const SpriteRange& range : spriteRanges_) {
            GLuint* tex = textures_.get(range.texture);
            glBindTextureUnit(0, tex ? *tex : 0);
            glProgramUniform1f(worldProgram_, 2, range.flash);
            glDrawArrays(GL_TRIANGLES, range.first, range.count);
            if (range.flash > 0.0f) stats_.flashedSprites += static_cast<std::uint32_t>(range.count / 6);
            ++stats_.drawCalls;
            stats_.triangles += static_cast<std::uint32_t>(range.count / 3);
        }
    }

    struct OverlayItem; // (below, with the members)
    // A list of overlay items into the texture behind `resolveFbo` (ovResolveFbo_ for the editor's, debugFbo_
    // for C's; premultiplied alpha, w x h), through the multisampled colour + depth target they share.
    // At the picture's size (`picture`, area pixels, GL rows); `frame` is where the whole frame lies in
    // the same pixels (fractional). Each item's projection is mapped from its place in the frame to the
    // picture, so no rounding moves it off the picture underneath.
    void renderOverlay(std::vector<OverlayItem>& items, GLuint resolveFbo, const Viewport& picture, const glm::vec4& frame) {
        const int w = picture.width, h = picture.height;
        ensureOverlayTarget(w, h);
        const render::Group group = resolveFbo == debugFbo_ ? render::Group::Debug : render::Group::Editor;
        if (!render::PassGuard::devTarget(group, resolveFbo, viewFbo_, fbo_) || !render::PassGuard::devTarget(group, ovFbo_, viewFbo_, fbo_)) return;
        glBindFramebuffer(GL_FRAMEBUFFER, ovFbo_);
        glDisable(GL_SCISSOR_TEST);
        glDepthMask(GL_TRUE);
        const float clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f}, depth = 1.0f;
        glClearNamedFramebufferfv(ovFbo_, GL_COLOR, 0, clearColor);
        glClearNamedFramebufferfv(ovFbo_, GL_DEPTH, 0, &depth);
        // Wire first, then opaque meshes (writing depth), then translucent far to near (testing,
        // not writing).
        std::stable_sort(items.begin(), items.end(), [](const OverlayItem& a, const OverlayItem& b) {
            if (a.wire != b.wire) return a.wire;
            const bool ta = a.color.a < 1.0f, tb = b.color.a < 1.0f;
            if (ta != tb) return tb;
            return ta && a.depth > b.depth;
        });
        glViewport(0, 0, w, h);
        const auto place = [](const OverlayItem&) {}; // every item: the whole target, its place in its projection
        // Clip space of an item's viewport (its rect of the frame) to clip space of the picture.
        const auto toPicture = [&](const glm::vec4& rect) {
            const float sx = rect.z * frame.z, sy = rect.w * frame.w;                      // its size, pixels
            const float x0 = frame.x + rect.x * frame.z - static_cast<float>(picture.x); // its corner from the picture's
            const float y0 = frame.y + rect.y * frame.w - static_cast<float>(picture.y);
            glm::mat4 m(1.0f);
            m[0][0] = sx / static_cast<float>(w);
            m[1][1] = sy / static_cast<float>(h);
            m[3][0] = (2.0f * x0 + sx) / static_cast<float>(w) - 1.0f;
            m[3][1] = (2.0f * y0 + sy) / static_cast<float>(h) - 1.0f;
            return m;
        };
        const auto draw = [&](const OverlayItem& it, const GLMesh& mesh) {
            const glm::mat4 viewProj = toPicture(it.rect) * it.viewProj;
            glProgramUniformMatrix4fv(overlayProgram_, 0, 1, GL_FALSE, &it.model[0][0]);
            glProgramUniformMatrix4fv(overlayProgram_, 1, 1, GL_FALSE, &viewProj[0][0]);
            glProgramUniform4f(overlayProgram_, 2, it.color.r, it.color.g, it.color.b, it.color.a);
            glProgramUniform3f(overlayProgram_, 3, it.light.x, it.light.y, it.light.z);
            const GLuint* tex = it.texture ? textures_.get(it.texture) : nullptr;
            glProgramUniform1i(overlayProgram_, 5, tex ? 1 : 0);
            if (tex) glBindTextureUnit(0, *tex);
            glBindVertexArray(mesh.vao);
            glDrawElements(mesh.mode, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
        };
        glUseProgram(overlayProgram_);
        const auto wireEnd = std::find_if(items.begin(), items.end(), [](const OverlayItem& it) { return !it.wire; });
        if (wireEnd != items.begin()) { // the wire: the surfaces' depth (pushed back a little), then their edges
            glEnable(GL_DEPTH_TEST);
            glDisable(GL_CULL_FACE);
            glDisable(GL_BLEND);
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(1.0f, 1.0f);
            glDepthFunc(GL_LESS);
            glDepthMask(GL_TRUE);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            glProgramUniform1i(overlayProgram_, 4, 1);
            for (auto i = items.begin(); i != wireEnd; ++i) {
                if (const GLMesh* mesh = meshes_.get(i->mesh)) place(*i), draw(*i, *mesh);
            }
            glDisable(GL_POLYGON_OFFSET_FILL);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glEnable(GL_BLEND);
            glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            glDepthFunc(GL_LEQUAL);
            glDepthMask(GL_FALSE);
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            for (auto i = items.begin(); i != wireEnd; ++i) {
                if (i->color.a <= 0.0f) continue; // only hides what is behind it
                const GLMesh* lines = i->edges ? meshes_.get(i->edges) : meshes_.get(i->mesh); // its edges, or every triangle's
                if (!lines) continue;
                glProgramUniform1i(overlayProgram_, 4, lines->mode == GL_LINES ? 2 : 1); // a line list's vertex colours count (draw.h's batch)
                place(*i), draw(*i, *lines);
            }
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            glProgramUniform1i(overlayProgram_, 4, 0);
            glDepthMask(GL_TRUE); // (a clear honours the mask)
            glClearNamedFramebufferfv(ovFbo_, GL_DEPTH, 0, &depth); // the meshes go on top of it all
        }
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LESS);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glEnable(GL_BLEND); // accumulates premultiplied colour over the transparent clear
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        for (auto i = wireEnd; i != items.end(); ++i) {
            const GLMesh* mesh = meshes_.get(i->mesh);
            if (!mesh) continue; // destroyed since it was queued
            place(*i);
            glDepthMask(i->color.a >= 1.0f ? GL_TRUE : GL_FALSE);
            draw(*i, *mesh);
        }
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glBlitNamedFramebuffer(ovFbo_, resolveFbo, 0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }

    // Draws ovResolveTex_ over the bound framebuffer's viewport (same size): premultiplied, or
    // (straight) with the alpha divided back out.

    // Draws a picture-sized texture over the bound framebuffer's viewport (premultiplied, or straight).
    void composite(GLuint texture, bool straight = false, float contrast = 1.0f) {
        glUseProgram(compositeProgram_);
        glProgramUniform1i(compositeProgram_, 0, straight ? 1 : 0);
        glProgramUniform1f(compositeProgram_, 1, contrast);
        glBindTextureUnit(0, texture);
        glBindVertexArray(emptyVao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // The smooth sprites stage into smoothTex_ (the picture's size, `picture` in area pixels, GL rows; `frame`
    // where the whole world frame lies in the same pixels, sub-pixel shift included). Its sprites go
    // through the frame's camera mapped onto the picture, so they stand where the world shows them,
    // but at window pixels: never snapped to the frame's texels. The world shader's player mode samples
    // their art as hard texels and drops pixels the frame's depth has nearer.
    void renderSmoothSprites(const Viewport& picture, const glm::vec4& frame, const Camera& camera) {
        const int w = std::clamp(picture.width, 1, 8192), h = std::clamp(picture.height, 1, 8192);
        if (w != smoothW_ || h != smoothH_) {
            smoothW_ = w, smoothH_ = h;
            glDeleteTextures(1, &smoothTex_);
            glCreateTextures(GL_TEXTURE_2D, 1, &smoothTex_);
            glTextureStorage2D(smoothTex_, 1, GL_RGBA8, w, h);
            glTextureParameteri(smoothTex_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTextureParameteri(smoothTex_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glNamedFramebufferTexture(smoothFbo_, GL_COLOR_ATTACHMENT0, smoothTex_, 0);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, smoothFbo_);
        glViewport(0, 0, w, h);
        glDisable(GL_SCISSOR_TEST);
        const float clear[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        glClearNamedFramebufferfv(smoothFbo_, GL_COLOR, 0, clear);
        // Far to near: no depth buffer of its own, the nearer layer (the torso) drawn last.
        const glm::vec3 fwd = camera.forward();
        std::stable_sort(smoothSprites_.begin(), smoothSprites_.end(), [&](const SpriteItem& a, const SpriteItem& b) {
            return glm::dot(a.position, fwd) - a.style.depthOffset > glm::dot(b.position, fwd) - b.style.depthOffset;
        });
        const auto tracked = std::find_if(smoothSprites_.begin(), smoothSprites_.end(), [](const SpriteItem& it) { return it.style.tracked; });
        const glm::vec3 firstAt = tracked != smoothSprites_.end() ? tracked->position : smoothSprites_.front().position;
        const std::uint32_t count = static_cast<std::uint32_t>(smoothSprites_.size());
        std::vector<SpriteRange> ranges;
        buildSpriteVertices(std::move(smoothSprites_), camera, spriteVerts_, ranges, true); // far to near, as sorted
        smoothSprites_.clear();
        glNamedBufferData(spriteVbo_, static_cast<GLsizeiptr>(spriteVerts_.size() * sizeof(Vertex)), spriteVerts_.data(), GL_STREAM_DRAW);
        setWorldUniforms(glm::mat4(1.0f)); // fog, light, volume as the world had them
        // The frame's clip space onto the picture.
        glm::mat4 m(1.0f);
        m[0][0] = frame.z / static_cast<float>(w);
        m[1][1] = frame.w / static_cast<float>(h);
        m[3][0] = (2.0f * (frame.x - static_cast<float>(picture.x)) + frame.z) / static_cast<float>(w) - 1.0f;
        m[3][1] = (2.0f * (frame.y - static_cast<float>(picture.y)) + frame.w) / static_cast<float>(h) - 1.0f;
        const WorldVertexUniforms vs{m * cameraProjection(camera, viewAspect()) * camera.view()};
        lastVs_ = vs;
        glNamedBufferSubData(worldVsUbo_, 0, sizeof(vs), &vs);
        const auto toPicture = [&](const glm::vec3& p) { // picture pixels, bottom-left
            const glm::vec4 c = vs.viewProj * glm::vec4(p, 1.0f);
            return glm::vec2((c.x / c.w * 0.5f + 0.5f) * static_cast<float>(w), (c.y / c.w * 0.5f + 0.5f) * static_cast<float>(h));
        };
        lastStats_.smoothSprites = count;
        // The tracked sprites' pixels: GPU queries read back a few frames on, never waited for.
        for (PixelQueries& slot : pixelQueries_) {
            if (!slot.pending || !smoothProbe_) continue;
            GLuint ready = 0;
            glGetQueryObjectuiv(slot.ids[slot.used - 1], GL_QUERY_RESULT_AVAILABLE, &ready);
            if (!ready) continue;
            std::uint32_t sum = 0;
            for (int i = 0; i < slot.used; ++i) {
                GLuint n = 0;
                glGetQueryObjectuiv(slot.ids[i], GL_QUERY_RESULT, &n);
                sum += n;
            }
            slot.pending = false;
            trackedPixels_ = sum;
        }
        lastStats_.trackedPixels = trackedPixels_;
        PixelQueries& slot = pixelQueries_[pixelSlot_];
        pixelSlot_ = (pixelSlot_ + 1) % static_cast<int>(pixelQueries_.size());
        const bool counting = smoothProbe_ && !slot.pending;
        if (counting && !slot.ids[0]) glCreateQueries(GL_SAMPLES_PASSED, static_cast<GLsizei>(slot.ids.size()), slot.ids.data());
        if (counting) slot.used = 0;
        lastStats_.smoothLayerSize = {w, h};
        lastStats_.trackedAt = toPicture(firstAt);
        lastStats_.worldOriginAt = toPicture(glm::vec3(0.0f));
        if (smoothProbe_) { // probe: the world frame's depth under the tracked sprite's point (one texel read back)
            const glm::vec4 c = vs.viewProj * glm::vec4(firstAt, 1.0f);
            const glm::vec2 pic = lastStats_.trackedAt;
            const glm::vec2 at = (pic - glm::vec2(frame.x - static_cast<float>(picture.x), frame.y - static_cast<float>(picture.y))) /
                                 glm::vec2(frame.z, frame.w) * glm::vec2(static_cast<float>(width_), static_cast<float>(height_));
            const glm::ivec2 texel = glm::clamp(glm::ivec2(glm::floor(at)), glm::ivec2(0), glm::ivec2(width_ - 1, height_ - 1));
            float d = 0.0f;
            glGetTextureSubImage(depthTex_, 0, texel.x, texel.y, 0, 1, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, sizeof(d), &d);
            lastStats_.trackedDepth = c.z / c.w; // depth 0..1 (glClipControl ZERO_TO_ONE)
            lastStats_.sceneDepthAtTracked = d;
            lastStats_.trackedTexel = texel;
        }
        glProgramUniform1i(worldProgram_, 5, 1);
        glProgramUniform4f(worldProgram_, 6, frame.x - static_cast<float>(picture.x), frame.y - static_cast<float>(picture.y), frame.z, frame.w);
        glProgramUniform2f(worldProgram_, 7, static_cast<float>(width_), static_cast<float>(height_));
        // A sprite's feet stand on the ground the frame sampled at its texel's centre: a little slack
        // (kSmoothDepthSlack metres along the view) keeps them and the blob shadow from flickering out.
        glProgramUniform1f(worldProgram_, 8, camera.ortho ? kSmoothDepthSlack / std::max(camera.farPlane - camera.nearPlane, 1e-3f) : 1e-4f);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_BLEND);
        glUseProgram(worldProgram_);
        glBindVertexArray(spriteVao_);
        glBindTextureUnit(1, depthTex_);
        glBindSampler(0, linearSampler_); // the hard-texel sampling blends across each texel edge only
        for (const SpriteRange& range : ranges) {
            GLuint* tex = textures_.get(range.texture);
            glBindTextureUnit(0, tex ? *tex : 0);
            glProgramUniform1f(worldProgram_, 2, range.flash);
            const bool count = counting && range.tracked && slot.used < static_cast<int>(slot.ids.size());
            if (count) glBeginQuery(GL_SAMPLES_PASSED, slot.ids[slot.used]);
            glDrawArrays(GL_TRIANGLES, range.first, range.count);
            if (count) glEndQuery(GL_SAMPLES_PASSED), ++slot.used;
            ++stats_.drawCalls;
            stats_.triangles += static_cast<std::uint32_t>(range.count / 3);
        }
        if (counting && slot.used == 0) trackedPixels_ = 0; // nothing tracked this frame
        slot.pending = counting && slot.used > 0;
        glBindSampler(0, 0);
        glBindTextureUnit(1, 0);
        glProgramUniform1i(worldProgram_, 5, 0);
    }

    // Sizes the viewport texture (viewTex_): mutable storage, so it keeps its id (ImGui may hold it
    // from this frame) when the area is resized.
    void ensureViewport(int w, int h) {
        w = std::clamp(w, 1, 8192), h = std::clamp(h, 1, 8192);
        if (w == viewW_ && h == viewH_) return;
        viewW_ = w, viewH_ = h;
        glBindTexture(GL_TEXTURE_2D, viewTex_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
        glNamedFramebufferTexture(viewFbo_, GL_COLOR_ATTACHMENT0, viewTex_, 0);
    }

    // Sizes the display texture (displayTex_) as the viewport's, mutable like it (ImGui holds its id).
    void ensureDisplay(int w, int h) {
        if (w == displayW_ && h == displayH_) return;
        displayW_ = w, displayH_ = h;
        glBindTexture(GL_TEXTURE_2D, displayTex_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindTexture(GL_TEXTURE_2D, 0);
        glNamedFramebufferTexture(displayFbo_, GL_COLOR_ATTACHMENT0, displayTex_, 0);
    }

    // Sizes the overlay targets: the shared multisampled one, and the editor's and the debug target's resolves.
    void ensureOverlayTarget(int w, int h) {
        w = std::clamp(w, 1, 8192), h = std::clamp(h, 1, 8192);
        if (w == ovW_ && h == ovH_) return;
        ovW_ = w, ovH_ = h;
        for (const auto& [tex, fbo] : {std::pair{ovResolveTex_, ovResolveFbo_}, std::pair{debugTex_, debugFbo_}}) {
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glBindTexture(GL_TEXTURE_2D, 0);
            glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0, tex, 0);
        }
        for (;;) { // 4x MSAA for smooth edges; plain if the driver refuses it
            glNamedRenderbufferStorageMultisample(ovColorRb_, ovSamples_, GL_RGBA8, w, h);
            glNamedRenderbufferStorageMultisample(ovDepthRb_, ovSamples_, GL_DEPTH_COMPONENT32F, w, h);
            glNamedFramebufferRenderbuffer(ovFbo_, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, ovColorRb_);
            glNamedFramebufferRenderbuffer(ovFbo_, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, ovDepthRb_);
            if (glCheckNamedFramebufferStatus(ovFbo_, GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE || ovSamples_ == 0) break;
            log::warn("GL: overlay target incomplete with {}x MSAA; without", ovSamples_);
            ovSamples_ = 0;
        }
    }

    UIBatch& ui(Canvas2DStage stage) {
        return stage == Canvas2DStage::Hud ? screenUi_ : stage == Canvas2DStage::Overlays ? overlaysUi_
             : stage == Canvas2DStage::ScreenDebug ? debugUi_ : ui_;
    }

    // The frame's 2D canvas into the frame.
    void flushUI() {
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        lastText_ = ui_.texts();
        stats_.pixel2dVertices = static_cast<std::uint32_t>(ui_.vertices().size());
        if (!ui_.vertices().empty()) {
            DANGINE_ZONE(render::stage::kPixel2d); // A4
            glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
            glViewport(0, 0, width_, height_);
            drawUI(ui_, uiSize());
        }
        ui_.clear();
    }

    // A UI batch over the bound framebuffer's viewport, which shows a canvas of `canvas` UI pixels.
    // `premultiplied`: the target keeps premultiplied colour and coverage in alpha (the debug target).
    void drawUI(const UIBatch& batch, glm::vec2 canvas, bool premultiplied = false) {
        const auto& verts = batch.vertices();
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        if (premultiplied) glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glNamedBufferData(uiVbo_, static_cast<GLsizeiptr>(verts.size() * sizeof(UIVertex)), verts.data(), GL_STREAM_DRAW);
        glUseProgram(uiProgram_);
        glBindVertexArray(uiVao_);
        for (const UIRange& range : batch.ranges()) {
            const GLuint* tex = range.texture ? textures_.get(range.texture) : nullptr;
            const float target[4] = {canvas.x, canvas.y, tex ? 1.0f : 0.0f, range.blended ? 1.0f : 0.0f};
            glNamedBufferSubData(uiUbo_, 0, sizeof(target), target);
            glBindTextureUnit(0, tex ? *tex : 0);
            if (range.clip.z > 0.0f && range.clip.w > 0.0f) { // canvas pixels (top-left origin) -> the viewport's
                GLint vp[4];
                glGetIntegerv(GL_VIEWPORT, vp);
                const float sx = static_cast<float>(vp[2]) / canvas.x, sy = static_cast<float>(vp[3]) / canvas.y;
                glEnable(GL_SCISSOR_TEST);
                glScissor(vp[0] + static_cast<GLint>(std::floor(range.clip.x * sx)),
                          vp[1] + vp[3] - static_cast<GLint>(std::ceil((range.clip.y + range.clip.w) * sy)),
                          static_cast<GLsizei>(std::ceil(range.clip.z * sx)), static_cast<GLsizei>(std::ceil(range.clip.w * sy)));
            }
            glDrawArrays(GL_TRIANGLES, range.first, range.count);
            glDisable(GL_SCISSOR_TEST);
            ++stats_.drawCalls;
        }
        glDisable(GL_BLEND);
        stats_.triangles += static_cast<std::uint32_t>(verts.size() / 3);
    }

    // Sizes the frame; reallocates the storage only when it must (reserveTarget keeps it big).
    void ensureTarget(int w, int h) {
        w = std::clamp(w, 16, 4096);
        h = std::clamp(h, 16, 4096);
        width_ = w;
        height_ = h;
        const bool reserved = reserveW_ > 0 || reserveH_ > 0;
        const int needW = std::max(w, reserveW_), needH = std::max(h, reserveH_);
        if (fbo_ && (reserved ? texW_ >= needW && texH_ >= needH : texW_ == w && texH_ == h)) {
            return;
        }
        destroyTarget();
        texW_ = needW, texH_ = needH;
        ++targetAllocs_;
        glCreateTextures(GL_TEXTURE_2D, 1, &colorTex_);
        glTextureStorage2D(colorTex_, 1, GL_RGBA8, texW_, texH_);
        glTextureParameteri(colorTex_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(colorTex_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTextureParameteri(colorTex_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTextureParameteri(colorTex_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glCreateTextures(GL_TEXTURE_2D, 1, &depthTex_); // a texture: the smooth sprites stage reads it
        glTextureStorage2D(depthTex_, 1, GL_DEPTH_COMPONENT32F, texW_, texH_);
        glTextureParameteri(depthTex_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTextureParameteri(depthTex_, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glCreateFramebuffers(1, &fbo_);
        glNamedFramebufferTexture(fbo_, GL_COLOR_ATTACHMENT0, colorTex_, 0);
        glNamedFramebufferTexture(fbo_, GL_DEPTH_ATTACHMENT, depthTex_, 0);
        if (glCheckNamedFramebufferStatus(fbo_, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            log::error("GL: low-res framebuffer incomplete");
        }
        log::info("Low-res target: {}x{} (storage {}x{})", w, h, texW_, texH_);
    }

    void destroyTarget() {
        glDeleteFramebuffers(1, &fbo_);
        glDeleteTextures(1, &colorTex_);
        glDeleteTextures(1, &depthTex_);
        fbo_ = colorTex_ = depthTex_ = 0;
    }

    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    std::string version_, renderer_;
    bool wantWindow_ = false, haveWindow_ = false;
    CapturedImage windowShot_;
    bool wireframe_ = false;
    bool vsync_ = false; // setVsync: names the swap's wait zone
    Viewport vp_; // 3D draw rectangle in target pixels, origin top-left (setViewport)
    GLuint testProgram_ = 0, blitProgram_ = 0, worldProgram_ = 0, uiProgram_ = 0, emptyVao_ = 0;
    GLuint uiUbo_ = 0, uiVbo_ = 0, uiVao_ = 0, spriteVbo_ = 0, spriteVao_ = 0, skyProgram_ = 0, skyUbo_ = 0;
    std::vector<SpriteItem> sprites_;
    struct BlendedItem {
        MeshHandle mesh;
        TextureHandle texture;
        glm::mat4 model;
        glm::vec4 tint;
        float opacity;
        bool lit;
        float depth; // along the camera's forward, for the far-to-near order
    };
    std::vector<BlendedItem> blended_; // drawMeshBlended's queue (flushBlended)
    struct OverlayItem { // drawOverlayMesh / drawDebugWire, queued for endFrame
        MeshHandle mesh = 0;
        glm::mat4 model{1.0f}, viewProj{1.0f};
        glm::vec4 color{1.0f};
        glm::vec4 rect{0.0f, 0.0f, 1.0f, 1.0f}; // the viewport's place in the frame, 0..1, GL (bottom-up)
        glm::vec3 light{0.0f, 1.0f, 0.0f};      // world space, toward the light
        float depth = 0.0f;                     // along the view axis, for sorting translucent ones
        bool wire = false;                      // drawOverlayWire: edges only, flat colour
        MeshHandle edges = 0;                   // drawOverlayWire: a line mesh drawn instead
        TextureHandle texture = 0;              // EditorOverlay::textured: sampled (0: vertex colours only)
    };
    std::vector<OverlayItem> overlay_; // D1 editor overlay (EditorOverlay): into the editor target (ovResolveTex_)
    std::vector<OverlayItem> debug_;   // C1 world debug (drawDebugWire): into the debug target
    GLuint overlayProgram_ = 0, compositeProgram_ = 0;
    // The overlay machinery: one multisampled target both lists render through, each resolved into its own texture.
    GLuint ovFbo_ = 0, ovColorRb_ = 0, ovDepthRb_ = 0, ovResolveFbo_ = 0, ovResolveTex_ = 0;
    GLuint debugFbo_ = 0, debugTex_ = 0; // the debug target (C), the picture's size, premultiplied
    bool debugDrawn_ = false;            // C had something last frame (captureDebug)
    bool editorDrawn_ = false;           // D had something last frame (captureEditor)
    std::function<void(const ScreenDebugFrame&)> screenDebug_; // C2: setScreenDebug
    int ovW_ = 0, ovH_ = 0, ovSamples_ = 4;
    GLuint viewFbo_ = 0, viewTex_ = 0; // the viewport (B): the picture at the scene area's size (viewportTexture)
    int viewW_ = 0, viewH_ = 0;        // its size
    // The display (displayTexture): B with C and D over it, for an app that shows the viewport itself (the
    // studio). Filled only on frames with debug or editor drawing (and the one after, so the id ImGui
    // recorded never shows a stale picture); otherwise displayTexture is viewTex_.
    GLuint displayFbo_ = 0, displayTex_ = 0;
    int displayW_ = 0, displayH_ = 0;
    bool displayChosen_ = false; // displayTexture gives displayTex_ (set by the last endFrame)
    std::vector<Vertex> spriteVerts_;
    std::vector<SpriteRange> spriteRanges_;
    UIBatch ui_;
    UIBatch screenUi_;                    // hud() (B7), drawn after the blit
    UIBatch overlaysUi_;                  // overlays(), drawn after the blit, under the hud
    UIBatch debugUi_;                     // C2 screen debug (the hook's canvas), drawn into the debug target
    glm::vec2 screenCanvas_{0.0f};        // setScreenCanvas
    glm::vec2 screenLayerPx_{0.0f};       // screenLayerPixels: the window pixels it was last drawn over
    MainSubViewport main_; // how the frame is shown: setMainSubViewport (reset by beginFrame)
    GLuint linearSampler_ = 0;            // the smooth-pixel blit
    GLuint nearestSampler_ = 0;           // imguiNearest
    GLuint whiteTex_ = 0;                 // bound for world meshes drawn without a texture
    int uiScale_ = 1;
    std::vector<UITextItem> lastText_;
    GLuint paramsUbo_ = 0, worldVsUbo_ = 0, worldFsUbo_ = 0, volumeUbo_ = 0, lightsUbo_ = 0;
    LightsUniforms lastLights_{};
    bool smoothProbe_ = false; // r_smooth_probe: pixel counts and the depth readback
    WorldVertexUniforms lastVs_{glm::mat4(0.0f)}; // what the blocks hold
    WorldFragmentUniforms lastFs_{};
    std::vector<ScatterLight> scatterLights_;
    bool volumeDirty_ = true;
    float anisotropy_ = 1.0f, maxAnisotropy_ = 1.0f, lodBias_ = 0.0f;
    bool mipmaps_ = true;
    std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
    float effectsTime_ = -1.0f; // setEffectsTime; < 0: the wall clock since started_
    GLuint fbo_ = 0, colorTex_ = 0, depthTex_ = 0;
    // The smooth sprites stage: its sprites, and its own target at the picture's size (window pixels).
    std::vector<SpriteItem> smoothSprites_;
    struct PixelQueries { // GL_SAMPLES_PASSED around the tracked sprites' draws, one frame's
        std::array<GLuint, 8> ids{};
        int used = 0;
        bool pending = false;
    };
    std::array<PixelQueries, 4> pixelQueries_{};
    int pixelSlot_ = 0;
    std::uint32_t trackedPixels_ = 0;
    GLuint smoothFbo_ = 0, smoothTex_ = 0;
    int smoothW_ = 0, smoothH_ = 0;
    // Where 3D draws go: the frame (fbo_, the main sub-viewport) or a sub-viewport between begin/endSubViewport.
    GLuint drawFbo_ = 0;
    int drawW_ = 0, drawH_ = 0;
    struct Offscreen { // the frame's 3D state, kept while drawing offscreen (texture 0 = not offscreen)
        GLuint texture = 0;
        Camera camera;
        FogSettings fog;
        Viewport vp;
        bool wireframe = false;
        std::vector<ScatterLight> scatterLights;
        int lightLevels = 8;
    } offscreen_;
    GLuint offFbo_ = 0, offDepth_ = 0;
    int offDepthW_ = 0, offDepthH_ = 0;
    std::unordered_set<TextureHandle> renderTextures_;
    HandlePool<GLMesh> meshes_;
    HandlePool<GLuint> textures_;
    std::unordered_map<TextureHandle, std::uint64_t> textureBytes_; // per live texture (resourceStats)
    ResourceStats resources_;
    Camera camera_;
    FogSettings fog_;
    WorldLight light_;
    int lightLevels_ = 8;
    float brightness_ = 1.0f; // setBrightness
    float contrast_ = 1.0f;   // setContrast: the blit and the smooth sprites stage's composite
    RenderStats stats_, lastStats_;
    int width_ = 0, height_ = 0;      // the frame
    int texW_ = 0, texH_ = 0;          // its storage (bigger while reserved; the frame is its bottom-left)
    int reserveW_ = 0, reserveH_ = 0;  // reserveTarget
    std::uint32_t targetAllocs_ = 0;
};

} // namespace

std::unique_ptr<RenderBackend> createGLRenderer() { return std::make_unique<GLRenderer>(); }

} // namespace dangine
