#include "common/dot_sprite.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>

namespace squadfare {

dangine::TextureHandle dotSprite(dangine::Renderer& r, const glm::vec3& rgb) {
    static std::map<std::pair<dangine::Renderer*, int>, dangine::TextureHandle> made;
    const int key = static_cast<int>(rgb.r * 255.0f) << 16 | static_cast<int>(rgb.g * 255.0f) << 8 | static_cast<int>(rgb.b * 255.0f);
    if (auto it = made.find({&r, key}); it != made.end()) return it->second;
    std::uint8_t px[8 * 8 * 4];
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const float dx = x - 3.5f, dy = y - 3.5f, d = std::sqrt(dx * dx + dy * dy);
            const float shade = d > 2.6f ? 0.45f : (dx + dy < -2.0f ? 1.4f : 1.0f); // dark rim, a highlight
            std::uint8_t* p = px + (y * 8 + x) * 4;
            for (int c = 0; c < 3; ++c) p[c] = static_cast<std::uint8_t>(std::clamp(rgb[c] * shade, 0.0f, 1.0f) * 255.0f);
            p[3] = d <= 3.6f ? 255 : 0;
        }
    }
    return made[{&r, key}] = r.createTexture(8, 8, px);
}

} // namespace squadfare
