#pragma once
// The inventory station's loadout screen (Screens/InventoryStation: Station_UI.gd, gun_slot.gd,
// gun_picker.gd), opened by interacting with an Inventory Station. The game keeps running behind
// it (nothing listens to ui_popup_opened); clicks on the panel are the panel's.
//
// - Three loadouts (Loadout 1..3, each starting as the Light template); switching keeps the edit.
// - The armour class (Light / Medium / Heavy, armor.csv): its weapon slots, its suit cost ("FREE"
//   or "50c"); a class the player cannot afford is greyed unless it is the current one. Changing it
//   empties the slots.
// - Per slot: the gun (the picker: < name >, its cost, ammo and classes, CONFIRM / CANCEL; the guns
//   the class allows), its ammo ("x60" = stacks x base_ammo, - and +) and "+Ammo 5c" (buys one
//   unit of the ammo now).
// - Total = suit + guns + stacks x unit cost; PURCHASE & EQUIP (greyed when short) spends the
//   coins, replaces the player's guns with the loadout (slots 1..n), grants the ammo, sets the
//   mass and the jetpack's drain, and closes; EXIT or Escape closes.
// The source's 3D gun preview and the loadout name's text field are not ported (the name shows).
#include "ui/screens/widgets.h"

#include <dangine/scene.h>

#include <array>
#include <string>
#include <vector>

namespace squadfare {

class GunController;

class StationScreen {
public:
    void open(); // interacting with a station
    bool isOpen() const { return open_; }
    // While open, on the screen layer. Purchases go to the player (its Inventory and `guns`).
    void draw(const dangine::Canvas2D& r, glm::vec2 canvas, dangine::Scene& scene, GunController& guns);
    // Escape: the picker closes first, then the screen. False when not open.
    bool escape();
    bool pointerOver() const { return pointerOver_; }

private:
    struct Slot {
        std::string gun; // a guns.csv id; empty: [Select Gun]
        int stacks = 1;
    };
    struct Loadout {
        std::string name, armor = "Light";
        std::vector<Slot> slots;
    };
    void init();
    void setArmor(Loadout& l, const std::string& armor); // the template's slots, empty
    int totalCost(const GunController& guns) const;
    void purchase(dangine::Scene& scene, GunController& guns);

    bool open_ = false, ready_ = false, pointerOver_ = false;
    std::array<Loadout, 3> loadouts_;
    int selected_ = 0;
    Loadout pending_;
    // The gun picker.
    int pickerSlot_ = -1, pickerIndex_ = 0;
    std::vector<std::string> pickerGuns_;
};

} // namespace squadfare
