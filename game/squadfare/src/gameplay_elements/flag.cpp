#include "gameplay_elements/flag.h"

#include "buildings/building.h"

#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/scene_node.h>

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr int kStandTagBase = 0x5E000000; // the stands' collider tags (base + entity id)

// A box.obj part of a prop: its base at `base` (local), `size` across.
EntityId part(Scene& scene, EntityId parent, const glm::vec3& base, const glm::vec3& size, const glm::vec3& tint) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = base, .scale = size});
    if (const ModelAsset* model = scene.assets.model(*scene.renderer, "assets/models/box.obj")) reg.add<ModelVisual>(e, {.model = model});
    reg.add<Tint>(e, {tint});
    attachChild(scene, parent, e);
    return e;
}

EntityId spawnFlag(Scene& scene, std::string_view kind, const glm::vec3& at, float yawDeg) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Name>(e, {std::string(kind)});
    reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
    reg.add<cb::Team>(e, {.id = 0});
    if (kind == "flag") {
        part(scene, e, {0.0f, 1.4642081f - 1.5f, 0.0f}, {0.2f, 3.0f, 0.2f}, glm::vec3(1.0f));                  // the pole
        part(scene, e, {0.0f, 2.4839666f - 0.4875f, 0.6006756f}, {0.1f, 0.975f, 1.145f}, glm::vec3(1.0f));    // the cloth
    } else { // flag_stand: the disc, its collision cylinder as a box
        part(scene, e, {0.0f, -0.05f, 0.0f}, {0.6f, 0.1f, 0.6f}, buildingTint(0));
        const glm::vec3 half(0.3f, 0.05f, 0.3f);
        scene.world.collision.addBox({at - half, at + half}, kStandTagBase + static_cast<int>(e));
    }
    return e;
}

bool isFlag(std::string_view kind) { return kind == "flag" || kind == "flag_stand"; }
} // namespace

void registerFlags(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>{};
        all.insert(all.end(), {"flag", "flag_stand"});
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (isFlag(kind)) return spawnFlag(*s, kind, at, yawDeg);
        return prev ? prev(kind, at, yawDeg) : kNoEntity;
    };
    p.look = [prev = std::move(p.look)](std::string_view kind) { // spawnFlag's parts, the stand untinted by team
        if (!isFlag(kind)) return prev ? prev(kind) : PrefabLook{};
        const auto box = [](glm::vec3 base, glm::vec3 size, glm::vec3 colour) {
            return PrefabLook::Part{.kind = PrefabLook::Kind::Model, .path = "assets/models/box.obj", .size = size, .offset = base, .colour = colour};
        };
        if (kind == "flag")
            return PrefabLook{{box({0.0f, 1.4642081f - 1.5f, 0.0f}, {0.2f, 3.0f, 0.2f}, glm::vec3(1.0f)),
                               box({0.0f, 2.4839666f - 0.4875f, 0.6006756f}, {0.1f, 0.975f, 1.145f}, glm::vec3(1.0f))}};
        return PrefabLook{{box({0.0f, -0.05f, 0.0f}, {0.6f, 0.1f, 0.6f}, buildingTint(0))}};
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (isFlag(kind)) return std::string_view("Buildings");
        return prev ? prev(kind) : std::string_view();
    };
    // Its team from the level entry; the stand's disc takes the team's colour.
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        const Name* n = sc.registry.get<Name>(e);
        if (!n || !isFlag(n->kind) || !sc.registry.has<cb::Team>(e)) return;
        const int team = entry.value("team", 0);
        sc.registry.get<cb::Team>(e)->id = team;
        if (n->kind == "flag_stand")
            for (EntityId c : childrenOf(sc, e))
                if (Tint* t = sc.registry.get<Tint>(c)) t->color = buildingTint(team);
    };
}

} // namespace squadfare
