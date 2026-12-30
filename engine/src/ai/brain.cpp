#include <dangine/ai/brain.h>

#include <dangine/ai/brain_trace.h>
#include <dangine/ai/decision_tree.h>
#include <dangine/log.h>

#include <unordered_map>

namespace dangine {

namespace {
std::unordered_map<std::string, BrainFn>& brains() {
    static std::unordered_map<std::string, BrainFn> m;
    return m;
}

// The controller "brain": counts the state's time, then runs the agent's brain type.
void brainController(Agent& agent, float dt) {
    Brain* brain = agent.get<Brain>();
    if (!brain) return;
    brain->stateTime += dt;
    const auto it = brains().find(brain->type);
    if (it == brains().end()) {
        log::warn("brain: no brain type '{}'", brain->type);
        agent.intent() = Intent{};
        return;
    }
    beginThink(agent.id()); // the tracked agent's think is recorded (brain_trace.h)
    it->second(agent, *brain, dt);
    endThink(*brain, dt);
}

bool registered = [] {
    registerController("brain", brainController);
    return true;
}();
} // namespace

void setBrainState(Brain& brain, std::string_view state) {
    if (brain.state == state) return;
    brain.state = state;
    brain.stateTime = 0.0f;
}

bool setDecision(Brain& brain, const Decision& decision) {
    if (brain.decision == decision.path) return false;
    brain.decision = decision.path;
    return true;
}

float brainRandom(Brain& brain) {
    std::uint32_t& s = brain.rng;
    if (s == 0) s = 1;
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) / static_cast<float>(1u << 24);
}

void registerBrain(const std::string& type, BrainFn fn) { brains()[type] = std::move(fn); }
bool hasBrain(const std::string& type) { return brains().contains(type); }

} // namespace dangine
