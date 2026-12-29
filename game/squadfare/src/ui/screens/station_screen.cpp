#include "ui/screens/station_screen.h"

#include "agents/movement/jetpack.h"
#include "guns/gun_controller.h"
#include "items/armor.h"
#include "items/inventory.h"

#include <dangine/console.h>
#include <dangine/draw.h>
#include <dangine/input.h>
#include <dangine/log.h>

#include <algorithm>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kSourceHeight = 576.0f, kCharW = 6.0f, kLineH = 12.0f;
const glm::vec4 kPanel(0.08f, 0.09f, 0.12f, 0.95f), kEdge(0.55f, 0.6f, 0.7f, 1.0f), kText(0.95f, 0.95f, 0.95f, 1.0f);
const glm::vec4 kLabel(0.7f, 0.75f, 0.85f, 1.0f), kTitle(1.0f, 0.86f, 0.35f, 1.0f), kGrey(0.5f, 0.5f, 0.5f, 1.0f);

bool inside(glm::vec2 p, float x, float y, float w, float h) { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
float textW(std::string_view s) { return static_cast<float>(s.size()) * kCharW; }

// A button that can be greyed (disabled: no click).
bool button(const Canvas2D& r, const ScreenPointer& p, float x, float y, float w, float h, std::string_view label, bool enabled = true, bool lit = false) {
    if (enabled) return screenButton(r, p, x, y, w, h, label, lit);
    draw::screenRect(r, x, y, w, h, {0.12f, 0.12f, 0.12f, 0.8f});
    draw::screenFrame(r, x, y, w, h, {0.3f, 0.3f, 0.3f, 1.0f});
    screenTextCentred(r, x + w * 0.5f, y + (h - kLineH) * 0.5f + 2.0f, label, kGrey);
    return false;
}

const GunSpec* gunById(const GunController& guns, const std::string& id) {
    for (const GunSpec& g : guns.guns())
        if (g.id == id) return &g;
    return nullptr;
}

Inventory* playerInventory(Scene& scene) {
    return scene.playerEntity != kNoEntity ? scene.registry.get<Inventory>(scene.playerEntity) : nullptr;
}
} // namespace

void StationScreen::init() {
    for (int i = 0; i < 3; ++i) { // _init_loadouts: three Light loadouts
        loadouts_[static_cast<std::size_t>(i)].name = std::format("Loadout {}", i + 1);
        setArmor(loadouts_[static_cast<std::size_t>(i)], "Light");
    }
    ready_ = true;
}

void StationScreen::open() {
    if (!ready_) init();
    open_ = true;
    pickerSlot_ = -1;
    pending_ = loadouts_[static_cast<std::size_t>(selected_)]; // _select_loadout
}

bool StationScreen::escape() {
    if (!open_) return false;
    if (pickerSlot_ >= 0) pickerSlot_ = -1; // gun_picker._on_cancel
    else open_ = false;                      // ui_cancel: queue_free
    return true;
}

void StationScreen::setArmor(Loadout& l, const std::string& armor) {
    l.armor = armor;
    l.slots.clear();
    if (const ArmorClass* a = findArmorClass(armor)) l.slots.resize(a->slots.size()); // { "gun_id": "", "ammo_stacks": 1 }
}

int StationScreen::totalCost(const GunController& guns) const {
    const ArmorClass* a = findArmorClass(pending_.armor);
    int total = a ? a->suitCost : 0;
    for (const Slot& s : pending_.slots) {
        const GunSpec* g = s.gun.empty() ? nullptr : gunById(guns, s.gun);
        if (!g) continue;
        total += g->cost;
        if (const AmmoType* ammo = g->ammo.empty() ? nullptr : findAmmoType(g->ammo); ammo && ammo->unitCost > 0) total += s.stacks * ammo->unitCost;
    }
    return total;
}

void StationScreen::purchase(Scene& scene, GunController& guns) {
    Inventory* inv = playerInventory(scene);
    const int total = totalCost(guns);
    if (!inv || !inv->consume("coin", total)) {
        log::warn("StationUI: not enough coins");
        return;
    }
    std::vector<std::string> ids;
    for (const Slot& s : pending_.slots) {
        ids.push_back(s.gun);
        const GunSpec* g = s.gun.empty() ? nullptr : gunById(guns, s.gun);
        if (g && !g->ammo.empty() && g->baseAmmo > 0) inv->add(g->ammo, g->baseAmmo * s.stacks); // grant ammo
    }
    guns.setLoadout(ids);
    if (const ArmorClass* a = findArmorClass(pending_.armor)) { // the armour's stats
        console().exec(std::format("sf_mass {}", a->mass));
        if (Jetpack* jet = scene.registry.get<Jetpack>(scene.playerEntity)) jet->drain = a->jetpackBurnRate;
    }
    loadouts_[static_cast<std::size_t>(selected_)] = pending_;
    log::info("StationUI: purchased loadout {} ({})", pending_.name, pending_.armor);
    open_ = false;
}

