#include "agents/movement/jetpack.h"

#include "agents/movement/move_actions.h"
#include "common/ground.h"

#include <dangine/components.h>
#include <dangine/particles/particles.h>

#include <algorithm>

namespace squadfare {

using namespace dangine;

void jetTick(PlayerInput& in, Jetpack& jet, float dt) {
    jet.jetting = in.holding(moveActions().jet) && jet.fuel > 0.0f;
    in.lift = jet.jetting ? jet.force : 0.0f;
    jet.fuel = jet.jetting ? std::max(0.0f, jet.fuel - jet.drain * dt) : std::min(jet.fuelMax, jet.fuel + jet.regen * dt);
}

void defineJetPlume(particles::ParticleSystem& particles) {
    // A few hot puffs a tick, thrown down from the back.
    particles.define({.name = "jet", .count = 2, .speedMin = 1.5f, .speedMax = 3.0f, .lifeMin = 0.15f, .lifeMax = 0.3f,
                      .sizeStart = 0.06f, .sizeEnd = 0.02f, .colorStart = {1.0f, 0.9f, 0.4f, 1.0f},
                      .colorEnd = {0.8f, 0.25f, 0.05f, 1.0f}, .gravity = 0.0f, .drag = 2.0f,
                      .direction = {0.0f, -1.0f, 0.0f}, .spread = 15.0f});
}

void jetPlumeSystem(Scene& scene, particles::ParticleSystem& particles) {
    scene.registry.each<Jetpack, Transform>([&](EntityId, Jetpack& jet, Transform& t) {
        if (jet.jetting) particles.burst("jet", t.position + glm::vec3(0.0f, 0.25f, 0.0f), groundBelow(scene, t.position));
    });
}

} // namespace squadfare
