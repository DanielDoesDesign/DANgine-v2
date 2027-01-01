#include "ui/panels/hud/hud_panel.h"

#include "agents/input/game_keys.h"
#include "agents/movement/jetpack.h"
#include "agents/respawn/respawn.h"
#include "agents/stats/stamina.h"
#include "buildings/building.h"
#include "buildings/economy.h"
#include "buildings/power.h"
#include "game_types/ctf.h"
#include "game_types/game_type.h"
#include "common/team.h"
#include "guns/gun_controller.h"
#include "items/inventory.h"
#include "match/match.h"

#include <dangine/combat/damage.h>
#include <dangine/input_commands.h>
#include <dangine/scene.h>

#include <RmlUi/Core/Element.h>

#include <algorithm>
#include <array>
#include <format>
#include <map>
#include <string>

namespace squadfare {

using namespace dangine;
using namespace dangine::ui;
namespace cb = dangine::combat;

namespace {

// _get_ammo_text: "current / max", "∞" without an ammo type ("inf": the pixel font has no ∞), "-- / --" for no gun.
std::string ammoText(const GunSpec* gun, const Inventory* inv) {
    if (!gun) return "-- / --";
    const AmmoType* ammo = gun->ammo.empty() ? nullptr : findAmmoType(gun->ammo);
    if (!ammo) return "inf";
    if (!inv) return std::format("? / {}", ammo->maxStack);
    return std::format("{} / {}", inv->get(ammo->id), ammo->maxStack);
}

std::string percent(float value, float max) { return std::format("{:.1f}%", max > 0.0f ? std::clamp(value / max, 0.0f, 1.0f) * 100.0f : 0.0f); }

class HudMediator final : public Mediator {
public:
    explicit HudMediator(const HudSource& source) : src_(&source) {}

    void onOpen() override { shown_.clear(); } // a (re)loaded document: write everything again

    void onEvent(const Event& e) override {
        // A slot or anything inside it ("slot2", "slot2_name", ...): _on_slot_button_pressed equips it,
        // as its slot key would: a press of sf_key_slot_N, into the local player's intent next tick.
        if (e.type != Event::Type::Clicked || e.id.size() < 5 || !e.id.starts_with("slot")) return;
        const int slot = e.id[4] - '0';
        if (slot < 1 || slot > 3) return;
        const Action a = gameActions().slot[static_cast<std::size_t>(slot - 1)];
        queueCommand({.action = a, .phase = InputCommand::Phase::Press});
        queueCommand({.action = a, .phase = InputCommand::Phase::Release});
    }

    void onFrame() override {
        if (!src_->scene || !src_->match) return;
        Scene& scene = *src_->scene;
        Registry& reg = scene.registry;
        const EntityId player = scene.playerEntity;
        const Match& match = *src_->match;
        const bool inMatch = match.state() != MatchState::Free;

        text("gems", std::to_string(teamGems(kPlayerTeam)));
        const Inventory* wallet = reg.get<Inventory>(player);
        text("coins", std::to_string(wallet ? wallet->get("coin") : 0));
        const PowerLevel power = teamPower(scene, kPlayerTeam); // used / produced, red when low
        text("power", std::format("{} / {}", power.used, power.produced));
        klass("power_row", "low", power.low());
        show("power_row", powerActive()); // free play: no power
        const bool ctf = inMatch && currentGameType() == GameTypeId::Ctf; // CTF: the captures, not the Commands
        show("commands", inMatch && !ctf);
        show("ctf", ctf);
        if (ctf) text("ctf_score", std::format("{} - {}  TO {}", ctfScore(kPlayerTeam), ctfScore(kEnemyTeam), ctfCapturesToWin()));
        if (inMatch) {
            for (const auto& [id, team] : {std::pair{"cmd_ours", kPlayerTeam}, std::pair{"cmd_theirs", kEnemyTeam}}) {
                const cb::Health* h = reg.get<cb::Health>(findBuilding(scene, "command", team));
                width(id, h ? percent(static_cast<float>(h->value), static_cast<float>(h->max)) : "0%");
            }
            text("timer", clockText(match.left())); // counting down, with split seconds (sf_match_length)
        }
        show("timer", inMatch);

        const bool alive = !isDead(scene, player); // _on_player_died: the weapon HUD and status panel hide
        show("status", alive);
        show("weapons", alive);
        if (!alive) return;

        if (const cb::Health* h = reg.get<cb::Health>(player)) meter("hp", static_cast<float>(h->value), static_cast<float>(h->max));
        if (const Stamina* st = reg.get<Stamina>(player)) meter("sp", st->current, st->max);
        const Jetpack* jet = reg.get<Jetpack>(player);
        show("jet_row", jet != nullptr);
        if (jet) meter("jet", jet->fuel, jet->fuelMax);

        const Inventory* inv = reg.get<Inventory>(player);
        const GunController* guns = reg.get<GunController>(player); // the possessed agent's
        for (int slot = 1; slot <= 3; ++slot) {
            const GunSpec* gun = guns ? guns->inSlot(slot) : nullptr;
            const std::string id = std::format("slot{}", slot);
            text(id + "_name", gun ? gun->name : "Empty");
            text(id + "_ammo", ammoText(gun, inv));
            klass(id, "active", guns && guns->slot == slot);
            klass(id, "empty", gun == nullptr);
        }
    }

private:
    // Each write only when it changed: a new text or style lays the document out again.
    bool changed(const std::string& key, const std::string& value) {
        auto [it, added] = shown_.try_emplace(key, value);
        if (added) return true;
        if (it->second == value) return false;
        it->second = value;
        return true;
    }
    void text(const std::string& id, const std::string& value) {
        if (changed(id, value)) setText(id, value);
    }
    void show(const std::string& id, bool on) {
        if (Rml::Element* e = element(id); e && changed(id + ":shown", on ? "1" : "0")) {
            if (on) e->RemoveProperty("display");
            else e->SetProperty("display", "none");
        }
    }
    void width(const std::string& id, const std::string& w) {
        if (Rml::Element* e = element(id); e && changed(id + ":w", w)) e->SetProperty("width", w);
    }
    void klass(const std::string& id, const std::string& name, bool on) {
        if (Rml::Element* e = element(id); e && changed(id + ":" + name, on ? "1" : "0")) e->SetClass(name, on);
    }
    void meter(const std::string& id, float value, float max) {
        width(id + "_fill", percent(value, max));
        text(id, std::to_string(static_cast<int>(value)));
    }

    const HudSource* src_;
    std::map<std::string, std::string> shown_;
};

} // namespace

std::unique_ptr<Mediator> hudMediator(const HudSource& source) { return std::make_unique<HudMediator>(source); }

} // namespace squadfare
