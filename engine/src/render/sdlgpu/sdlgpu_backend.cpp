// SDL_GPU backend (SDL3's modern API over Vulkan / D3D12 / Metal).
// Shaders are the same GLSL sources compiled to SPIR-V at build time.
#include "render/render_backend.h"
#include "render/render_util.h"

#include <dangine/log.h>

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include <algorithm>
#include <cstring>
#include <format>

namespace dangine {
namespace {

constexpr SDL_GPUTextureFormat kTargetFormat = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;

class SDLGPUBackend final : public RenderBackend {
public:
    SDL_WindowFlags windowFlags() const override { return 0; }

    bool init(SDL_Window* window) override {
        window_ = window;
#ifndef NDEBUG
        constexpr bool debugMode = true;
#else
        constexpr bool debugMode = false;
#endif
        device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, debugMode, nullptr);
        if (!device_) {
            log::error("SDL_GPU: no device with SPIR-V support: {}", SDL_GetError());
            return false;
        }
        if (!SDL_ClaimWindowForGPUDevice(device_, window_)) {
            log::error("SDL_GPU: claim window failed: {}", SDL_GetError());
            return false;
        }
        driver_ = SDL_GetGPUDeviceDriver(device_);
        SDL_PropertiesID props = SDL_GetGPUDeviceProperties(device_);
        const char* name = SDL_GetStringProperty(props, SDL_PROP_GPU_DEVICE_NAME_STRING, "unknown device");
        deviceName_ = name;
        log::info("SDL_GPU driver: {} / device: {}", driver_, deviceName_);

        SDL_GPUShader* vs = loadShader("fullscreen.vert.spv", SDL_GPU_SHADERSTAGE_VERTEX, 0, 0);
        SDL_GPUShader* testFs = loadShader("test_pattern.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 0, 1);
        SDL_GPUShader* blitFs = loadShader("blit.frag.spv", SDL_GPU_SHADERSTAGE_FRAGMENT, 1, 0);
        bool ok = vs && testFs && blitFs;
        if (ok) {
            testPipeline_ = makePipeline(vs, testFs, kTargetFormat);
            blitPipeline_ = makePipeline(vs, blitFs, SDL_GetGPUSwapchainTextureFormat(device_, window_));
            ok = testPipeline_ && blitPipeline_;
        }
        for (SDL_GPUShader* s : {vs, testFs, blitFs}) {
            if (s) {
                SDL_ReleaseGPUShader(device_, s);
            }
        }
        if (!ok) {
            return false;
        }

        SDL_GPUSamplerCreateInfo sampler = {};
        sampler.min_filter = SDL_GPU_FILTER_NEAREST;
        sampler.mag_filter = SDL_GPU_FILTER_NEAREST;
        sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sampler.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler_ = SDL_CreateGPUSampler(device_, &sampler);
        return sampler_ != nullptr;
    }

    void shutdown() override {
        if (!device_) {
            return;
        }
        SDL_WaitForGPUIdle(device_);
        if (target_) SDL_ReleaseGPUTexture(device_, target_);
        if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
        if (testPipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, testPipeline_);
        if (blitPipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, blitPipeline_);
        SDL_ReleaseWindowFromGPUDevice(device_, window_);
        SDL_DestroyGPUDevice(device_);
        device_ = nullptr;
    }

    bool imguiInit() override {
        if (!ImGui_ImplSDL3_InitForSDLGPU(window_)) {
            return false;
        }
        ImGui_ImplSDLGPU3_InitInfo info = {};
        info.Device = device_;
        info.ColorTargetFormat = SDL_GetGPUSwapchainTextureFormat(device_, window_);
        info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
        return ImGui_ImplSDLGPU3_Init(&info);
    }
    void imguiNewFrame() override { ImGui_ImplSDLGPU3_NewFrame(); }
    void imguiShutdown() override {
        SDL_WaitForGPUIdle(device_);
        ImGui_ImplSDLGPU3_Shutdown();
    }

    void beginFrame(int w, int h) override {
        ensureTarget(w, h);
        cmd_ = SDL_AcquireGPUCommandBuffer(device_);
        pendingClear_ = true;
        clearColor_ = {0, 0, 0, 1};
    }

