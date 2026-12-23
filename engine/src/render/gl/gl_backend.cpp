// OpenGL backend: requests the highest core context available (4.6 down to 3.3).
// Shaders are written against GLSL 330 core so every context in that range works.
#include "render/render_backend.h"
#include "render/render_util.h"

#include <dangine/log.h>

#include <glad/glad.h>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <format>

namespace dangine {
namespace {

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

// Loads shaders/<vert> + shaders/<frag>, prepends the GL prefix, links a program.
GLuint loadProgram(const std::string& vertName, const std::string& fragName) {
    bool okPrefix = false, okVert = false, okFrag = false;
    const std::string prefix = readAssetFile("shaders/prefix_gl.glsl", &okPrefix);
    const std::string vert = readAssetFile("shaders/" + vertName, &okVert);
    const std::string frag = readAssetFile("shaders/" + fragName, &okFrag);
    if (!okPrefix || !okVert || !okFrag) {
        log::error("GL: missing shader files ({}, {}) next to the executable", vertName, fragName);
        return 0;
    }
    const std::string header = prefix + "\n#line 1\n";
    GLuint vs = compileStage(GL_VERTEX_SHADER, header + vert, vertName);
    GLuint fs = compileStage(GL_FRAGMENT_SHADER, header + frag, fragName);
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

class GLBackend final : public RenderBackend {
public:
    SDL_WindowFlags windowFlags() const override { return SDL_WINDOW_OPENGL; }

    bool init(SDL_Window* window) override {
        window_ = window;
        static constexpr int kVersions[][2] = {{4, 6}, {4, 5}, {4, 4}, {4, 3}, {4, 2},
                                               {4, 1}, {4, 0}, {3, 3}};
        for (const auto& v : kVersions) {
            SDL_GL_ResetAttributes();
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, v[0]);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, v[1]);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifndef NDEBUG
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
#endif
            SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
            context_ = SDL_GL_CreateContext(window_);
            if (context_) {
                requested_ = std::format("{}.{}", v[0], v[1]);
                break;
            }
            log::debug("GL {}.{} core context unavailable: {}", v[0], v[1], SDL_GetError());
        }
        if (!context_) {
            log::error("GL: could not create any core context >= 3.3");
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
        log::info("GL context {} (requested {} core)", version_, requested_);
        log::info("GL renderer: {} / vendor: {}", renderer_, str(GL_VENDOR));
        log::info("GLSL: {}", str(GL_SHADING_LANGUAGE_VERSION));

        if (glDebugMessageCallback) {
            glEnable(GL_DEBUG_OUTPUT);
            glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
            glDebugMessageCallback(glDebugCallback, nullptr);
            log::info("GL debug output enabled");
        }

        testProgram_ = loadProgram("fullscreen.vert", "test_pattern.frag");
        blitProgram_ = loadProgram("fullscreen.vert", "blit.frag");
        if (!testProgram_ || !blitProgram_) {
            return false;
        }
        GLuint block = glGetUniformBlockIndex(testProgram_, "Params");
        if (block != GL_INVALID_INDEX) {
            glUniformBlockBinding(testProgram_, block, 0);
        }
        glUseProgram(blitProgram_);
        glUniform1i(glGetUniformLocation(blitProgram_, "uTex"), 0);
        glUseProgram(0);

        glGenVertexArrays(1, &vao_); // core profile needs a bound VAO even without attributes
        glGenBuffers(1, &ubo_);
        glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
        glBufferData(GL_UNIFORM_BUFFER, 16, nullptr, GL_DYNAMIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        return true;
    }

    void shutdown() override {
        if (!context_) {
            return;
        }
        destroyTarget();
        glDeleteBuffers(1, &ubo_);
        glDeleteVertexArrays(1, &vao_);
        glDeleteProgram(testProgram_);
        glDeleteProgram(blitProgram_);
        SDL_GL_DestroyContext(context_);
        context_ = nullptr;
    }

    bool imguiInit() override {
        return ImGui_ImplSDL3_InitForOpenGL(window_, context_) && ImGui_ImplOpenGL3_Init("#version 330 core");
    }
    void imguiNewFrame() override { ImGui_ImplOpenGL3_NewFrame(); }
    void imguiShutdown() override { ImGui_ImplOpenGL3_Shutdown(); }

    void beginFrame(int w, int h) override {
        ensureTarget(w, h);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glViewport(0, 0, width_, height_);
    }

    void clear(const glm::vec4& c) override {
        glClearColor(c.r, c.g, c.b, c.a);
        glClear(GL_COLOR_BUFFER_BIT);
    }

    void drawTestPattern(float time) override {
        const float params[4] = {time, static_cast<float>(width_), static_cast<float>(height_), 0.0f};
        glBindBuffer(GL_UNIFORM_BUFFER, ubo_);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(params), params);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo_);
        glUseProgram(testProgram_);
        glBindVertexArray(vao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    void endFrame(ImDrawData* imgui, bool integerScale) override {
        int ww = 0, wh = 0;
        SDL_GetWindowSizeInPixels(window_, &ww, &wh);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, ww, wh);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);

        const Viewport vp = computeLetterbox(width_, height_, ww, wh, integerScale);
        glViewport(vp.x, vp.y, vp.width, vp.height);
        glUseProgram(blitProgram_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, colorTex_);
        glBindVertexArray(vao_);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        glViewport(0, 0, ww, wh);
        if (imgui) {
            ImGui_ImplOpenGL3_RenderDrawData(imgui);
        }
        SDL_GL_SwapWindow(window_);
    }

