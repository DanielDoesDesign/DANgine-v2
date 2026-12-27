#pragma once
// An agent's inventory (gameplay/agents/inventory.gd): counts of resources by id (the ammo types of
// items/ammo, later others). Starting ammo is added uncapped (starting_ammo_count 999, as the source).
// The ammo types (items/ammo_type.gd, resources/*_ammo.tres) are assets/data/ammo.csv.
#include <dangine/scene.h>

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

struct Inventory {
    std::map<std::string, int, std::less<>> resources;

    void add(std::string_view id, int amount);
    bool has(std::string_view id, int amount) const { return get(id) >= amount; }
    bool consume(std::string_view id, int amount); // false (nothing taken) when short
    int get(std::string_view id) const;
};

struct AmmoType {
    std::string id, name; // "bullets", "Bullets"
    int maxStack = 10;
    int pickupAmount = 30;
    int unitAmount = 0, unitCost = 0; // gun_catalog.tres's ammo_prices: the station's quick buy (0: none)
};
const std::vector<AmmoType>& ammoTypes();
const AmmoType* findAmmoType(std::string_view id);
void reloadAmmoTypes(const std::string& path);

// PlayerAgent.tscn's Inventory: starting_ammo bullets, grenades and discs, 999 each.
void giveStartingAmmo(Inventory& inv);

} // namespace squadfare
