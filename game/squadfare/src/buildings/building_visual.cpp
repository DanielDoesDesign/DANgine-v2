#include "buildings/building_visual.h"

#include <dangine/assets.h>
#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>

#include <algorithm>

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

namespace {
const CVar* g_delay = nullptr;
const CVar* g_gap = nullptr;
float g_wait = 0.0f; // until the next load, over all buildings
std::string g_loading; // the model on its way (read on a worker, uploaded in the frame's commit budget)
int g_waiting = 0;   // damaged states not loaded yet, last tick

void registerPreloadSettings() {
    if (g_delay) return;
    g_delay = cvars().add("sf_building_preload_delay", "5", "seconds after a building spawns before its damaged-state models load");
    g_gap = cvars().add("sf_building_preload_gap", "0.5", "seconds between two damaged-state model loads, over all buildings");
    watch("sf_building_states_waiting", [] { return static_cast<double>(g_waiting); }, "buildings' damaged-state models not loaded yet");
}
} // namespace

float buildingPreloadDelay() {
    registerPreloadSettings();
    return g_delay->asFloat();
}

void buildingPreloadSystem(Scene& scene, float dt) {
    registerPreloadSettings();
    if (!scene.renderer) return;
    if (!g_loading.empty()) { // one at a time: the gap starts when it is on the GPU
        if (scene.assets.modelPending(g_loading)) g_wait = g_gap->asFloat();
        else g_loading.clear();
    }
    g_wait = std::max(0.0f, g_wait - dt);
    g_waiting = 0;
    scene.registry.each<BuildingVisual>([&](EntityId, BuildingVisual& v) {
        v.preloadIn = std::max(0.0f, v.preloadIn - dt);
        while (v.preloaded < static_cast<int>(v.models.size())) { // skip the empty and the cached ones: free
            const std::string& path = v.models[static_cast<std::size_t>(v.preloaded)];
            if (!path.empty() && !scene.assets.models.contains(path) && !scene.assets.modelPending(path)) break;
            ++v.preloaded;
        }
        if (v.preloaded >= static_cast<int>(v.models.size())) return;
        g_waiting += static_cast<int>(v.models.size()) - v.preloaded;
        if (v.preloadIn > 0.0f || g_wait > 0.0f || !g_loading.empty()) return;
        g_loading = v.models[static_cast<std::size_t>(v.preloaded++)];
        scene.assets.modelAsync(*scene.renderer, g_loading); // nothing read on this thread
        g_wait = g_gap->asFloat();
    });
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
        if (!path.empty()) mv.model = scene.assets.model(*scene.renderer, path); // loaded by buildingPreloadSystem, or now if it is not yet
        else if (state == static_cast<int>(BuildingState::Destroyed)) mv.model = nullptr;
        if (mv.model != before) { // a light bake of the old model would still be drawn: drop it
            for (MeshHandle m : mv.baked) scene.renderer->destroyMesh(m);
            mv.baked.clear();
        }
    });
}

} // namespace squadfare
