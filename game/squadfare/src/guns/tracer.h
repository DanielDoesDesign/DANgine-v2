#pragma once
// A hitscan's visible line (the source's beam meshes: LaserRifle._draw_beam, the shotgun's rays, the
// repair beam): still sparks along it that fade in a moment, in the world's pixel art.
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

void tracer(dangine::particles::ParticleSystem& particles, const glm::vec3& from, const glm::vec3& to, const glm::vec4& colour,
            float life = 0.12f, float size = 0.05f);

} // namespace squadfare
