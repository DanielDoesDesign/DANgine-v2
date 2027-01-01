#include "guns/gun_aim.h"

#include <dangine/data_tables.h>

#include <map>

namespace squadfare {

using namespace dangine;

namespace {
std::map<std::string, GunAim, std::less<>>& table() {
    static std::map<std::string, GunAim, std::less<>> all;
    static const bool tracked = [] {
        onDataTableChanged("gun_aim", [](const DataTable& t) {
            all.clear();
            for (int row = 0; row < t.rowCount(); ++row) {
                GunAim a;
                a.mode = t.getString(row, "mode") == "first_bounce" ? AimMode::FirstBounce : AimMode::Direct;
                a.recoil = t.getFloat(row, "recoil", 0.0f);
                a.recoilMax = t.getFloat(row, "recoil_max", 0.0f);
                a.recoilRecover = t.getFloat(row, "recoil_recover", 0.0f);
                a.radius = t.getFloat(row, "radius", 3.0f);
                all[t.getString(row, "id")] = a;
            }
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
