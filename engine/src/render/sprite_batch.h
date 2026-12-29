#pragma once
// CPU side of billboard sprites: quads turned to face the camera (upright about the vertical, fully,
// or lying on the ground; SpriteStyle). Built once per frame, grouped by texture and flash, drawn
// with the world shader (texture cut-out, fog, light bands, the flash uniform) and the world depth
// buffer.
#include <dangine/camera.h>
#include <dangine/renderer.h>

#include <vector>

namespace dangine {

struct SpriteItem {
    TextureHandle texture = 0;
    glm::vec3 position{0.0f}; // bottom centre (Ground: the centre)
    glm::vec2 size{1.0f};     // width, height (Ground: across, along)
    glm::vec4 uvRect{0.0f, 0.0f, 1.0f, 1.0f};
    glm::vec4 tint{1.0f};
    SpriteStyle style{};
};

struct SpriteRange {
    TextureHandle texture = 0;
    int first = 0;      // vertex index
    int count = 0;      // vertices (6 per sprite)
    float flash = 0.0f; // the flash uniform for the range
    bool tracked = false; // its sprites are SpriteStyle::tracked (counted apart)
};

// Fills `vertices` (6 per sprite, triangle list) and `ranges` (one per texture and flash, in order).
// Upright quads span the camera's right vector, so they always face it head-on in yaw; Camera ones
// span its right and up vectors. A depth offset moves each corner toward the eye along its own line
// of sight (orthographic: against the view direction), so the quad's place on screen is unchanged.
// `keepOrder`: draw in the order given (the smooth sprites stage, sorted far to near), not grouped by texture.
void buildSpriteVertices(std::vector<SpriteItem> sprites, const Camera& camera, std::vector<Vertex>& vertices,
                         std::vector<SpriteRange>& ranges, bool keepOrder = false);

} // namespace dangine
