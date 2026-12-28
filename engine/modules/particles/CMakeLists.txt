# dangine_particles: sprite particles in bursts (lifetime, velocity, gravity, drag, shrink and a
# dithered fade), simulated in the fixed tick and drawn as camera-facing sprites
# (docs/engine/combat.md, "Particles").
dangine_module(particles
    src/effect.cpp
    src/particles.cpp
)
