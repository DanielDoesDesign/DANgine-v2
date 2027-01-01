#include "gameplay_elements/gun_pickup.h"

#include "guns/gun.h"
#include "guns/gun_controller.h"

#include <dangine/components.h>
#include <dangine/log.h>
#include <dangine/math.h>
#include <dangine/prefabs.h>
#include <dangine/scene.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <span>
#include <string_view>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr std::string_view kKind = "gun_pickup";

const ParamSpec kParams[] = {
    {"gun", ParamKind::Choice, "machine_gun", "the gun lying here (a guns.csv id)", "guns"},
};

const GunSpec* specOf(const std::string& id) {
    for (const GunSpec& g : gunSpecs())
        if (g.id == id) return &g;
    return nullptr;
}

// The gun's model at its scale, its lowest point on the ground (the model's origin is the grip).
void show(Scene& scene, EntityId e, const GunSpec& gun) {
    Registry& reg = scene.registry;
    Transform* t = reg.get<Transform>(e);
    if (!t) return;
    t->scale = glm::vec3(gun.scale);
    const ModelAsset* m = scene.renderer && !gun.model.empty() ? scene.assets.model(*scene.renderer, gun.model) : nullptr;
    if (!m) return;
    ModelVisual* v = reg.get<ModelVisual>(e);
    if (!v) v = &reg.add<ModelVisual>(e, {});
    v->model = m;
    v->lift = -m->obj.boundsMin.y * gun.scale;
}
} // namespace

void registerGunPickups(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    registerParamChoices("guns", [] {
        std::vector<std::string> ids;
        for (const GunSpec& g : gunSpecs()) ids.push_back(g.id);
        return ids;
    });
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>{};
        all.push_back(kKind);
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (kind != kKind) return prev ? prev(kind, at, yawDeg) : kNoEntity;
        Registry& reg = s->registry;
        const EntityId e = reg.create();
        reg.add<Name>(e, {std::string(kind)});
        reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
        reg.add<GunPickup>(e, {.gun = kParams[0].fallback});
        if (const GunSpec* g = specOf(kParams[0].fallback)) show(*s, e, *g);
        return e;
    };
    p.look = [prev = std::move(p.look)](std::string_view kind) { // the default gun, as show() lays it
        if (kind != kKind) return prev ? prev(kind) : PrefabLook{};
        const GunSpec* g = specOf(kParams[0].fallback);
        if (!g || g->model.empty()) return PrefabLook{};
        return PrefabLook{{{.kind = PrefabLook::Kind::Model, .path = g->model, .size = glm::vec3(g->scale), .ground = true}}};
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (kind == kKind) return std::string_view("Weapons");
        return prev ? prev(kind) : std::string_view();
    };
    p.params = [prev = std::move(p.params)](std::string_view kind) -> std::span<const ParamSpec> {
        if (kind == kKind) return kParams;
        return prev ? prev(kind) : std::span<const ParamSpec>();
    };
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        GunPickup* pick = sc.registry.get<GunPickup>(e);
        if (!pick) return;
        pick->gun = entry.value("gun", std::string(kParams[0].fallback));
        if (const GunSpec* g = specOf(pick->gun)) show(sc, e, *g);
        else log::warn("gun_pickup: no gun '{}' in guns.csv", pick->gun);
    };
}

void gunPickupSystem(Scene& scene) {
    Registry& reg = scene.registry;
    GunController* guns = possessedGuns(scene);
    const Transform* player = scene.playerEntity != kNoEntity ? reg.get<Transform>(scene.playerEntity) : nullptr;
    std::vector<EntityId> taken;
    reg.each<GunPickup>([&](EntityId e, GunPickup& pick) {
        const GunSpec* g = specOf(pick.gun);
        const Transform* t = reg.get<Transform>(e);
        if (!g || !t) return;
        const ModelVisual* v = reg.get<ModelVisual>(e);
        if (t->scale.x != g->scale || !v || !v->model) show(scene, e, *g); // a table edit (scale, model): as the hand's
        if (player && math::flatLength(player->position - t->position) <= kGunPickupReach &&
            std::abs(player->position.y - t->position.y) < 1.5f && guns && guns->give(g->id))
            taken.push_back(e);
    });
    for (EntityId e : taken) reg.destroy(e);
}

} // namespace squadfare