    void clear(const glm::vec4& c) override {
        clearColor_ = {c.r, c.g, c.b, c.a};
        pendingClear_ = true;
    }

    void drawTestPattern(float time) override {
        if (!cmd_) {
            return;
        }
        const float params[4] = {time, static_cast<float>(width_), static_cast<float>(height_), 0.0f};
        SDL_PushGPUFragmentUniformData(cmd_, 0, params, sizeof(params));
        SDL_GPURenderPass* pass = beginTargetPass();
        SDL_BindGPUGraphicsPipeline(pass, testPipeline_);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }

    void endFrame(ImDrawData* imgui, bool integerScale) override {
        if (!cmd_) {
            return;
        }
        if (pendingClear_) { // nothing drew this frame: still apply the clear
            SDL_EndGPURenderPass(beginTargetPass());
        }

        SDL_GPUTexture* swapchain = nullptr;
        Uint32 sw = 0, sh = 0;
        if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd_, window_, &swapchain, &sw, &sh) || !swapchain) {
            SDL_SubmitGPUCommandBuffer(cmd_); // minimised or not ready
            cmd_ = nullptr;
            return;
        }

        if (imgui) {
            ImGui_ImplSDLGPU3_PrepareDrawData(imgui, cmd_);
        }

        SDL_GPUColorTargetInfo color = {};
        color.texture = swapchain;
        color.load_op = SDL_GPU_LOADOP_CLEAR;
        color.store_op = SDL_GPU_STOREOP_STORE;
        color.clear_color = {0, 0, 0, 1};
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd_, &color, 1, nullptr);

        const Viewport vp = computeLetterbox(width_, height_, static_cast<int>(sw), static_cast<int>(sh),
                                             integerScale);
        SDL_GPUViewport viewport = {static_cast<float>(vp.x), static_cast<float>(vp.y),
                                    static_cast<float>(vp.width), static_cast<float>(vp.height), 0.0f, 1.0f};
        SDL_SetGPUViewport(pass, &viewport);
        SDL_BindGPUGraphicsPipeline(pass, blitPipeline_);
        SDL_GPUTextureSamplerBinding binding = {target_, sampler_};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);

        SDL_GPUViewport full = {0, 0, static_cast<float>(sw), static_cast<float>(sh), 0.0f, 1.0f};
        SDL_SetGPUViewport(pass, &full);
        if (imgui) {
            ImGui_ImplSDLGPU3_RenderDrawData(imgui, cmd_, pass);
        }
        SDL_EndGPURenderPass(pass);
        SDL_SubmitGPUCommandBuffer(cmd_);
        cmd_ = nullptr;
    }

    void setVsync(bool enabled) override {
        SDL_GPUPresentMode mode = SDL_GPU_PRESENTMODE_VSYNC;
        if (!enabled) {
            if (SDL_WindowSupportsGPUPresentMode(device_, window_, SDL_GPU_PRESENTMODE_MAILBOX)) {
                mode = SDL_GPU_PRESENTMODE_MAILBOX;
            } else if (SDL_WindowSupportsGPUPresentMode(device_, window_, SDL_GPU_PRESENTMODE_IMMEDIATE)) {
                mode = SDL_GPU_PRESENTMODE_IMMEDIATE;
            }
        }
        if (!SDL_SetGPUSwapchainParameters(device_, window_, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode)) {
            log::warn("SDL_GPU: could not set present mode: {}", SDL_GetError());
        }
    }

    bool capture(CapturedImage& out) override {
        if (!target_) {
            return false;
        }
        const Uint32 size = static_cast<Uint32>(width_) * static_cast<Uint32>(height_) * 4;
        SDL_GPUTransferBufferCreateInfo tbInfo = {};
        tbInfo.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        tbInfo.size = size;
        SDL_GPUTransferBuffer* tb = SDL_CreateGPUTransferBuffer(device_, &tbInfo);
        if (!tb) {
            return false;
        }
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion region = {};
        region.texture = target_;
        region.w = static_cast<Uint32>(width_);
        region.h = static_cast<Uint32>(height_);
        region.d = 1;
        SDL_GPUTextureTransferInfo dst = {};
        dst.transfer_buffer = tb;
        SDL_DownloadFromGPUTexture(copy, &region, &dst);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        SDL_WaitForGPUFences(device_, true, &fence, 1);
        SDL_ReleaseGPUFence(device_, fence);

        out.width = width_;
        out.height = height_;
        out.rgba.resize(size);
        void* mapped = SDL_MapGPUTransferBuffer(device_, tb, false);
        std::memcpy(out.rgba.data(), mapped, size); // already top row first
        SDL_UnmapGPUTransferBuffer(device_, tb);
        SDL_ReleaseGPUTransferBuffer(device_, tb);
        return true;
    }

    int targetWidth() const override { return width_; }
    int targetHeight() const override { return height_; }
    std::string backendName() const override { return "sdlgpu"; }
    std::string apiInfo() const override { return std::format("SDL_GPU {} / {}", driver_, deviceName_); }

