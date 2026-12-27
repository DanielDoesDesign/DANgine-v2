#include "agents/perception/perception.h"

#include <dangine/components.h>

#include <array>
#include <cmath>
#include <glm/geometric.hpp>

namespace squadfare {

using namespace dangine;

namespace {
constexpr std::array<glm::ivec2, 8> kNeighbours{{{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}}};

int signOf(float v) { return v > 0.0f ? 1 : v < 0.0f ? -1 : 0; }

// _direction_priority: ahead first, then round to behind.
std::array<glm::ivec2, 8> directionPriority(glm::ivec2 f) {
    const glm::ivec2 l(-f.y, f.x), r(f.y, -f.x), b = -f;
    return {f, f + l, f + r, l, b + l, b, b + r, r};
}

// The push of one occupant on `at`.
glm::vec2 pushFrom(const Scene& scene, EntityId other, const glm::vec3& at, float radius, float strength) {
    const Transform* t = scene.registry.get<Transform>(other);
    if (!t) return glm::vec2(0.0f);
    const glm::vec2 diff(at.x - t->position.x, at.z - t->position.z);
    const float dist = glm::length(diff);
    if (dist < 0.001f || dist > radius) return glm::vec2(0.0f);
    return diff / dist * ((radius - dist) / radius) * strength;
}
} // namespace

glm::vec2 separation(const Occupancy& occ, const Scene& scene, EntityId self, const glm::vec3& at, float radius, float strength) {
    if (radius <= 0.0f || strength <= 0.0f) return glm::vec2(0.0f);
    const glm::ivec2 c = occ.grid.cellAt(at);
    glm::vec2 result(0.0f);
    for (const glm::ivec2 o : kNeighbours) {
        const EntityId other = occ.grid.occupant(c + o);
        if (other != kNoEntity && other != self) result += pushFrom(scene, other, at, radius, strength);
    }
    if (const EntityId here = occ.grid.occupant(c); here != kNoEntity && here != self) result += pushFrom(scene, here, at, radius, strength);
    return result;
}

glm::vec2 resolveMovement(const Occupancy& occ, EntityId self, const glm::vec3& at, glm::vec2 desired, std::uint32_t& rng) {
    if (glm::dot(desired, desired) < 0.0001f) return desired;
    const glm::vec2 flat = glm::normalize(desired);
    const glm::vec3 step = at + glm::vec3(flat.x, 0.0f, flat.y) * occ.grid.cellSize();
    const EntityId ahead = occ.grid.occupant(occ.grid.cellAt(step));
    if (ahead == kNoEntity || ahead == self) return desired;
    const glm::ivec2 c = occ.grid.cellAt(at);
    glm::ivec2 fwd(signOf(flat.x), signOf(flat.y));
    if (fwd == glm::ivec2(0)) fwd = {1, 0};
    for (const glm::ivec2 o : directionPriority(fwd)) {
        if (!occ.grid.isFree(c + o)) continue;
        const glm::vec3 centre = occ.grid.centre(c + o, at.y);
        const glm::vec2 to(centre.x - at.x, centre.z - at.z);
        return glm::length(to) > 1e-5f ? glm::normalize(to) : desired;
    }
    // Boxed in: slide perpendicular to break the deadlock.
    rng = rng * 1664525u + 1013904223u;
    const glm::vec2 perp(-flat.y, flat.x);
    return (rng >> 31) ? perp : -perp;
}

bool adjacentTo(const Occupancy& occ, const glm::vec3& at, EntityId target) {
    const glm::ivec2 c = occ.grid.cellAt(at);
    for (const glm::ivec2 o : kNeighbours)
        if (occ.grid.occupant(c + o) == target) return true;
    return false;
}

} // namespace squadfare
