// draw.h's Blend2D backend: the world lines projected onto a canvas the size of the shown picture and
// stroked anti-aliased, screen rects and text drawn on it too; the canvas goes on the renderer's
// screen layer once a frame (draw::flush), blended over the picture.
#include <dangine/draw.h>

#include <dangine/app.h>
#include <dangine/renderer.h>
#include <dangine/vector_canvas.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace dangine::draw {
namespace {

BLRgba32 rgba(const glm::vec4& c) {
    const auto u8 = [](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return BLRgba32(u8(c.r), u8(c.g), u8(c.b), u8(c.a));
}

class Blend2DBackend final : public Backend {
public:
    void lines(Renderer& r, std::span<const Line> in) override {
        if (!open_ && in.empty()) return; // nothing this frame: no canvas
        if (!open(r)) return;
        const glm::mat4 viewProj = r.viewProjection();
        ctx_->setStrokeWidth(1.25);
        for (const Line& l : in) {
            glm::vec4 a = viewProj * glm::vec4(l.a, 1.0f), b = viewProj * glm::vec4(l.b, 1.0f);
            constexpr float kNear = 1e-3f; // keep the part in front of the camera
            if (a.w < kNear && b.w < kNear) continue;
            if (a.w < kNear) a = glm::mix(a, b, (kNear - a.w) / (b.w - a.w));
            if (b.w < kNear) b = glm::mix(b, a, (kNear - b.w) / (a.w - b.w));
            const glm::vec2 pa = toPixels(a), pb = toPixels(b);
            ctx_->strokeLine(pa.x, pa.y, pb.x, pb.y, rgba(l.colour));
        }
        // Shown: blended on the screen layer, covering its canvas (the picture).
        canvas_.end(r, true);
        open_ = false;
        r.setUILayer(UILayer::Screen);
        r.drawImageBlended(canvas_.handle(), 0.0f, 0.0f, units_.x, units_.y);
        r.setUILayer(UILayer::Frame);
    }

    void rect(Renderer& r, float x, float y, float w, float h, const glm::vec4& colour) override {
        if (!open(r)) return;
        const glm::vec2 k = scale();
        ctx_->fillRect(x * k.x, y * k.y, w * k.x, h * k.y, rgba(colour));
    }

    void text(Renderer& r, float x, float y, std::string_view t, const glm::vec4& colour) override {
        if (!open(r) || t.empty()) return;
        const glm::vec2 k = scale();
        BLFont font;
        if (!uiFont(12.0f * k.y, font)) return;
        const double ascent = font.metrics().ascent;
        const std::string s(t);
        std::size_t start = 0;
        for (int row = 0; start <= s.size(); ++row) { // a newline starts a new line, as drawText does
            const std::size_t end = std::min(s.find('\n', start), s.size());
            ctx_->fillUtf8Text(BLPoint(x * k.x, y * k.y + ascent + row * 12.0 * k.y), font, s.c_str() + start, end - start, rgba(colour));
            start = end + 1;
        }
    }

private:
    // Starts this frame's canvas on the first shape: the picture's size in window pixels.
    bool open(Renderer& r) {
        if (open_) return true;
        const ScreenRect frame = sceneRect();
        const int w = static_cast<int>(frame.w), h = static_cast<int>(frame.h);
        if (w <= 0 || h <= 0) return false;
        size_ = {static_cast<float>(w), static_cast<float>(h)};
        const glm::vec2 sc = r.screenCanvas();
        units_ = sc.x > 0.0f && sc.y > 0.0f ? sc : size_;
        ctx_ = &canvas_.begin(w, h);
        ctx_->clearAll();
        open_ = true;
        return true;
    }
    glm::vec2 scale() const { return size_ / units_; } // screen canvas units -> canvas pixels
    glm::vec2 toPixels(const glm::vec4& clip) const {
        const glm::vec2 ndc = glm::vec2(clip) / clip.w;
        return {(ndc.x * 0.5f + 0.5f) * size_.x, (0.5f - ndc.y * 0.5f) * size_.y};
    }

    VectorCanvas canvas_;
    BLContext* ctx_ = nullptr;
    bool open_ = false;
    glm::vec2 size_{1.0f}, units_{1.0f};
};

} // namespace

Backend& blend2dBackend() {
    static Blend2DBackend b;
    return b;
}

} // namespace dangine::draw
