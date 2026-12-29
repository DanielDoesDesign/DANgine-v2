// The studio's look at the game's panels (ui_preview.h): a panel manager of its own whose RmlUi
// context draws into the current ImGui window's draw list, so the panel shows inside the editor as
// the game would draw it. No controls: every panel gets a mediator that does nothing.
#include "ui_preview_internal.h"

#include "rmlui_interfaces.h"

#include <dangine/image.h>
#include <dangine/renderer.h>
#include <dangine/ui/panel_manager.h>
#include <dangine/ui/ui.h>
#include <dangine/ui_preview.h>

#include <RmlUi/Core.h>
#include <imgui.h>
#include <imgui_internal.h> // the draw list's white pixel

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <memory>
#include <utility>

namespace dangine::ui {
namespace {

struct Geometry {
    std::vector<ImDrawVert> vertices; // positions in canvas pixels, colours straight
    std::vector<int> indices;
};

class PreviewRender final : public Rml::RenderInterface {
public:
    Renderer* renderer = nullptr; // textures are the engine's (shown through imguiTexture)
    ImDrawList* list = nullptr;
    ImVec2 origin{0.0f, 0.0f};
    float scale = 1.0f;
    int triangles = 0, drawnTriangles = 0; // this frame's, the last finished frame's (for describe)

    Rml::CompiledGeometryHandle CompileGeometry(Rml::Span<const Rml::Vertex> vertices, Rml::Span<const int> indices) override {
        auto* g = new Geometry;
        g->vertices.reserve(vertices.size());
        for (const Rml::Vertex& v : vertices) {
            const float a = v.colour.alpha / 255.0f; // premultiplied -> straight
            const float k = a > 0.0f ? 1.0f / a : 0.0f;
            const auto c = [&](unsigned char ch) { return static_cast<ImU32>(std::min(255.0f, ch * k)); };
            g->vertices.push_back({{v.position.x, v.position.y}, {v.tex_coord.x, v.tex_coord.y},
                                   IM_COL32(c(v.colour.red), c(v.colour.green), c(v.colour.blue), v.colour.alpha)});
        }
        g->indices.assign(indices.begin(), indices.end());
        return reinterpret_cast<Rml::CompiledGeometryHandle>(g);
    }
    void RenderGeometry(Rml::CompiledGeometryHandle handle, Rml::Vector2f translation, Rml::TextureHandle texture) override {
        const auto* g = reinterpret_cast<const Geometry*>(handle);
        if (!g || !list || g->indices.empty()) return;
        const std::uintptr_t id = texture && renderer ? renderer->imguiTexture(static_cast<TextureHandle>(texture)) : 0;
        if (id) list->PushTexture(ImTextureRef(static_cast<ImTextureID>(id)));
        const ImVec2 white = list->_Data->TexUvWhitePixel;
        list->PrimReserve(static_cast<int>(g->indices.size()), static_cast<int>(g->vertices.size()));
        const ImDrawIdx base = static_cast<ImDrawIdx>(list->_VtxCurrentIdx);
        for (ImDrawVert v : g->vertices) {
            v.pos = {origin.x + (v.pos.x + translation.x) * scale, origin.y + (v.pos.y + translation.y) * scale};
            if (!id) v.uv = white; // untextured: the atlas's white pixel
            *list->_VtxWritePtr++ = v;
        }
        for (const int i : g->indices) *list->_IdxWritePtr++ = static_cast<ImDrawIdx>(base + i);
        list->_VtxCurrentIdx += static_cast<unsigned>(g->vertices.size());
        triangles += static_cast<int>(g->indices.size() / 3);
        if (id) list->PopTexture();
    }
    void ReleaseGeometry(Rml::CompiledGeometryHandle handle) override { delete reinterpret_cast<Geometry*>(handle); }

    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override {
        if (!renderer) return 0;
        const ImageData image = decodeImage(source);
        if (!image.valid()) return 0;
        dimensions = {image.width, image.height};
        return static_cast<Rml::TextureHandle>(uploadImage(*renderer, image, source));
    }
    Rml::TextureHandle GenerateTexture(Rml::Span<const Rml::byte> source, Rml::Vector2i size) override {
        if (!renderer || size.x <= 0 || size.y <= 0) return 0;
        std::vector<std::uint8_t> rgba(source.begin(), source.end());
        for (std::size_t i = 0; i + 3 < rgba.size(); i += 4) { // premultiplied (font glyphs) -> straight
            const unsigned a = rgba[i + 3];
            if (a == 0) continue;
            for (int c = 0; c < 3; ++c) rgba[i + c] = static_cast<std::uint8_t>(std::min(255u, rgba[i + c] * 255u / a));
        }
        return static_cast<Rml::TextureHandle>(renderer->createTexture(size.x, size.y, rgba.data()));
    }
    void ReleaseTexture(Rml::TextureHandle texture) override {
        if (rmlShutDown()) return; // at exit: the renderer (and its GL context) is gone already
        if (renderer && texture) renderer->destroyTexture(static_cast<TextureHandle>(texture));
    }