    void setVsync(bool enabled) override {
        if (!SDL_GL_SetSwapInterval(enabled ? 1 : 0)) {
            log::warn("GL: could not set swap interval: {}", SDL_GetError());
        }
    }

    bool capture(CapturedImage& out) override {
        if (!fbo_) {
            return false;
        }
        out.width = width_;
        out.height = height_;
        out.rgba.resize(static_cast<size_t>(width_) * height_ * 4);
        std::vector<std::uint8_t> flipped(out.rgba.size());
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, width_, height_, GL_RGBA, GL_UNSIGNED_BYTE, flipped.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        const size_t row = static_cast<size_t>(width_) * 4;
        for (int y = 0; y < height_; ++y) { // GL rows start at the bottom
            std::copy_n(flipped.data() + (height_ - 1 - y) * row, row, out.rgba.data() + y * row);
        }
        return true;
    }

    int targetWidth() const override { return width_; }
    int targetHeight() const override { return height_; }
    std::string backendName() const override { return "opengl"; }
    std::string apiInfo() const override { return std::format("OpenGL {} / {}", version_, renderer_); }

private:
    void ensureTarget(int w, int h) {
        w = std::clamp(w, 16, 4096);
        h = std::clamp(h, 16, 4096);
        if (fbo_ && w == width_ && h == height_) {
            return;
        }
        destroyTarget();
        width_ = w;
        height_ = h;
        glGenTextures(1, &colorTex_);
        glBindTexture(GL_TEXTURE_2D, colorTex_);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &fbo_);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex_, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            log::error("GL: low-res framebuffer incomplete");
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        log::info("Low-res target: {}x{}", w, h);
    }

    void destroyTarget() {
        if (fbo_) {
            glDeleteFramebuffers(1, &fbo_);
            fbo_ = 0;
        }
        if (colorTex_) {
            glDeleteTextures(1, &colorTex_);
            colorTex_ = 0;
        }
    }

    SDL_Window* window_ = nullptr;
    SDL_GLContext context_ = nullptr;
    std::string requested_, version_, renderer_;
    GLuint testProgram_ = 0, blitProgram_ = 0, vao_ = 0, ubo_ = 0;
    GLuint fbo_ = 0, colorTex_ = 0;
    int width_ = 0, height_ = 0;
};

} // namespace

std::unique_ptr<RenderBackend> createGLBackend() { return std::make_unique<GLBackend>(); }

} // namespace dangine