private:
    SDL_GPUShader* loadShader(const std::string& file, SDL_GPUShaderStage stage, Uint32 samplers,
                              Uint32 uniformBuffers) {
        bool ok = false;
        const std::string code = readAssetFile("shaders/" + file, &ok);
        if (!ok) {
            log::error("SDL_GPU: missing shader shaders/{}", file);
            return nullptr;
        }
        SDL_GPUShaderCreateInfo info = {};
        info.code_size = code.size();
        info.code = reinterpret_cast<const Uint8*>(code.data());
        info.entrypoint = "main";
        info.format = SDL_GPU_SHADERFORMAT_SPIRV;
        info.stage = stage;
        info.num_samplers = samplers;
        info.num_uniform_buffers = uniformBuffers;
        SDL_GPUShader* shader = SDL_CreateGPUShader(device_, &info);
        if (!shader) {
            log::error("SDL_GPU: shader {} failed: {}", file, SDL_GetError());
        }
        return shader;
    }

    SDL_GPUGraphicsPipeline* makePipeline(SDL_GPUShader* vs, SDL_GPUShader* fs, SDL_GPUTextureFormat format) {
        SDL_GPUColorTargetDescription target = {};
        target.format = format;
        SDL_GPUGraphicsPipelineCreateInfo info = {};
        info.vertex_shader = vs;
        info.fragment_shader = fs;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device_, &info);
        if (!pipeline) {
            log::error("SDL_GPU: pipeline creation failed: {}", SDL_GetError());
        }
        return pipeline;
    }

    void ensureTarget(int w, int h) {
        w = std::clamp(w, 16, 4096);
        h = std::clamp(h, 16, 4096);
        if (target_ && w == width_ && h == height_) {
            return;
        }
        if (target_) {
            SDL_WaitForGPUIdle(device_);
            SDL_ReleaseGPUTexture(device_, target_);
        }
        width_ = w;
        height_ = h;
        SDL_GPUTextureCreateInfo info = {};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = kTargetFormat;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = static_cast<Uint32>(w);
        info.height = static_cast<Uint32>(h);
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        target_ = SDL_CreateGPUTexture(device_, &info);
        if (!target_) {
            log::error("SDL_GPU: low-res target creation failed: {}", SDL_GetError());
        }
        log::info("Low-res target: {}x{}", w, h);
    }

    SDL_GPURenderPass* beginTargetPass() {
        SDL_GPUColorTargetInfo color = {};
        color.texture = target_;
        color.load_op = pendingClear_ ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        color.store_op = SDL_GPU_STOREOP_STORE;
        color.clear_color = clearColor_;
        pendingClear_ = false;
        return SDL_BeginGPURenderPass(cmd_, &color, 1, nullptr);
    }

    SDL_Window* window_ = nullptr;
    SDL_GPUDevice* device_ = nullptr;
    SDL_GPUGraphicsPipeline* testPipeline_ = nullptr;
    SDL_GPUGraphicsPipeline* blitPipeline_ = nullptr;
    SDL_GPUSampler* sampler_ = nullptr;
    SDL_GPUTexture* target_ = nullptr;
    SDL_GPUCommandBuffer* cmd_ = nullptr;
    SDL_FColor clearColor_ = {0, 0, 0, 1};
    bool pendingClear_ = true;
    int width_ = 0, height_ = 0;
    std::string driver_, deviceName_;
};

} // namespace

std::unique_ptr<RenderBackend> createSDLGPUBackend() { return std::make_unique<SDLGPUBackend>(); }

} // namespace dangine
