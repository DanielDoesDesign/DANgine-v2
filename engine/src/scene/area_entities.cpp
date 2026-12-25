#include <dangine/area_entities.h>
#include <dangine/components.h>


#include <nlohmann/json.hpp>

#include <format>
#include <set>

namespace dangine {


namespace {
std::string goneFlag(const Scene& scene, int index) { return std::format("gone:{}:{}", scene.world.name, index); }

// The placed entries (LevelRef indices) live right now.
std::set<int> liveEntries(const Scene& scene) {
    std::set<int> live;
    for (Entity e : scene.registry.entities()) {
        if (const LevelRef* ref = scene.registry.get<LevelRef>(e)) live.insert(ref->index);
    }
    return live;
}
} // namespace

void areaTrackSystem(Scene& scene) {
    if (scene.world.areas.areas.empty()) return;
    auto& reg = scene.registry;
    std::vector<Entity> fresh; // first seen: they get their components after the loop
    reg.each<Transform>([&](Entity e, Transform& t) {
        AreaTracked* tracked = reg.get<AreaTracked>(e);
        if (!tracked) {
            fresh.push_back(e);
            return;
        }
        if (tracked->at == t.position || reg.has<Asleep>(e)) return;
        tracked->at = t.position;
        if (InArea* in = reg.get<InArea>(e)) in->area = areaAt(scene.world.areas, t.position);
    });
    for (Entity e : fresh) {
        const glm::vec3 at = reg.get<Transform>(e)->position;
        reg.add<AreaTracked>(e, {at});
        reg.add<InArea>(e, {areaAt(scene.world.areas, at)});
    }
}

std::size_t areaTrackedCount(const Scene& scene) { return scene.registry.count<InArea>(); }

int placedArea(const Scene& scene, int index) {
    if (index < 0 || index >= static_cast<int>(scene.world.map.entities.size())) return -1;
    return areaAt(scene.world.areas, scene.world.map.entities[static_cast<std::size_t>(index)].position);
}

void onAreaLoaded(Scene& scene, int area, const nlohmann::json& entries) {
    if (area < 0) return;
    const std::set<int> live = liveEntries(scene);
    std::vector<Entity> spawned;
    for (int i = 0; i < static_cast<int>(scene.world.map.entities.size()); ++i) {
        if (placedArea(scene, i) != area || live.contains(i) || scene.flags.contains(goneFlag(scene, i))) continue;
        const auto& spawn = scene.levelHooks.spawnPlaced;
        if (const Entity e = spawn ? spawn(scene, static_cast<std::size_t>(i), entries) : kNoEntity; e != kNoEntity)
            spawned.push_back(e);
    }
    for (Entity e : spawned) { // sprites standing still take one light sample (lightingSystem does it on load)
        const SpriteVisual* s = scene.registry.get<SpriteVisual>(e);
        const Transform* t = scene.registry.get<Transform>(e);
        if (!s || !t || scene.registry.has<Body>(e)) continue;
        const glm::vec3 light = s->fullbright ? glm::vec3(1.0f)
                                              : sampleGridLight(scene.world.map, scene.world.lighting, t->position + glm::vec3(0, 0.5f, 0));
        scene.registry.add<LitTint>(e, {light});
    }
    if (scene.levelHooks.afterSpawn) scene.levelHooks.afterSpawn(scene); // e.g. monster levels, opened chests
}

void onAreaUnloaded(Scene& scene, int area) {
    if (area < 0) return;
    auto& reg = scene.registry;
    const std::set<int> live = liveEntries(scene);
    for (int i = 0; i < static_cast<int>(scene.world.map.entities.size()); ++i) {
        if (placedArea(scene, i) == area && !live.contains(i)) scene.flags.insert(goneFlag(scene, i));
    }
    std::vector<Entity> leaving;
    for (Entity e : reg.entities()) {
        const LevelRef* ref = reg.get<LevelRef>(e);
        if (!ref || placedArea(scene, ref->index) != area || e == scene.playerEntity) continue;
        const auto& unloadable = scene.levelHooks.unloadable;
        if (!(unloadable ? unloadable(reg, e) : reg.has<Body>(e) && !reg.has<Solid>(e))) continue;
        leaving.push_back(e);
    }
    for (Entity e : leaving) {
        if (const ModelVisual* m = reg.get<ModelVisual>(e); m && scene.renderer) {
            for (const MeshHandle h : m->baked) scene.renderer->destroyMesh(h);
        }
        reg.destroy(e);
    }
}

} // namespace dangine
