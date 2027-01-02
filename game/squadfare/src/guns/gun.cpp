#include "guns/gun.h"

#include "data/reflection.h"

#include <dangine/assets.h>
#include <dangine/components.h>
#include <dangine/data_tables.h>
#include <dangine/log.h>
#include <dangine/prefab_files.h>
#include <dangine/scene.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <ranges>

namespace squadfare {

using namespace dangine;

namespace {
std::map<std::string, FireMode>& modes() {
    static std::map<std::string, FireMode> m;
    return m;
}

std::vector<Gun>& store() {
    static std::vector<Gun> guns;
    return guns;
}

void readGuns() {
    std::vector<Gun>& guns = store();
    guns.clear();
    for (const std::string& id : prefabFilesOf("guns")) {
        Gun g;
        if (!readPrefabComponent(id, g)) log::warn("squadfare: {} has no Gun component", prefabFilePath(id));
        g.id = id;
        if (g.name.empty()) g.name = id;
        guns.push_back(std::move(g));
    }
    std::ranges::stable_sort(guns, {}, &Gun::slot);
}
} // namespace

// Kept in step with the files and their table.
const std::vector<Gun>& gunKinds() {
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("guns", [](const DataTable&) { readGuns(); });
        return true;
    }();
    (void)tracked;
    return store();
}

void reloadGunKinds() {
    gunKinds();
    readGuns();
}

void previewGun(const Gun& edit) {
    gunKinds();
    for (Gun& g : store())
        if (g.id == edit.id) {
            g.model = edit.model, g.scale = edit.scale, g.projectile = edit.projectile;
            g.grip = edit.grip, g.muzzle = edit.muzzle, g.muzzleEffect = edit.muzzleEffect;
        }
}

bool saveGun(const Gun& gun, std::string& message) {
    Gun g = gun;
    const auto round = [](float& v, float to) { v = std::round(v * to) / to; };
    for (glm::vec3* v : {&g.grip.position, &g.grip.rotation, &g.muzzle.position, &g.muzzle.rotation})
        for (int i = 0; i < 3; ++i) round((*v)[i], 10000.0f); // a tenth of a millimetre
    round(g.scale, 1000.0f);
    if (!writePrefabComponent(g.id, g, message)) return false;
    reloadGunKinds();
    return true;
}

bool armorMayCarry(const Gun& gun, std::string_view armorClass) {
    for (const auto part : std::views::split(gun.classes, '|'))
        if (std::string_view(part.begin(), part.end()) == armorClass) return true;
    return false;
}

void registerGunPrefabs() {
    static const bool done = (finishPrefabsWith<Gun>([](Scene& scene, EntityId e, const PrefabComponents&) {
        Registry& reg = scene.registry;
        Gun& g = *reg.get<Gun>(e);
        g.id = reg.get<Name>(e)->kind;
        reg.get<Transform>(e)->scale = glm::vec3(g.scale);
        const ModelAsset* m = scene.renderer && !g.model.empty() ? scene.assets.model(*scene.renderer, g.model) : nullptr;
        if (m) reg.add<ModelVisual>(e, {.model = m, .lift = -m->obj.boundsMin.y * g.scale}); // standing on the ground
    }), true);
    (void)done;
}

void registerFireMode(const std::string& name, FireMode mode) { modes()[name] = std::move(mode); }

const FireMode* findFireMode(const std::string& name) {
    const auto it = modes().find(name);
    return it == modes().end() ? nullptr : &it->second;
}

} // namespace squadfare
