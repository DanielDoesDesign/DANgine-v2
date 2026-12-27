#include "ui/hud/hud.h"

#include "agents/movement/jetpack.h"
#include "agents/respawn/respawn.h"
#include "agents/stats/stamina.h"
#include "buildings/economy.h"
#include "common/team.h"
#include "items/inventory.h"
#include "ui/screens/widgets.h"

#include <dangine/combat/damage.h>
#include <dangine/draw.h>

#include <algorithm>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kSourceHeight = 576.0f; // the source's HUD viewport (1024 x 576, svc_scaler: scaled by the window height / 576)
constexpr float kCharW = 6.0f, kLineH = 12.0f;
const glm::vec4 kPanel(0.1f, 0.1f, 0.1f, 0.6f), kText(0.95f, 0.95f, 0.95f, 1.0f), kBarBack(0.1f, 0.1f, 0.1f, 0.8f);
// hudUI.gd's slot styles.
const glm::vec4 kActive(0.3f, 0.6f, 0.3f, 0.9f), kInactive(0.15f, 0.15f, 0.15f, 0.6f), kHover(0.25f, 0.25f, 0.25f, 0.8f);

bool inside(glm::vec2 p, float x, float y, float w, float h) { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }

// One row of the status panel: "HP [bar] 100/100".
void bar(Renderer& r, float x, float y, float w, const char* label, float value, float max, const glm::vec4& colour) {
    draw::screenText(r, x, y, label, kText);
    const std::string v = std::format("{}/{}", static_cast<int>(value), static_cast<int>(max));
    const float bx = x + 3.0f * kCharW, bw = w - 3.0f * kCharW - static_cast<float>(v.size() + 1) * kCharW;
    draw::screenRect(r, bx, y + 1.0f, bw, kLineH - 4.0f, kBarBack);
    if (max > 0.0f) draw::screenRect(r, bx, y + 1.0f, bw * std::clamp(value / max, 0.0f, 1.0f), kLineH - 4.0f, colour);
    draw::screenText(r, bx + bw + kCharW, y, v, kText);
}

// _get_ammo_text: "current / max", "∞" (no ammo type; ASCII here: "inf"), "-- / --" for no gun.
std::string ammoText(const GunSpec* gun, const Inventory* inv) {
    if (!gun) return "-- / --";
    const AmmoType* ammo = gun->ammo.empty() ? nullptr : findAmmoType(gun->ammo);
    if (!ammo) return "inf";
    if (!inv) return std::format("? / {}", ammo->maxStack);
    return std::format("{} / {}", inv->get(ammo->id), ammo->maxStack);
}
} // namespace

void Hud::draw(Renderer& r, glm::vec2 canvas, Scene& scene, GunController& guns, const Match& match) {
    const float s = canvas.y / kSourceHeight;
    const EntityId player = scene.playerEntity;
    Registry& reg = scene.registry;
    const ScreenPointer p = screenPointer(r, canvas);

    // MetaResources: top left.
    draw::screenRect(r, 0.0f, 0.0f, std::max(144.0f * s, 20.0f * kCharW), 29.0f * s + 4.0f, kPanel);
    draw::screenText(r, 10.0f * s, 9.0f * s, std::format("CURRENCY: {}", teamGold(kPlayerTeam)), kText);

    pointerOver_ = false;
    if (isDead(scene, player)) return; // _on_player_died: the weapon HUD and status panel hide

    // PlayerStatusPanel: top centre, HP / SP / JET.
    {
        const float w = std::max(319.0f * s, 32.0f * kCharW), x = canvas.x * 0.5f - w * 0.5f, pad = 4.0f;
        const Jetpack* jet = reg.get<Jetpack>(player);
        const int rows = jet ? 3 : 2;
        draw::screenRect(r, x, 0.0f, w, pad * 2.0f + rows * (kLineH + 2.0f), kPanel);
        float y = pad;
        if (const cb::Health* h = reg.get<cb::Health>(player)) bar(r, x + pad, y, w - pad * 2.0f, "HP", static_cast<float>(h->value), static_cast<float>(h->max), {0.8f, 0.15f, 0.15f, 1.0f});
        y += kLineH + 2.0f;
        if (const Stamina* st = reg.get<Stamina>(player)) bar(r, x + pad, y, w - pad * 2.0f, "SP", st->current, st->max, {0.2f, 0.75f, 0.2f, 1.0f});
        y += kLineH + 2.0f;
        if (jet) bar(r, x + pad, y, w - pad * 2.0f, "JET", jet->fuel, jet->fuelMax, {0.2f, 0.4f, 0.9f, 1.0f});
    }

    // WeaponHUD: right edge, centred; slots 1..3.
    {
        const Inventory* inv = reg.get<Inventory>(player);
        std::size_t longest = 8;
        for (int slot = 1; slot <= 3; ++slot)
            if (const GunSpec* g = guns.inSlot(slot)) longest = std::max(longest, g->name.size());
        const float w = std::max(111.0f * s, static_cast<float>(longest) * kCharW + 12.0f);
        const float slotH = kLineH * 2.0f + 6.0f, pad = 4.0f, h = pad * 2.0f + slotH * 3.0f + 4.0f;
        const float x = canvas.x - w, y0 = canvas.y * 0.5f - h * 0.5f;
        draw::screenRect(r, x, y0, w, h, kPanel);
        pointerOver_ = inside(p.pos, x, y0, w, h);
        for (int slot = 1; slot <= 3; ++slot) {
            const GunSpec* gun = guns.inSlot(slot);
            const float sy = y0 + pad + static_cast<float>(slot - 1) * (slotH + 2.0f);
            const bool active = guns.activeSlot() == slot, hover = inside(p.pos, x + pad, sy, w - pad * 2.0f, slotH);
            draw::screenRect(r, x + pad, sy, w - pad * 2.0f, slotH, active ? kActive : hover ? kHover : kInactive);
            screenTextCentred(r, x + w * 0.5f, sy + 3.0f, gun ? gun->name : "Empty", kText);
            screenTextCentred(r, x + w * 0.5f, sy + 3.0f + kLineH, ammoText(gun, inv), kText);
            if (hover && p.clicked) guns.select(slot); // _on_slot_button_pressed: equip_slot
        }
    }

    // Match: bottom right, in a match.
    if (match.state() != MatchState::Free) {
        const float w = std::max(160.0f * s, 20.0f * kCharW), h = 92.0f * s;
        const int t = static_cast<int>(match.time());
        draw::screenRect(r, canvas.x - w, canvas.y - h, w, h, kPanel);
        draw::screenText(r, canvas.x - w + 8.0f * s, canvas.y - h + 6.0f * s, std::format("MATCH TIMER: {:02}:{:02}", t / 60, t % 60), kText);
    }
}

} // namespace squadfare
