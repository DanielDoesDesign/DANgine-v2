#include "guns/gun.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>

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

// guns.csv, a reflected field per column (data/reflection.cpp), in slot order, kept in step with the
// table. A row with no name shows its id, no slot takes its row's place, no fire mode is a
// projectile, no classes allow every armour class.
const std::vector<GunSpec>& gunSpecs() {
    static std::vector<GunSpec> guns;
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("guns", [](const DataTable& t) {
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
            std::stable_sort(guns.begin(), guns.end(), [](const GunSpec& a, const GunSpec& b) { return a.slot < b.slot; });
        });
        return true;
    }();
    (void)tracked;
    return guns;
}

void registerFireMode(const std::string& name, FireMode mode) { modes()[name] = std::move(mode); }

const FireMode* findFireMode(const std::string& name) {
    const auto it = modes().find(name);
    return it == modes().end() ? nullptr : &it->second;
}

} // namespace squadfare
