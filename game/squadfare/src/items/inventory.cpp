#include "items/inventory.h"

#include <dangine/data_table.h>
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

namespace {
std::vector<AmmoType> load(const std::string& path) {
    std::vector<AmmoType> out;
    DataTable t;
    std::string error;
    if (!t.load(path, error)) {
        log::warn("squadfare: {}", error);
        return out;
    }
    for (int row = 0; row < t.rowCount(); ++row) {
        AmmoType a;
        a.id = t.getString(row, "id");
        a.name = t.getString(row, "name", a.id);
        a.maxStack = t.getInt(row, "max_stack", a.maxStack);
        a.pickupAmount = t.getInt(row, "pickup_amount", a.pickupAmount);
        a.unitAmount = t.getInt(row, "unit_amount", 0);
        a.unitCost = t.getInt(row, "unit_cost", 0);
        out.push_back(std::move(a));
    }
    return out;
}

std::vector<AmmoType>& table() {
    static std::vector<AmmoType> all = load("assets/data/ammo.csv");
    return all;
}
} // namespace

const std::vector<AmmoType>& ammoTypes() { return table(); }

const AmmoType* findAmmoType(std::string_view id) {
    for (const AmmoType& a : table())
        if (a.id == id) return &a;
    return nullptr;
}

void reloadAmmoTypes(const std::string& path) { table() = load(path); }

void giveStartingAmmo(Inventory& inv) {
    for (const char* id : {"bullets", "grenades", "discs"}) inv.add(id, 999); // starting_ammo_count
}

} // namespace squadfare
