#include "guns/gun_aim.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/prefab_files.h>

#include <map>

namespace squadfare {

using namespace dangine;

namespace {
std::map<std::string, GunAim, std::less<>>& table() {
    static std::map<std::string, GunAim, std::less<>> all;
    static const bool tracked = [] {
        registerSquadfareReflection();
        onDataTableChanged("guns", [](const DataTable&) {
            all.clear();
            for (const std::string& id : prefabFilesOf("guns")) readPrefabComponent(id, all[id]);
        });
        return true;
    }();
    (void)tracked;
    return all;
}
} // namespace

const GunAim& gunAim(const std::string& gunId) {
    static const GunAim fallback;
    const auto& all = table();
    const auto it = all.find(gunId);
    return it == all.end() ? fallback : it->second;
}

} // namespace squadfare
