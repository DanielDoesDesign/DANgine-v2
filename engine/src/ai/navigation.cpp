#include <dangine/ai/navigation.h>

#include <glm/geometric.hpp>

namespace dangine {

namespace {
NavigatorFn& navigator() {
    static NavigatorFn fn;
    return fn;
}
} // namespace

void setNavigator(NavigatorFn fn) { navigator() = std::move(fn); }

glm::vec3 navigate(Agent& agent) {
    const Navigation* nav = agent.get<Navigation>();
    if (!nav || nav->target.empty() || !navigator()) return glm::vec3(0.0f);
    glm::vec3 d = navigator()(agent.scene(), agent.id(), nav->target, agent.transform().position);
    d.y = 0.0f;
    const float len = glm::length(d);
    return len > 1e-5f ? d / len : glm::vec3(0.0f);
}

} // namespace dangine
