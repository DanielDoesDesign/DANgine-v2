#pragma once
// CPU side of billboard sprites: Doom-style upright quads that turn about the vertical axis
// to face the camera. Built once per frame, grouped by texture, drawn with the world shader
// (texture cut-out, fog, light bands) and the world depth buffer.
#include <dangine/renderer.h>

#include <vector>

namespace dangine {

struct SpriteItem {
    TextureHandle texture = 0;
    glm::vec3 position{0.0f}; // bottom centre
    glm::vec2 size{1.0f};     // width, height
    glm::vec4 uvRect{0.0f, 0.0f, 1.0f, 1.0f};
    glm::vec4 tint{1.0f};
};

struct SpriteRange {
    TextureHandle texture = 0;
    int first = 0; // vertex index
    int count = 0; // vertices (6 per sprite)
};

// Fills `vertices` (6 per sprite, triangle list) and `ranges` (one per texture, in order).
// The quads span the camera's right vector, so they always face it head-on in yaw.
void buildSpriteVertices(std::vector<SpriteItem> sprites, float cameraYaw, std::vector<Vertex>& vertices,
                         std::vector<SpriteRange>& ranges);

} // namespace dangine
