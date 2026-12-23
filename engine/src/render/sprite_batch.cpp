#include "render/sprite_batch.h"

#include <algorithm>
#include <cmath>

namespace dangine {

void buildSpriteVertices(std::vector<SpriteItem> sprites, float cameraYaw, std::vector<Vertex>& vertices,
                         std::vector<SpriteRange>& ranges) {
    vertices.clear();
    ranges.clear();
    std::stable_sort(sprites.begin(), sprites.end(),
                     [](const SpriteItem& a, const SpriteItem& b) { return a.texture < b.texture; });
    const glm::vec3 right(std::cos(cameraYaw), 0.0f, -std::sin(cameraYaw));
    const glm::vec3 towardCamera(std::sin(cameraYaw), 0.0f, std::cos(cameraYaw));
    for (const SpriteItem& s : sprites) {
        if (ranges.empty() || ranges.back().texture != s.texture) {
            ranges.push_back({s.texture, static_cast<int>(vertices.size()), 0});
        }
        const glm::vec3 half = right * (s.size.x * 0.5f);
        const glm::vec3 up(0.0f, s.size.y, 0.0f);
        const auto v = [&](const glm::vec3& p, float u, float t) { return Vertex{p, towardCamera, {u, t}, s.tint}; };
        // uvRect = (u0, v0, u1, v1); v0 is the image's top row.
        const Vertex bl = v(s.position - half, s.uvRect.x, s.uvRect.w);
        const Vertex br = v(s.position + half, s.uvRect.z, s.uvRect.w);
        const Vertex tl = v(s.position - half + up, s.uvRect.x, s.uvRect.y);
        const Vertex tr = v(s.position + half + up, s.uvRect.z, s.uvRect.y);
        vertices.insert(vertices.end(), {bl, br, tr, bl, tr, tl});
        ranges.back().count += 6;
    }
}

} // namespace dangine
