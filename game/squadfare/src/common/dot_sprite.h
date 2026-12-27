#pragma once
// A small round shaded sprite in one colour (projectiles, dropped items), made once per colour.
#include <dangine/renderer.h>

#include <glm/vec3.hpp>

namespace squadfare {

dangine::TextureHandle dotSprite(dangine::Renderer& r, const glm::vec3& rgb);

} // namespace squadfare
