#pragma once
// An agent's Navigation slot (docs/engine/ai.md): which way to go towards a named target. The engine
// holds the slot and asks one navigator, which a game wires at runtime (Squadfare: its flow fields),
// so a brain asks "which way" without knowing how the way is found.
//
//   setNavigator([&flow](Scene&, const std::string& target, const glm::vec3& at) {
//       return flow.smoothAt(target, at); });
//   scene.registry.add<Navigation>(mob, {.target = "player"});
//   glm::vec3 dir = navigate(agent); // zero when there is no way (yet)
#include <dangine/agent.h>

#include <functional>
#include <string>

namespace dangine {

struct Navigation {
    std::string target; // the navigator's name for where to go (a flow field's)
};

// The way from `at` towards `target` (horizontal, unit length or zero).
using NavigatorFn = std::function<glm::vec3(Scene& scene, const std::string& target, const glm::vec3& at)>;
void setNavigator(NavigatorFn fn);

// The agent's way towards its Navigation target; zero without a slot, a navigator or a way.
glm::vec3 navigate(Agent& agent);

} // namespace dangine
