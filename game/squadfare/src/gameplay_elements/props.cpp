#include "gameplay_elements/props.h"

#include <dangine/components.h>
#include <dangine/data_tables.h>
#include <dangine/log.h>

#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
struct PropKind {
    std::string id, model;
    float scale = 1.0f;
};

const std::vector<PropKind>& propKinds() {
    static std::vector<PropKind> kinds;
    static const bool tracked = [] {
        onDataTableChanged("props", [](const DataTable& t) {
            kinds.clear();
            for (int row = 0; row < t.rowCount(); ++row)
                kinds.push_back({t.id(row), t.getString(row, "model"), t.getFloat(row, "scale", 1.0f)});
        });
        return true;
    }();
    (void)tracked;
    return kinds;
}

const PropKind* findProp(std::string_view kind) {
    for (const PropKind& p : propKinds())
        if (p.id == kind) return &p;
    return nullptr;
}

EntityId spawnProp(Scene& scene, const PropKind& p, const glm::vec3& at, float yawDeg) {
    Registry& reg = scene.registry;
    const ModelAsset* model = scene.renderer ? scene.assets.model(*scene.renderer, p.model) : nullptr;
    if (scene.renderer && !model) log::warn("squadfare: prop {} has no model {}", p.id, p.model);
    const EntityId e = reg.create();
    reg.add<Name>(e, {p.id});
    reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg, .scale = glm::vec3(p.scale)});
    if (model) reg.add<ModelVisual>(e, {.model = model});
    reg.add<Tint>(e, {glm::vec3(1.0f)});
    return e;
}
} // namespace

void registerProps(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& reg = scene.prefabs;
    reg.look = [prev = std::move(reg.look)](std::string_view kind) {
        const PropKind* p = findProp(kind);
        if (!p) return prev ? prev(kind) : PrefabLook{};
        return PrefabLook{{{.kind = PrefabLook::Kind::Model, .path = p->model, .size = glm::vec3(p->scale)}}};
    };
    reg.names = [prev = std::move(reg.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>{};
        for (const PropKind& p : propKinds()) all.push_back(p.id);
        return all;
    };
    reg.spawn = [s, prev = std::move(reg.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (const PropKind* p = findProp(kind)) return spawnProp(*s, *p, at, yawDeg);
        return prev ? prev(kind, at, yawDeg) : kNoEntity;
    };
    reg.group = [prev = std::move(reg.group)](std::string_view kind) {
        if (findProp(kind)) return std::string_view("Props");
        return prev ? prev(kind) : std::string_view();
    };
}

} // namespace squadfare
