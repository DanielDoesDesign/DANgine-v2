#include "guns/gun.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/log.h>

#include <algorithm>
#include <map>

namespace squadfare {

using namespace dangine;

namespace {
std::map<std::string, FireMode>& modes() {
    static std::map<std::string, FireMode> m;
    return m;
}

std::vector<GunSpec>& store() {
    static std::vector<GunSpec> guns;
    return guns;
}

// The gun's file onto its row: its look and links (a gun with none keeps the defaults: no model).
void applyGunFile(GunSpec& g) {
    GunFile f;
    std::string error;
    if (!loadGunFile(g.id, f, &error)) return log::warn("squadfare: gun {}: {}", g.id, error);
    g.model = f.model, g.scale = f.scale, g.projectile = f.projectile;
    g.grip = f.grip, g.muzzle = f.muzzle, g.muzzleEffect = f.muzzleEffect;
}
} // namespace

// guns.csv, a reflected field per column (data/reflection.cpp), in slot order, kept in step with the
// table. A row with no name shows its id, no slot takes its row's place, no fire mode is a
// projectile, no classes allow every armour class.
const std::vector<GunSpec>& gunSpecs() {
    std::vector<GunSpec>& guns = store();
    static const bool tracked = [&guns] {
        registerSquadfareReflection();
        onDataTableChanged("guns", [&guns](const DataTable& t) {
            guns = readRows<GunSpec>(t, [](GunSpec& g, const DataTable& t, int row) {
                if (g.name.empty()) g.name = g.id;
                if (t.getString(row, "slot").empty()) g.slot = row + 1;
                if (g.fire.empty()) g.fire = "projectile";
                const std::string classes = t.getString(row, "classes", "Light|Medium|Heavy");
                for (std::size_t at = 0; at <= classes.size();) {
                    const std::size_t bar = std::min(classes.find('|', at), classes.size());
                    if (bar > at) g.classes.push_back(classes.substr(at, bar - at));
                    at = bar + 1;
                }
            });
            for (GunSpec& g : guns) applyGunFile(g);
            std::stable_sort(guns.begin(), guns.end(), [](const GunSpec& a, const GunSpec& b) { return a.slot < b.slot; });
        });
        return true;
    }();
    (void)tracked;
    return guns;
}

void reloadGunFiles() {
    gunSpecs();
    for (GunSpec& g : store()) applyGunFile(g);
}

void previewGunFile(const GunFile& f) {
    gunSpecs();
    for (GunSpec& g : store())
        if (g.id == f.id) {
            g.model = f.model, g.scale = f.scale, g.projectile = f.projectile;
            g.grip = f.grip, g.muzzle = f.muzzle, g.muzzleEffect = f.muzzleEffect;
        }
}

void registerFireMode(const std::string& name, FireMode mode) { modes()[name] = std::move(mode); }

const FireMode* findFireMode(const std::string& name) {
    const auto it = modes().find(name);
    return it == modes().end() ? nullptr : &it->second;
}

} // namespace squadfare
