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
};

class UIBatch {
public:
    void rect(float x, float y, float w, float h, const glm::vec4& color);
    void text(float x, float y, std::string_view text, const glm::vec4& color);
    void clear();

    const std::vector<UIVertex>& vertices() const { return vertices_; }
    const std::vector<UITextItem>& texts() const { return texts_; }

private:
    std::vector<UIVertex> vertices_;
    std::vector<UITextItem> texts_;
    std::vector<char> scratch_;
};

} // namespace dangine
