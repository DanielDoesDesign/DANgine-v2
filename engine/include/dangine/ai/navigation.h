#pragma once
// An agent's Navigation component (docs/engine/ai.md): which way to go towards a named target. The engine
// holds the component and asks one navigator, which a game wires at runtime (Squadfare: its flow fields),
// so a brain asks "which way" without knowing how the way is found.
//
//   setNavigator([&flow](Scene& s, EntityId who, const std::string& target, const glm::vec3& at) {
//       TileStep* step = s.registry.get<TileStep>(who);          // `who` keeps its own state
//       return flow.stepAt(target, step ? *step : s.registry.add<TileStep>(who), at); });
//   scene.registry.add<Navigation>(mob, {.target = "command"});
//   glm::vec3 dir = navigate(agent); // zero when there is no way (yet)
#include <dangine/agent.h>

#include <functional>
#include <string>

namespace dangine {

struct Navigation {
    std::string target; // the navigator's name for where to go (a flow field's)
};

// The way for `who` from `at` towards `target` (horizontal, unit length or zero). `who` lets a navigator
// keep per-mover state (a tile follower's current and next tile).
using NavigatorFn = std::function<glm::vec3(Scene& scene, EntityId who, const std::string& target, const glm::vec3& at)>;
void setNavigator(NavigatorFn fn);

// The agent's way towards its Navigation target; zero without a slot, a navigator or a way.
glm::vec3 navigate(Agent& agent);

} // namespace dangine
