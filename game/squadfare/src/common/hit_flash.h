#pragma once
// What a hit looks like (common/hit_flash.gd): the target flashes white for 0.15 s and throws sparks
// from its middle.
namespace dangine {
struct Scene;
}
namespace dangine::particles {
class ParticleSystem;
}

namespace squadfare {

// Defines the "hit" burst and subscribes to the combat module's hits.
void registerHitFlash(dangine::particles::ParticleSystem& particles);

} // namespace squadfare
