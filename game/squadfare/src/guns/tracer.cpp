#include "guns/tracer.h"

#include <dangine/particles/particles.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace squadfare {

void tracer(dangine::particles::ParticleSystem& particles, const glm::vec3& from, const glm::vec3& to, const glm::vec4& colour, float life, float size) {
    constexpr float kStep = 0.12f; // metres between sparks
    dangine::particles::BurstSpec spec;
    spec.name = "tracer";
    spec.count = 1;
    spec.speedMin = spec.speedMax = 0.0f;
    spec.lifeMin = spec.lifeMax = life;
    spec.sizeStart = size;
    spec.sizeEnd = size * 0.5f;
    spec.colorStart = colour;
    spec.colorEnd = glm::vec4(glm::vec3(colour) * 0.6f, colour.a);
    spec.gravity = 0.0f;
    spec.drag = 0.0f;
    spec.fadeFrom = 0.3f;
    const float length = std::sqrt(glm::dot(to - from, to - from));
    const int sparks = std::clamp(static_cast<int>(length / kStep), 1, 400);
    for (int i = 0; i <= sparks; ++i) particles.burst(spec, from + (to - from) * (static_cast<float>(i) / sparks));
}

} // namespace squadfare