    void EnableScissorRegion(bool enable) override {
        scissor_ = enable;
        clip();
    }
    void SetScissorRegion(Rml::Rectanglei region) override {
        region_ = region;
        clip();
    }
    void endFrame() { // the clip rectangle back as the window had it
        drawnTriangles = std::exchange(triangles, 0);
        if (pushed_ && list) list->PopClipRect();
        pushed_ = false;
        scissor_ = false;
    }

private:
    void clip() {
        if (!list) return;
        if (pushed_) list->PopClipRect(), pushed_ = false;
        if (!scissor_) return;
        list->PushClipRect({origin.x + region_.Left() * scale, origin.y + region_.Top() * scale},
                           {origin.x + region_.Right() * scale, origin.y + region_.Bottom() * scale}, true);
        pushed_ = true;
    }
    bool scissor_ = false, pushed_ = false;
    Rml::Rectanglei region_;
};

class Inert final : public Mediator { // no controls in the preview
public:
    void onEvent(const Event&) override {}
};

struct Preview {
    PreviewRender render;
    std::unique_ptr<PanelManager> manager;
    std::string shown; // the panel open in it
};

// Kept for the whole run (never destroyed), as the module's own interfaces: RmlUi still refers to
// its render interface until Rml::Shutdown, which runs at exit after function statics are gone.
Preview& preview() {
    static Preview* p = new Preview;
    return *p;
}

std::vector<std::string> panelNames() {
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& f : std::filesystem::directory_iterator(std::filesystem::path(root()) / "panels", ec))
        if (f.is_regular_file() && f.path().extension() == ".rml") out.push_back(f.path().stem().string());
    std::sort(out.begin(), out.end());
    return out;
}

bool drawPanel(std::string_view name, Renderer& r, glm::vec2 size, float zoom, glm::vec2 pan) {
    Preview& p = preview();
    p.render.renderer = &r;
    if (!p.manager) p.manager = std::make_unique<PanelManager>(&p.render);
    if (p.shown != name) {
        p.manager->closeAll();
        p.manager->define(std::string(name), [] { return std::make_unique<Inert>(); });
        p.shown = p.manager->open(name) >= 0 ? std::string(name) : std::string();
    }
    if (p.shown.empty() || size.x < 1.0f || size.y < 1.0f) return false;
    // The canvas the game's UI is laid out for (about 400 lines), scaled to fill the room.
    const float scale = std::max(1.0f, std::floor(size.y / 400.0f));
    const glm::vec2 canvas = size / scale;
    // Zoomed about the area's centre, then panned; the panel's own clips nest inside the area's.
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    zoom = std::max(zoom, 0.05f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(corner, {corner.x + size.x, corner.y + size.y}, true);
    r.imguiNearest(dl, true); // pixel art and pixel fonts: nearest, no mipmaps
    p.render.list = dl;
    p.render.origin = {corner.x + size.x * 0.5f * (1.0f - zoom) + pan.x, corner.y + size.y * 0.5f * (1.0f - zoom) + pan.y};
    p.render.scale = scale * zoom;
    p.manager->frame(r.pixel2d(), canvas, FrameInput{}); // drawn by PreviewRender into the window, not on this canvas
    p.render.endFrame();
    p.render.list = nullptr;
    r.imguiNearest(dl, false);
    dl->PopClipRect();
    ImGui::Dummy({size.x, size.y});
    return true;
}

} // namespace

void registerUiPreview() {
    setUiPreview({.panels = panelNames,
                  .draw = drawPanel,
                  .describe = [] {
                      Preview& p = preview();
                      if (!p.manager) return std::string();
                      return p.manager->describe() + "drawn: " + std::to_string(p.render.drawnTriangles) + " triangles, scale " +
                             std::to_string(static_cast<int>(p.render.scale)) + "\n";
                  }});
}

} // namespace dangine::ui
