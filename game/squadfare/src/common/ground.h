#pragma once
// The floor under a point, for effects that land on it (particles, drops, targets).
#include <glm/vec3.hpp>

namespace dangine {
struct Scene;
}

namespace squadfare {

// A ray down the collision world from just above `at`; at.y itself when nothing is below.
float groundBelow(const dangine::Scene& scene, const glm::vec3& at);

} // namespace squadfare
