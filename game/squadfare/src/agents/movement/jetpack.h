#pragma once
// The jetpack (jetpack_controller.gd): while the jet key is held and there is fuel, an upward thrust
// (the engine's PlayerInput::lift) against gravity; the body's terminalUp caps the climb. A plume of
// particles while it fires.
#include <dangine/player_controller.h>
#include <dangine/scene.h>

namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

struct Jetpack {
    float force = 35.0f;      // jet_force, m/s^2 up (gravity is 15)
    float terminalUp = 20.0f; // terminal_y_up
    float fuel = 250.0f, fuelMax = 250.0f;
    float drain = 1.0f;       // fuel per second while jetting
    float regen = 0.5f;       // per second while not
    bool jetting = false;     // this tick (the plume, the sprite)
};

// Sets in.lift while the jet action is held and there is fuel; fuel drains and refills.
void jetTick(dangine::PlayerInput& in, Jetpack& jet, float dt);

// The plume's burst ("jet"), defined once in the particle pool.
void defineJetPlume(dangine::particles::ParticleSystem& particles);
// A puff under every jetpack that fires this tick.
void jetPlumeSystem(dangine::Scene& scene, dangine::particles::ParticleSystem& particles);

} // namespace squadfare
