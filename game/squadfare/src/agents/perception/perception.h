#pragma once
// A mob's spatial queries on the occupancy grid (perception/perception_system.gd), for its brain:
//
// - separation: a push away from the occupants of its own cell and the 8 round it, within `radius`,
//   harder the closer, times `strength`. The source's co-directional dampening never runs (its check
//   of the intent node is always false), so it is left out.
// - resolveMovement: the cell one step (a cell) along `desired`. If another holds it, the first free
//   neighbour in the priority ring (ahead, ahead-left, ahead-right, left, back-left, back, back-right,
//   right) is steered at; boxed in, it slides perpendicular to `desired`, left or right at random.
// - adjacentTo: the target holds one of the 8 cells round it.
#include <dangine/occupancy/occupancy.h>
#include <dangine/scene.h>

#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

namespace squadfare {

glm::vec2 separation(const dangine::Occupancy& occ, const dangine::Scene& scene, dangine::EntityId self, const glm::vec3& at,
                     float radius, float strength);
glm::vec2 resolveMovement(const dangine::Occupancy& occ, dangine::EntityId self, const glm::vec3& at, glm::vec2 desired,
                          std::uint32_t& rng);
bool adjacentTo(const dangine::Occupancy& occ, const glm::vec3& at, dangine::EntityId target);

} // namespace squadfare
