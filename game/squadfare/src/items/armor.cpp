#include "items/armor.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>

#include <algorithm>

namespace squadfare {

// armor.csv, kept in step with the table; "slots" is a list (Primary|Secondary|...).
const std::vector<ArmorClass>& armorClasses() {
    registerSquadfareReflection();
    return dangine::tableRows<ArmorClass>("armor", [](ArmorClass& a, const dangine::DataTable& t, int row) {
        const std::string slots = t.getString(row, "slots");
        for (std::size_t at = 0; at <= slots.size();) {
            const std::size_t bar = std::min(slots.find('|', at), slots.size());
            if (bar > at) a.slots.push_back(slots.substr(at, bar - at));
            at = bar + 1;
        }
    });
}

const ArmorClass* findArmorClass(std::string_view id) {
    for (const ArmorClass& a : armorClasses())
        if (a.id == id) return &a;
    return nullptr;
}

} // namespace squadfare
