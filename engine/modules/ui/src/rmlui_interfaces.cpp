#include "rmlui_interfaces.h"

#include <dangine/image.h>
#include <dangine/log.h>

#include <RmlUi/Core.h>

#include <chrono>
#include <cstdlib>
#include <optional>
#include <set>
#include <vector>

namespace dangine::ui {
namespace {

Renderer* g_renderer = nullptr;      // during a context's Render: textures
std::optional<Canvas2D> g_canvas;    // during a context's Render: where it draws (setRenderTarget)
float g_scale = 1.0f; // setRenderScale
bool g_shutDown = false;

class System final : public Rml::SystemInterface {
public:
    double GetElapsedTime() override { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count(); }
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override {
        if (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_ASSERT) log::error("rmlui: {}", message);
        else if (type == Rml::Log::LT_WARNING) log::warn("rmlui: {}", message);
        else log::debug("rmlui: {}", message);
        return true;
    }

private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

struct Geometry {
    std::vector<Vertex2D> vertices;
    std::vector<int> indices;
};

class Render final : public Rml::RenderInterface {
public:
    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices) override {
        auto* g = new Geometry;
        g->vertices.reserve(vertices.size());
        for (const Rml::Vertex& v : vertices) {
            const float a = v.colour.alpha / 255.0f; // premultiplied -> straight
            const float k = a > 0.0f ? 1.0f / (255.0f * a) : 0.0f;
            g->vertices.push_back({{v.position.x, v.position.y}, {v.colour.red * k, v.colour.green * k, v.colour.blue * k, a}, {v.tex_coord.x, v.tex_coord.y}});
        }
        g->indices.assign(indices.begin(), indices.end());
        return reinterpret_cast<Rml::CompiledGeometryHandle>(g);
    }
    void RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation, Rml::TextureHandle texture) override {
        const auto* g = reinterpret_cast<const Geometry*>(handle);
        if (!g || !g_canvas) return;
        if (g_scale == 1.0f) return g_canvas->drawTriangles(static_cast<TextureHandle>(texture), g->vertices, g->indices, {translation.x, translation.y});
        scaled_ = g->vertices; // a high-resolution panel: laid out in finer pixels, drawn on the canvas
        for (Vertex2D& v : scaled_) v.pos *= g_scale;
        g_canvas->drawTriangles(static_cast<TextureHandle>(texture), scaled_, g->indices, {translation.x * g_scale, translation.y * g_scale});
    }
    void ReleaseGeometry(Rml::CompiledGeometryHandle handle) override { delete reinterpret_cast<Geometry*>(handle); }

    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override {
        if (!g_renderer) return 0;
        const ImageData image = decodeImage(source);
        if (!image.valid()) return 0;
        dimensions = {image.width, image.height};
        return static_cast<Rml::TextureHandle>(uploadImage(*g_renderer, image, source));
    }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i size) override {
        if (!g_renderer || size.x <= 0 || size.y <= 0) return 0;
        std::vector<std::uint8_t> rgba(source.begin(), source.end());
        for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) { // premultiplied (font glyphs) -> straight
            const unsigned a = rgba[i + 3];
            if (a == 0) continue;
            for (int c = 0; c < 3; ++c) rgba[i + c] = static_cast<std::uint8_t>(std::min(255u, rgba[i + c] * 255u / a));
        }
        return static_cast<Rml::TextureHandle>(g_renderer->createTexture(size.x, size.y, rgba.data()));
    }
    void ReleaseTexture(Rml::TextureHandle texture) override {
        if (g_renderer && texture) g_renderer->destroyTexture(static_cast<TextureHandle>(texture));
    }

    void EnableScissorRegion(bool enable) override {
        scissor_ = enable;
        if (g_canvas) g_canvas->setClip(enable ? region_ * g_scale : glm::vec4(0.0f));
    }
    void SetScissorRegion(Rml::Rectanglei region) override {
        region_ = {static_cast<float>(region.Left()), static_cast<float>(region.Top()), static_cast<float>(region.Width()), static_cast<float>(region.Height())};
        if (scissor_ && g_canvas) g_canvas->setClip(region_ * g_scale);
    }

private:
    bool scissor_ = false;
    std::vector<Vertex2D> scaled_;
    glm::vec4 region_{0.0f};
};

} // namespace

void ensureRmlUi() {
    static bool started = false;
    if (started) return;
    started = true;
    // Kept for the whole run (never destroyed): RmlUi still refers to them at exit.
    static System* system = new System;
    static Render* render = new Render;
    Rml::SetSystemInterface(system);
    Rml::SetRenderInterface(render);
    if (!Rml::Initialise()) return log::error("rmlui: Initialise failed");
    std::atexit([] { // before RmlUi's own statics go
        g_shutDown = true;
        Rml::Shutdown();
    });
}

bool rmlShutDown() { return g_shutDown; }

void setRenderTarget(const Canvas2D* canvas) {
    if (canvas) g_canvas = *canvas;
    else g_canvas.reset();
    g_renderer = canvas ? &canvas->renderer() : nullptr;
}
void setRenderScale(float scale) { g_scale = scale; }

bool ensureFont(const std::string& path) {
    static std::set<std::string> loaded;
    if (path.empty()) return false;
    if (loaded.contains(path)) return true;
    if (!Rml::LoadFontFace(path, true)) {
        log::warn("rmlui: cannot load font '{}'", path);
        return false;
    }
    loaded.insert(path);
    return true;
}

} // namespace dangine::ui
