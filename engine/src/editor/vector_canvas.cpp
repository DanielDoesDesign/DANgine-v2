#include <dangine/editor/vector_canvas.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace dangine {

BLContext& VectorCanvas::begin(int w, int h) {
    if (w != w_ || h != h_) {
        image_.create(w, h, BL_FORMAT_PRGB32);
        w_ = w;
        h_ = h;
    }
    ctx_.begin(image_);
    return ctx_;
}

void VectorCanvas::end(Renderer& r, bool straightAlpha) {
    ctx_.end();
    if (tex_ && (texW_ != w_ || texH_ != h_)) release(r);
    if (!tex_) {
        tex_ = r.createDynamicTexture(w_, h_);
        texW_ = w_;
        texH_ = h_;
    }
    BLImageData data{};
    if (image_.getData(&data) != BL_SUCCESS) return;
    auto* pixels = static_cast<std::uint8_t*>(data.pixelData);
    const std::size_t row = static_cast<std::size_t>(w_) * 4;
    if (straightAlpha) { // B G R A in memory: divide the colour by alpha where partly covered
        for (int y = 0; y < h_; ++y) {
            std::uint8_t* p = pixels + y * data.stride;
            for (int x = 0; x < w_; ++x, p += 4) {
                const unsigned a = p[3];
                if (a == 0 || a == 255) continue;
                for (int i = 0; i < 3; ++i) p[i] = static_cast<std::uint8_t>(std::min(255u, (p[i] * 255u + a / 2) / a));
            }
        }
    }
    if (data.stride == static_cast<intptr_t>(row)) {
        r.updateTexture(tex_, w_, h_, pixels, true);
        return;
    }
    std::vector<std::uint8_t> packed(row * h_); // rows padded: pack them
    for (int y = 0; y < h_; ++y) std::memcpy(packed.data() + y * row, pixels + y * data.stride, row);
    r.updateTexture(tex_, w_, h_, packed.data(), true);
}

void VectorCanvas::release(Renderer& r) {
    if (tex_) r.destroyTexture(tex_);
    tex_ = 0;
}

bool uiFont(float size, BLFont& out) {
    static BLFontFace face;
    static bool tried = false;
    if (!tried) {
        tried = true;
        for (const char* path : {"C:/Windows/Fonts/consola.ttf", "C:/Windows/Fonts/segoeui.ttf"}) {
            if (face.createFromFile(path) == BL_SUCCESS) break;
        }
    }
    return face.isValid() && out.createFromFace(face, size) == BL_SUCCESS;
}

} // namespace dangine
