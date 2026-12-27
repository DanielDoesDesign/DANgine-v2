#include "guns/gun.h"

#include <dangine/data_table.h>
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
} // namespace

std::vector<GunSpec> loadGuns(const std::string& path) {
    std::vector<GunSpec> guns;
    DataTable t;
    std::string error;
    if (!t.load(path, error)) {
        log::warn("squadfare: {}", error);
        return guns;
    }
    for (int row = 0; row < t.rowCount(); ++row) {
        GunSpec g;
        g.id = t.id(row);
        g.name = t.getString(row, "name", g.id);
        g.slot = t.getInt(row, "slot", row + 1);
        g.fire = t.getString(row, "fire", "projectile");
        g.interval = t.getFloat(row, "interval", g.interval);
        g.projectile = t.getString(row, "projectile");
        g.speed = t.getFloat(row, "speed", g.speed);
        g.pellets = t.getInt(row, "pellets", g.pellets);
        g.spread = t.getFloat(row, "spread", g.spread);
        g.range = t.getFloat(row, "range", g.range);
        g.damage = t.getInt(row, "damage", g.damage);
        g.knockback = t.getFloat(row, "knockback", g.knockback);
        g.damp = t.getFloat(row, "damp", g.damp);
        g.pierce = t.getInt(row, "pierce", g.pierce);
        g.heal = t.getInt(row, "heal", g.heal);
        g.reach = t.getFloat(row, "reach", g.reach);
        g.latch = t.getFloat(row, "latch", g.latch);
        g.model = t.getString(row, "model");
        g.ammo = t.getString(row, "ammo");
        g.cost = t.getInt(row, "cost", 0);
        g.baseAmmo = t.getInt(row, "base_ammo", 0);
        const std::string classes = t.getString(row, "classes", "Light|Medium|Heavy");
        for (std::size_t at = 0; at <= classes.size();) {
            const std::size_t bar = std::min(classes.find('|', at), classes.size());
            if (bar > at) g.classes.push_back(classes.substr(at, bar - at));
            at = bar + 1;
        }
        guns.push_back(g);
    }
    std::sort(guns.begin(), guns.end(), [](const GunSpec& a, const GunSpec& b) { return a.slot < b.slot; });
    return guns;
}

void registerFireMode(const std::string& name, FireMode mode) { modes()[name] = std::move(mode); }

const FireMode* findFireMode(const std::string& name) {
    const auto it = modes().find(name);
    return it == modes().end() ? nullptr : &it->second;
}

} // namespace squadfare
