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
// The flag's cloth: the part that takes its team's colour.
struct FlagCloth {};

// A box.obj part of the flag: its base at `base` (local), `size` across.
EntityId part(Scene& scene, EntityId parent, const glm::vec3& base, const glm::vec3& size, const glm::vec3& tint) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Transform>(e, {.position = base, .scale = size});
    if (const ModelAsset* model = scene.assets.model(*scene.renderer, "assets/models/box.obj")) reg.add<ModelVisual>(e, {.model = model});
    reg.add<Tint>(e, {tint});
    attachChild(scene, parent, e);
    return e;
}

const glm::vec3 kPoleBase{0.0f, 1.4642081f - 1.5f, 0.0f}, kPoleSize{0.2f, 3.0f, 0.2f};
const glm::vec3 kClothBase{0.0f, 2.4839666f - 0.4875f, 0.6006756f}, kClothSize{0.1f, 0.975f, 1.145f};

EntityId spawnFlag(Scene& scene, const glm::vec3& at, float yawDeg) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Name>(e, {std::string("flag")});
    reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
    reg.add<cb::Team>(e, {.id = 0});
    part(scene, e, kPoleBase, kPoleSize, glm::vec3(1.0f));                          // the pole
    reg.add<FlagCloth>(part(scene, e, kClothBase, kClothSize, buildingTint(0)));     // the cloth
    return e;
}
} // namespace

void setFlagTeam(Scene& scene, EntityId flag, int team) {
    Registry& reg = scene.registry;
    if (cb::Team* t = reg.get<cb::Team>(flag)) t->id = team;
    for (const EntityId c : childrenOf(scene, flag))
        if (reg.has<FlagCloth>(c))
            if (Tint* t = reg.get<Tint>(c)) t->color = buildingTint(team);
}

void registerFlags(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>{};
        all.push_back("flag");
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (kind == "flag") return spawnFlag(*s, at, yawDeg);
        return prev ? prev(kind, at, yawDeg) : kNoEntity;
    };
    p.look = [prev = std::move(p.look)](std::string_view kind) { // spawnFlag's parts, the cloth untinted by team
        if (kind != "flag") return prev ? prev(kind) : PrefabLook{};
        const auto box = [](glm::vec3 base, glm::vec3 size, glm::vec3 colour) {
            return PrefabLook::Part{.kind = PrefabLook::Kind::Model, .path = "assets/models/box.obj", .size = size, .offset = base, .colour = colour};
        };
        return PrefabLook{{box(kPoleBase, kPoleSize, glm::vec3(1.0f)), box(kClothBase, kClothSize, buildingTint(0))}};
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (kind == "flag") return std::string_view("Buildings");
        return prev ? prev(kind) : std::string_view();
    };
    // Its team from the level entry: the cloth takes the team's colour.
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        const Name* n = sc.registry.get<Name>(e);
        if (!n || n->kind != "flag" || !sc.registry.has<cb::Team>(e)) return;
        setFlagTeam(sc, e, entry.value("team", 0));
    };
}

} // namespace squadfare
