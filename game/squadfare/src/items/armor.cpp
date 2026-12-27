#include "items/armor.h"

#include <dangine/data_table.h>
#include <dangine/log.h>

#include <algorithm>

namespace squadfare {

const std::vector<ArmorClass>& armorClasses() {
    static const std::vector<ArmorClass> all = [] {
        std::vector<ArmorClass> out;
        dangine::DataTable t;
        std::string error;
        if (!t.load("assets/data/armor.csv", error)) {
            dangine::log::warn("squadfare: {}", error);
            return out;
        }
        for (int row = 0; row < t.rowCount(); ++row) {
            ArmorClass a;
            a.id = t.id(row);
            const std::string slots = t.getString(row, "slots");
            for (std::size_t at = 0; at <= slots.size();) {
                const std::size_t bar = std::min(slots.find('|', at), slots.size());
                if (bar > at) a.slots.push_back(slots.substr(at, bar - at));
                at = bar + 1;
            }
            a.mass = t.getFloat(row, "mass", a.mass);
            a.jetpackBurnRate = t.getFloat(row, "jetpack_burn_rate", a.jetpackBurnRate);
            a.suitCost = t.getInt(row, "suit_cost", a.suitCost);
            out.push_back(std::move(a));
        }
        return out;
    }();
    return all;
}

const ArmorClass* findArmorClass(std::string_view id) {
    for (const ArmorClass& a : armorClasses())
        if (a.id == id) return &a;
    return nullptr;
}

} // namespace squadfare