void StationScreen::draw(const Canvas2D& r, glm::vec2 canvas, Scene& scene, GunController& guns) {
    pointerOver_ = false;
    if (!open_) return;
    const float s = canvas.y / kSourceHeight;
    // The panel: offsets (243, 118) to (-248, -129) of the screen.
    float x0 = 243.0f * s, y0 = 118.0f * s, x1 = canvas.x - 248.0f * s, y1 = canvas.y - 129.0f * s;
    const float minW = 340.0f, minH = 210.0f;
    if (x1 - x0 < minW) x0 = canvas.x * 0.5f - minW * 0.5f, x1 = x0 + minW;
    if (y1 - y0 < minH) y0 = canvas.y * 0.5f - minH * 0.5f, y1 = y0 + minH;
    const ScreenPointer pointer = screenPointer(r, canvas);
    const bool pickerWasOpen = pickerSlot_ >= 0; // the picker is over the panel: it takes the clicks
    const ScreenPointer p = pickerWasOpen ? ScreenPointer{} : pointer;
    pointerOver_ = inside(pointer.pos, x0, y0, x1 - x0, y1 - y0);
    draw::screenRect(r, x0, y0, x1 - x0, y1 - y0, kPanel);
    draw::screenFrame(r, x0, y0, x1 - x0, y1 - y0, kEdge);

    Inventory* inv = playerInventory(scene);
    const int coins = inv ? inv->get("coin") : 0;
    const float pad = 6.0f, rowH = kLineH + 4.0f, gap = 4.0f;
    float y = y0 + pad;
    float x = x0 + pad;

    // LOADOUTS and the three buttons, the name, the coins.
    draw::screenText(r, x, y + 3.0f, "LOADOUTS", kTitle);
    x += textW("LOADOUTS") + gap * 2.0f;
    for (int i = 0; i < 3; ++i) {
        const std::string& name = loadouts_[static_cast<std::size_t>(i)].name;
        const float w = textW(name) + 10.0f;
        if (button(r, p, x, y, w, rowH, name, true, i == selected_) && i != selected_) {
            loadouts_[static_cast<std::size_t>(selected_)] = pending_; // keep the edit
            selected_ = i;
            pending_ = loadouts_[static_cast<std::size_t>(i)];
            pickerSlot_ = -1;
        }
        x += w + gap;
    }
    const std::string coinText = std::format("Coins: {}", coins);
    draw::screenText(r, x1 - pad - textW(coinText), y + 3.0f, coinText, kText);
    y += rowH + gap;
    draw::screenText(r, x0 + pad, y + 3.0f, pending_.name, kLabel); // the name (a LineEdit in the source)
    y += rowH + gap;

    // ARMOR: Light / Medium / Heavy and its cost.
    x = x0 + pad;
    draw::screenText(r, x, y + 3.0f, "ARMOR: ", kText);
    x += textW("ARMOR: ");
    for (const ArmorClass& a : armorClasses()) {
        const bool current = a.id == pending_.armor, affordable = coins >= a.suitCost;
        const float w = textW(a.id) + 10.0f;
        if (button(r, p, x, y, w, rowH, a.id, affordable || current, current) && !current) setArmor(pending_, a.id);
        x += w + gap;
    }
    if (const ArmorClass* a = findArmorClass(pending_.armor))
        draw::screenText(r, x + gap, y + 3.0f, a->suitCost > 0 ? std::format("{}c", a->suitCost) : std::string("FREE"), kText);
    y += rowH + gap * 2.0f;

    // The gun slots.
    const ArmorClass* armor = findArmorClass(pending_.armor);
    for (std::size_t i = 0; i < pending_.slots.size(); ++i) {
        Slot& slot = pending_.slots[i];
        const GunSpec* g = slot.gun.empty() ? nullptr : gunById(guns, slot.gun);
        x = x0 + pad;
        const std::string label = (armor && i < armor->slots.size() ? armor->slots[i] : std::string("Slot")) + ":";
        draw::screenText(r, x, y + 3.0f, label, kLabel);
        x += textW("Secondary:") + gap;
        const float gunW = textW("Grenade Launcher") + 10.0f;
        if (button(r, p, x, y, gunW, rowH, g ? g->name : std::string("[Select Gun]"))) { // _open_gun_picker
            pickerGuns_.clear();
            for (const GunSpec& c : guns.guns())
                if (std::find(c.classes.begin(), c.classes.end(), pending_.armor) != c.classes.end()) pickerGuns_.push_back(c.id);
            if (!pickerGuns_.empty()) {
                pickerSlot_ = static_cast<int>(i);
                pickerIndex_ = 0;
                for (std::size_t k = 0; k < pickerGuns_.size(); ++k)
                    if (pickerGuns_[k] == slot.gun) pickerIndex_ = static_cast<int>(k);
            }
        }
        x += gunW + gap;
        const AmmoType* ammo = g && !g->ammo.empty() ? findAmmoType(g->ammo) : nullptr;
        if (g && ammo) {
            const std::string qty = std::format("x{}", slot.stacks * g->baseAmmo);
            draw::screenText(r, x, y + 3.0f, qty, kText);
            x += textW("x999") + gap;
            if (button(r, p, x, y, rowH, rowH, "-")) slot.stacks = std::max(0, slot.stacks - 1);
            x += rowH + 2.0f;
            if (button(r, p, x, y, rowH, rowH, "+")) ++slot.stacks;
            x += rowH + gap;
            if (ammo->unitCost > 0 && ammo->unitAmount > 0) {
                const std::string buy = std::format("+Ammo {}c", ammo->unitCost);
                if (button(r, p, x, y, textW(buy) + 10.0f, rowH, buy) && inv && inv->consume("coin", ammo->unitCost)) // _on_quick_ammo
                    inv->add(ammo->id, ammo->unitAmount);
            }
        } else if (g) {
            draw::screenText(r, x, y + 3.0f, "(no ammo)", kGrey);
        }
        y += rowH + gap;
    }

    // Total, PURCHASE & EQUIP, EXIT along the bottom.
    const float by = y1 - pad - rowH;
    const int total = totalCost(guns);
    draw::screenText(r, x0 + pad, by + 3.0f, std::format("Total: {}c", total), kText);
    const float exitW = textW("EXIT") + 16.0f, buyW = textW("PURCHASE & EQUIP") + 12.0f;
    if (button(r, p, x1 - pad - exitW, by, exitW, rowH, "EXIT")) open_ = false;
    if (button(r, p, x1 - pad - exitW - gap - buyW, by, buyW, rowH, "PURCHASE & EQUIP", coins >= total)) purchase(scene, guns);

    // The gun picker over the panel.
    if (pickerWasOpen && pickerSlot_ >= 0 && open_) {
        const ScreenPointer& p = pointer;
        Input& in = input();
        const int n = static_cast<int>(pickerGuns_.size());
        const float pw = std::min(300.0f, x1 - x0 - 20.0f), ph = 5.0f * rowH + 4.0f * gap + 2.0f * pad;
        const float px = (x0 + x1) * 0.5f - pw * 0.5f, py = (y0 + y1) * 0.5f - ph * 0.5f;
        draw::screenRect(r, px, py, pw, ph, {0.05f, 0.06f, 0.09f, 0.98f});
        draw::screenFrame(r, px, py, pw, ph, kTitle);
        const GunSpec* g = gunById(guns, pickerGuns_[static_cast<std::size_t>(pickerIndex_)]);
        float yy = py + pad;
        int step = screenSelector(r, p, px + pad, yy, pw - pad * 2.0f, rowH, g ? g->name : std::string("?"), true);
        if (in.pressed(Key::Left)) step = -1;
        if (in.pressed(Key::Right)) step = 1;
        if (step) pickerIndex_ = (pickerIndex_ + step + n) % n;
        g = gunById(guns, pickerGuns_[static_cast<std::size_t>(pickerIndex_)]);
        yy += rowH + gap;
        if (g) {
            const AmmoType* ammo = g->ammo.empty() ? nullptr : findAmmoType(g->ammo);
            std::string stats = std::format("Cost: {}c  |  ", g->cost) + (ammo ? std::format("Ammo: {} x{}", ammo->name, g->baseAmmo) : std::string("No ammo"));
            draw::screenText(r, px + pad, yy + 3.0f, stats, kText);
            yy += rowH;
            std::string classes = "Classes: ";
            for (std::size_t k = 0; k < g->classes.size(); ++k) classes += (k ? ", " : "") + g->classes[k];
            draw::screenText(r, px + pad, yy + 3.0f, classes, kText);
        }
        const float bw = 70.0f, cy = py + ph - pad - rowH;
        const bool confirm = button(r, p, px + pw * 0.5f - bw - gap, cy, bw, rowH, "CONFIRM") || in.pressed(Key::Return);
        const bool cancel = button(r, p, px + pw * 0.5f + gap, cy, bw, rowH, "CANCEL");
        if (confirm && g) pending_.slots[static_cast<std::size_t>(pickerSlot_)].gun = g->id, pickerSlot_ = -1;
        else if (cancel) pickerSlot_ = -1;
    }
}

} // namespace squadfare
