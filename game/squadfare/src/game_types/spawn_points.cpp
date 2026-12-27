#include "game_types/spawn_points.h"

#include <dangine/components.h>
#include <dangine/log.h>
#include <dangine/prefabs.h>

#include <nlohmann/json.hpp>

#include <random>

namespace squadfare {

using namespace dangine;

namespace {
constexpr std::string_view kKind = "spawn_point";
std::mt19937& rng() {
    static std::mt19937 r{std::random_device{}()};
    return r;
}
} // namespace

void registerSpawnPoints(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>();
        all.push_back(kKind);
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (kind != kKind) return prev ? prev(kind, at, yawDeg) : kNoEntity;
        const EntityId e = s->registry.create();
        s->registry.add<Name>(e, {std::string(kKind)});
        s->registry.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
        s->registry.add<SpawnPoint>(e, {});
        return e;
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (kind == kKind) return std::string_view("Spawns");
        return prev ? prev(kind) : std::string_view();
    };
    // The groups from the level entry, on any entity that lists them (spawn points, the player_start).
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        const auto g = entry.find("groups");
        if (g == entry.end() || !g->is_array()) return;
        SpawnPoint sp;
        for (const nlohmann::json& name : *g)
            if (name.is_string()) sp.groups.push_back(name.get<std::string>());
        if (SpawnPoint* have = sc.registry.get<SpawnPoint>(e)) *have = std::move(sp);
        else sc.registry.add<SpawnPoint>(e, std::move(sp));
    };
}

std::optional<glm::vec3> findSpawn(Scene& scene, std::string_view group) {
    std::vector<glm::vec3> found;
    scene.registry.each<SpawnPoint, Transform>([&](EntityId, SpawnPoint& sp, Transform& t) {
        for (const std::string& g : sp.groups)
            if (g == group) return found.push_back(t.position);
    });
    if (found.empty()) {
        log::warn("squadfare: no spawn points in group '{}'", group);
        return std::nullopt;
    }
    return found[std::uniform_int_distribution<std::size_t>(0, found.size() - 1)(rng())];
}

} // namespace squadfare
