#include "buildings/building_visual.h"

#include <dangine/assets.h>
#include <dangine/combat/damage.h>
#include <dangine/components.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

BuildingState buildingState(int health, int max) {
    const float pct = max > 0 ? static_cast<float>(health) / static_cast<float>(max) : 0.0f;
    if (pct <= 0.0f) return BuildingState::Destroyed;
    if (pct <= 0.25f) return BuildingState::QuarterDamaged;
    if (pct <= 0.5f) return BuildingState::HalfDamaged;
    return BuildingState::Normal;
}

void buildingVisualSystem(Scene& scene) {
    if (!scene.renderer) return;
    scene.registry.each<BuildingVisual, cb::Health, ModelVisual>([&](EntityId, BuildingVisual& v, cb::Health& h, ModelVisual& mv) {
        const int state = static_cast<int>(buildingState(h.value, h.max));
        if (state == v.shown) return;
        v.shown = state;
        const std::string& path = v.models[static_cast<std::size_t>(state)];
        // A state without its own model keeps the last one, but destroyed without one hides it.
        const ModelAsset* before = mv.model;
        if (!path.empty()) mv.model = scene.assets.model(*scene.renderer, path); // preloaded by spawnBuilding
        else if (state == static_cast<int>(BuildingState::Destroyed)) mv.model = nullptr;
        if (mv.model != before) { // a light bake of the old model would still be drawn: drop it
            for (MeshHandle m : mv.baked) scene.renderer->destroyMesh(m);
            mv.baked.clear();
        }
    });
}

} // namespace squadfare
