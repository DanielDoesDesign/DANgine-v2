#include "items/inventory.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/log.h>

namespace squadfare {

using namespace dangine;

void Inventory::add(std::string_view id, int amount) {
    if (id.empty() || amount <= 0) return;
    auto it = resources.find(id);
    if (it == resources.end()) resources.emplace(std::string(id), amount);
    else it->second += amount;
}

bool Inventory::consume(std::string_view id, int amount) {
    auto it = resources.find(id);
    if (it == resources.end() || it->second < amount) return false;
    it->second -= amount;
    return true;
}

int Inventory::get(std::string_view id) const {
    const auto it = resources.find(id);
    return it == resources.end() ? 0 : it->second;
}

// ammo.csv, kept in step with the table; a row with no name shows its id.
const std::vector<AmmoType>& ammoTypes() {
    registerSquadfareReflection();
    return tableRows<AmmoType>("ammo", [](AmmoType& a, const DataTable&, int) {
        if (a.name.empty()) a.name = a.id;
    });
}

const AmmoType* findAmmoType(std::string_view id) {
    for (const AmmoType& a : ammoTypes())
        if (a.id == id) return &a;
    return nullptr;
}

void giveStartingAmmo(Inventory& inv) {
    for (const char* id : {"bullets", "grenades", "discs"}) inv.add(id, 999); // starting_ammo_count
}

} // namespace squadfare
