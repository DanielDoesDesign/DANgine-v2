#pragma once
// Armour classes (gameplay/agents/archetypes/inventory_light / medium / heavy.tres, ArmorInventory):
// the weapon slots a class has, the mass and jetpack burn rate it gives, what the suit costs.
// assets/data/armor.csv. The inventory station sells them (ui/screens/station_screen.h).
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

struct ArmorClass {
    std::string id;                 // "Light", "Medium", "Heavy"
    std::vector<std::string> slots; // the WeaponSlots' labels: Primary, Secondary, Extra 1, Extra 2
    float mass = 1.0f;
    float jetpackBurnRate = 1.0f;   // the jetpack's fuel drain on purchase
    int suitCost = 0;               // coins
};

const std::vector<ArmorClass>& armorClasses();
const ArmorClass* findArmorClass(std::string_view id);

} // namespace squadfare
