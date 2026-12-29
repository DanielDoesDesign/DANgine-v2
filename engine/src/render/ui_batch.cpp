#include "render/ui_batch.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb_easy_font.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <array>
#include <cstring>

namespace dangine {

namespace {
struct EasyFontVertex { // stb_easy_font output layout
    float x, y, z;
    unsigned char rgba[4];
};
static_assert(sizeof(EasyFontVertex) == 16);

std::string terminated(std::string_view s) { return std::string(s); }

// stb_easy_font's characters (32..126; 127 ends its table), each printed once at (0, 0): its quads' corners and how far
// it moves the pen. A text is then these quads moved along, the same pixels as printing it whole.
struct Glyph {
    std::vector<glm::vec2> corners; // 4 per quad, in stb's order
    float advance = 0.0f;
};
const std::array<Glyph, 96>& glyphs() {
    static const std::array<Glyph, 96> table = [] {
        std::array<Glyph, 96> out;
        std::vector<char> buffer(4096);
        unsigned char rgba[4] = {255, 255, 255, 255};
        for (int c = 32; c < 127; ++c) {
            char s[2] = {static_cast<char>(c), 0};
            const int quads = stb_easy_font_print(0.0f, 0.0f, s, rgba, buffer.data(), static_cast<int>(buffer.size()));
            const auto* v = reinterpret_cast<const EasyFontVertex*>(buffer.data());
            Glyph& g = out[static_cast<std::size_t>(c - 32)];
            for (int i = 0; i < quads * 4; ++i) g.corners.push_back({v[i].x, v[i].y});
            g.advance = static_cast<float>(stb_easy_font_width(s));
        }
        return out;
    }();
    return table;
}
} // namespace

float textWidth(std::string_view text) {
    std::string s = terminated(text);
    return static_cast<float>(stb_easy_font_width(s.data()));
}

float textHeight(std::string_view text) {
    std::string s = terminated(text);
    return static_cast<float>(stb_easy_font_height(s.data()));
}

void UIBatch::push(TextureHandle texture, std::initializer_list<UIVertex> verts, bool blended) {
    if (ranges_.empty() || ranges_.back().texture != texture || ranges_.back().blended != blended || ranges_.back().clip != clip_) {
        ranges_.push_back({texture, static_cast<int>(vertices_.size()), 0, blended, clip_});
    }
    vertices_.insert(vertices_.end(), verts);
    ranges_.back().count += static_cast<int>(verts.size());
}

void UIBatch::rect(float x, float y, float w, float h, const glm::vec4& c) {
    const UIVertex a{x, y, c.r, c.g, c.b, c.a}, b{x + w, y, c.r, c.g, c.b, c.a};
    const UIVertex d{x, y + h, c.r, c.g, c.b, c.a}, e{x + w, y + h, c.r, c.g, c.b, c.a};
    push(0, {a, d, b, b, d, e});
}

void UIBatch::image(TextureHandle texture, float x, float y, float w, float h, const glm::vec4& uv,
                    const glm::vec4& c, bool blended) {
    const UIVertex a{x, y, c.r, c.g, c.b, c.a, uv.x, uv.y}, b{x + w, y, c.r, c.g, c.b, c.a, uv.z, uv.y};
    const UIVertex d{x, y + h, c.r, c.g, c.b, c.a, uv.x, uv.w}, e{x + w, y + h, c.r, c.g, c.b, c.a, uv.z, uv.w};
    push(texture, {a, d, b, b, d, e}, blended);
}

void UIBatch::text(float x, float y, std::string_view text, const glm::vec4& color, float scale) {
    if (text.empty()) return;
    if (keepTexts_) texts_.push_back({x, y, std::string(text)});
    if (ranges_.empty() || ranges_.back().texture != 0 || ranges_.back().blended || ranges_.back().clip != clip_)
        ranges_.push_back({0, static_cast<int>(vertices_.size()), 0, false, clip_});
    const std::array<Glyph, 96>& table = glyphs();
    const std::size_t before = vertices_.size();
    float penX = 0.0f, penY = 0.0f; // as stb_easy_font_print: a newline goes down 12 and back to the start
    for (const char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (c == '\n') {
            penY += 12.0f, penX = 0.0f;
            continue;
        }
        if (c < 32 || c >= 127) continue; // stb_easy_font has no glyph for it
        const Glyph& g = table[c - 32u];
        const auto at = [&](std::size_t i) {
            const glm::vec2 p = g.corners[i];
            return UIVertex{x + (penX + p.x) * scale, y + (penY + p.y) * scale, color.r, color.g, color.b, color.a};
        };
        for (std::size_t q = 0; q + 3 < g.corners.size(); q += 4) { // corners 0 1 2 3: two triangles
            const UIVertex a = at(q), b = at(q + 1), c2 = at(q + 2), d = at(q + 3);
            vertices_.insert(vertices_.end(), {a, b, c2, a, c2, d});
        }
        penX += g.advance;
    }
    ranges_.back().count += static_cast<int>(vertices_.size() - before);
}

void UIBatch::triangles(TextureHandle texture, std::span<const Vertex2D> verts, std::span<const int> indices, glm::vec2 offset) {
    const bool blended = texture != 0;
    if (ranges_.empty() || ranges_.back().texture != texture || ranges_.back().blended != blended || ranges_.back().clip != clip_) {
        ranges_.push_back({texture, static_cast<int>(vertices_.size()), 0, blended, clip_});
    }
    for (const int i : indices) {
        if (i < 0 || static_cast<std::size_t>(i) >= verts.size()) continue;
        const Vertex2D& v = verts[static_cast<std::size_t>(i)];
        vertices_.push_back({v.pos.x + offset.x, v.pos.y + offset.y, v.colour.r, v.colour.g, v.colour.b, v.colour.a, v.uv.x, v.uv.y});
        ++ranges_.back().count;
    }
}

void UIBatch::clear() {
    clip_ = glm::vec4(0.0f);
    vertices_.clear();
    ranges_.clear();
    texts_.clear();
}

} // namespace dangine
