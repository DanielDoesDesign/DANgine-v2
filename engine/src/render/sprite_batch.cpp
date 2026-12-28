#include "render/sprite_batch.h"

#include <algorithm>
#include <cmath>

namespace dangine {

void buildSpriteVertices(std::vector<SpriteItem> sprites, const Camera& camera, std::vector<Vertex>& vertices,
                         std::vector<SpriteRange>& ranges, bool keepOrder) {
    vertices.clear();
    ranges.clear();
    if (!keepOrder) std::stable_sort(sprites.begin(), sprites.end(), [](const SpriteItem& a, const SpriteItem& b) {
        return a.texture != b.texture ? a.texture < b.texture : a.style.flash < b.style.flash;
    });
    const glm::vec3 right = camera.right(), up = camera.up(), forward = camera.forward();
    const glm::vec3 towardCamera(std::sin(camera.yaw), 0.0f, std::cos(camera.yaw));
    const auto offset = [&](glm::vec3 p, float amount) {
        if (amount == 0.0f) return p;
        if (camera.ortho) return p - forward * amount;
        const glm::vec3 toEye = camera.position - p;
        const float d = glm::length(toEye);
        return d > 1e-5f ? p + toEye * (std::min(amount, d * 0.99f) / d) : p;
    };
    for (const SpriteItem& s : sprites) {
        if (ranges.empty() || ranges.back().texture != s.texture || ranges.back().flash != s.style.flash ||
            ranges.back().tracked != s.style.tracked) {
            ranges.push_back({s.texture, static_cast<int>(vertices.size()), 0, s.style.flash, s.style.tracked});
        }
        // Corners: bottom-left, bottom-right, top-left, top-right; uvRect = (u0, v0, u1, v1), v0 the top row.
        glm::vec3 bl, br, tl, tr, normal;
        switch (s.style.facing) {
        case SpriteFacing::Camera: {
            const glm::vec3 half = right * (s.size.x * 0.5f), h = up * s.size.y, base = s.position + up * s.style.lift;
            bl = base - half, br = base + half, tl = bl + h, tr = br + h, normal = -forward;
            break;
        }
        case SpriteFacing::Ground: { // across the camera's right, along the surface away from it
            const glm::vec3 n = glm::length(s.style.up) > 1e-5f ? glm::normalize(s.style.up) : glm::vec3(0, 1, 0);
            glm::vec3 across = right - n * glm::dot(right, n);
            across = glm::length(across) > 1e-5f ? glm::normalize(across) : glm::vec3(1, 0, 0);
            const glm::vec3 along = glm::cross(n, across); // away from the camera when flat
            const glm::vec3 a = across * (s.size.x * 0.5f), b = along * (s.size.y * 0.5f);
            bl = s.position - a - b, br = s.position + a - b, tl = s.position - a + b, tr = s.position + a + b;
            normal = n;
            break;
        }
        case SpriteFacing::Upright:
        default: {
            const glm::vec3 half = right * (s.size.x * 0.5f), h(0.0f, s.size.y, 0.0f);
            const glm::vec3 base = s.position + glm::vec3(0.0f, s.style.lift, 0.0f);
            bl = base - half, br = base + half, tl = bl + h, tr = br + h, normal = towardCamera;
            break;
        }
        }
        const float d = s.style.depthOffset;
        const auto v = [&](const glm::vec3& p, float u, float t) { return Vertex{offset(p, d), normal, {u, t}, s.tint}; };
        const Vertex vbl = v(bl, s.uvRect.x, s.uvRect.w), vbr = v(br, s.uvRect.z, s.uvRect.w);
        const Vertex vtl = v(tl, s.uvRect.x, s.uvRect.y), vtr = v(tr, s.uvRect.z, s.uvRect.y);
        vertices.insert(vertices.end(), {vbl, vbr, vtr, vbl, vtr, vtl});
        ranges.back().count += 6;
    }
}

} // namespace dangine
