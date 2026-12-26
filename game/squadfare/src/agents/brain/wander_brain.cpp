#include "agents/brain/wander_brain.h"

#include "agents/movement/move_actions.h"

#include <dangine/ai/brain.h>

#include <cmath>

namespace squadfare {

using namespace dangine;

void registerWanderBrain() {
    registerBrain("wander", [](Agent& a, Brain& b, float) {
        // The heading stays in the intent between choices; board.goal.x holds when the next one is.
        if (b.stateTime < b.board.goal.x) return;
        b.stateTime = 0.0f;
        b.board.goal.x = 1.0f + 2.0f * brainRandom(b);
        Intent& in = a.intent();
        in.yaw = 0.0f;
        if (brainRandom(b) < 0.2f) { // a pause
            in.move = glm::vec2(0.0f);
            return;
        }
        const float angle = brainRandom(b) * 6.2831853f;
        in.move = moveFromWorld({std::cos(angle), std::sin(angle)});
    });
}

} // namespace squadfare
