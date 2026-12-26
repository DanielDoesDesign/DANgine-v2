#pragma once
// CPU side of the 2D overlay: rectangles and text (stb_easy_font) become coloured triangles in
// low-res pixel coordinates (origin top-left). The backend uploads and draws them once per frame.
#include <dangine/renderer.h>

#include <glm/vec4.hpp>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct UIVertex {
    float x, y;
    float r, g, b, a;
    float u = 0.0f, v = 0.0f;
};

// Consecutive vertices drawn with one texture (0 = plain colour).
struct UIRange {
    TextureHandle texture = 0;
    int first = 0;
    int count = 0;
    bool blended = false; // the texture's alpha blends (anti-aliased edges) instead of cutting out
};

class UIBatch {
public:
    void rect(float x, float y, float w, float h, const glm::vec4& color);
    void text(float x, float y, std::string_view text, const glm::vec4& color);
    void image(TextureHandle texture, float x, float y, float w, float h, const glm::vec4& uv, const glm::vec4& tint,
               bool blended = false);
    void clear();

    const std::vector<UIVertex>& vertices() const { return vertices_; }
    const std::vector<UIRange>& ranges() const { return ranges_; }
    const std::vector<UITextItem>& texts() const { return texts_; }

private:
    void push(TextureHandle texture, std::initializer_list<UIVertex> verts, bool blended = false);

    std::vector<UIVertex> vertices_;
    std::vector<UIRange> ranges_;
    std::vector<UITextItem> texts_;
    std::vector<char> scratch_;
};

} // namespace dangine
