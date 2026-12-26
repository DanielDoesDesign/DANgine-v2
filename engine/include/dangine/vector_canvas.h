#pragma once
// A picture drawn with Blend2D (anti-aliased vector lines, shapes and text on the CPU) uploaded as a
// renderer texture: the editor's ortho views (shown in ImGui) and draw.h's Blend2D backend (shown
// with Renderer::drawImageBlended).
#include <dangine/renderer.h>

#include <blend2d.h>

#include <cstdint>

namespace dangine {

// One drawable image plus its renderer texture. Call begin, draw with the returned context, end.
class VectorCanvas {
public:
    VectorCanvas() = default;
    VectorCanvas(const VectorCanvas&) = delete;
    VectorCanvas& operator=(const VectorCanvas&) = delete;

    // Starts a drawing of w x h pixels (the image is kept while the size stays the same).
    BLContext& begin(int w, int h);
    // Finishes the drawing and uploads it. straightAlpha: for a transparent layer (ImGui blends
    // straight alpha; Blend2D draws premultiplied).
    void end(Renderer& r, bool straightAlpha = false);
    // The ImGui texture id to show it with (0 before the first end()).
    std::uintptr_t texture(const Renderer& r) const { return tex_ ? r.imguiTexture(tex_) : 0; }
    // The renderer texture (drawImage, drawImageBlended); 0 before the first end().
    TextureHandle handle() const { return tex_; }
    // Frees the texture (before the renderer goes away or the canvas is dropped).
    void release(Renderer& r);
    int width() const { return w_; }
    int height() const { return h_; }

private:
    BLImage image_;
    BLContext ctx_;
    TextureHandle tex_ = 0;
    int w_ = 0, h_ = 0, texW_ = 0, texH_ = 0;
};

// The labels' font at a pixel size (Consolas, else Segoe UI, from Windows' fonts). False if neither loads.
bool uiFont(float size, BLFont& out);

} // namespace dangine
