#include "render/ui_batch.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb_easy_font.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <cstring>

namespace dangine {

namespace {
struct EasyFontVertex { // stb_easy_font output layout
    float x, y, z;
    unsigned char rgba[4];
};
static_assert(sizeof(EasyFontVertex) == 16);

std::string terminated(std::string_view s) { return std::string(s); }
} // namespace

float textWidth(std::string_view text) {
    std::string s = terminated(text);
    return static_cast<float>(stb_easy_font_width(s.data()));
}

float textHeight(std::string_view text) {
    std::string s = terminated(text);
    return static_cast<float>(stb_easy_font_height(s.data()));
}

void UIBatch::rect(float x, float y, float w, float h, const glm::vec4& c) {
    const UIVertex a{x, y, c.r, c.g, c.b, c.a}, b{x + w, y, c.r, c.g, c.b, c.a};
    const UIVertex d{x, y + h, c.r, c.g, c.b, c.a}, e{x + w, y + h, c.r, c.g, c.b, c.a};
    vertices_.insert(vertices_.end(), {a, d, b, b, d, e});
}

void UIBatch::text(float x, float y, std::string_view text, const glm::vec4& color) {
    if (text.empty()) return;
    texts_.push_back({x, y, std::string(text)});
    std::string s = terminated(text);
    // stb_easy_font needs ~270 bytes per character in the worst case.
    scratch_.resize(std::max<std::size_t>(scratch_.size(), s.size() * 300 + 64));
    unsigned char rgba[4] = {255, 255, 255, 255};
    const int quads = stb_easy_font_print(x, y, s.data(), rgba, scratch_.data(), static_cast<int>(scratch_.size()));
    const auto* v = reinterpret_cast<const EasyFontVertex*>(scratch_.data());
    for (int q = 0; q < quads; ++q) {
        const EasyFontVertex* p = v + q * 4; // quad corners in order: 0 1 2 3
        const auto mk = [&](const EasyFontVertex& s) { return UIVertex{s.x, s.y, color.r, color.g, color.b, color.a}; };
        vertices_.insert(vertices_.end(), {mk(p[0]), mk(p[1]), mk(p[2]), mk(p[0]), mk(p[2]), mk(p[3])});
    }
}

void UIBatch::clear() {
    vertices_.clear();
    texts_.clear();
}

} // namespace dangine
