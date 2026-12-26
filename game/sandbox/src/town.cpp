#include "town.h"

#include <dangine/conversation.h>
#include <dangine/dialogue.h>
#include "doors.h"
#include "dungeon_gates.h"

#include "hud.h"
#include "loot.h"
#include <dangine/player.h>
#include <dangine/quests.h>
#include "weapons.h"

#include <algorithm>
#include <cctype>
#include <format>

namespace {

using dangine::EntityId;

constexpr float kPotionHeal = 40.0f;

float horizontalDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

int offerPrice(const Shop::Offer& o) {
    if (o.item.starts_with("weapon:")) {
        if (const WeaponDef* w = findWeapon(std::string_view(o.item).substr(7))) return w->price;
    }
    return o.price;
}

bool owns(GameContext& ctx, std::string_view item) {
    const Armory* a = ctx.scene.registry.get<Armory>(ctx.scene.playerEntity);
    return item.starts_with("weapon:") && a &&
           std::find(a->owned.begin(), a->owned.end(), item.substr(7)) != a->owned.end();
}

} // namespace

bool giveItem(GameContext& ctx, std::string_view item, int count) {
    Inventory* inv = ctx.scene.registry.get<Inventory>(ctx.scene.playerEntity);
    if (!inv) return false;
    if (item == "gem") inv->gems += count;
    else if (item == "arrows") inv->arrows += count;
    else if (item == "potion") inv->potions += count;
    else if (item == "shells") inv->shells += count;
    else if (item == "spikes") inv->spikes += count;
    else if (item == "rockets") inv->rockets += count;
    else if (item.starts_with("weapon:")) return giveWeapon(ctx, item.substr(7));
    else return false;
    return true;
}

std::string itemLabel(std::string_view item, int count) {
    if (item == "gem") return count == 1 ? "a gem" : std::format("{} gems", count);
    if (item == "arrows") return std::format("arrows x{}", count);
    if (item == "potion") return count == 1 ? "a healing potion" : std::format("healing potions x{}", count);
    if (item == "shells") return std::format("shells x{}", count);
    if (item == "spikes") return std::format("spikes x{}", count);
    if (item == "rockets") return count == 1 ? "a rocket" : std::format("rockets x{}", count);
    if (item.starts_with("weapon:")) {
        if (const WeaponDef* w = findWeapon(item.substr(7))) return std::format("a {}", w->name);
    }
    return std::string(item);
}

EntityId interactFocus(GameContext& ctx) {
    const glm::vec3 eye = ctx.scene.player->camera().position;
    const glm::vec3 fwd = ctx.scene.player->camera().forward();
    const glm::vec2 fwd2 = glm::normalize(glm::vec2(fwd.x, fwd.z));
    EntityId best = dangine::kNoEntity;
    // Small targets first: the one the view ray passes closest to (relative to distance).
    float bestAim = 1e9f;
    ctx.scene.registry.each<dangine::Interactable, dangine::Transform>([&](EntityId e, dangine::Interactable& it, dangine::Transform& t) {
        if (it.aim <= 0.0f) return;
        const glm::vec3 to = t.position - eye;
        const float along = glm::dot(to, fwd);
        if (along < 0.2f || along > it.radius) return;
        const float off = glm::length(to - fwd * along);
        if (off > it.aim || off / along >= bestAim) return;
        best = e;
        bestAim = off / along;
    });
    if (best != dangine::kNoEntity) return best;
    float bestDist = 1e9f;
    ctx.scene.registry.each<dangine::Interactable, dangine::Transform>([&](EntityId e, dangine::Interactable& it, dangine::Transform& t) {
        if (it.aim > 0.0f) return;
        const float d = horizontalDistance(eye, t.position);
        if (d > it.radius || d >= bestDist) return;
        const glm::vec2 to = glm::vec2(t.position.x - eye.x, t.position.z - eye.z);
        if (d > 0.5f && glm::dot(to / d, fwd2) < 0.35f) return; // roughly in front
        best = e;
        bestDist = d;
    });
    return best;
}

std::string interact(GameContext& ctx) {
    if (dangine::conversationActive(ctx.scene)) return dangine::conversationUse(ctx.scene); // E: next line, or the highlighted answer
    if (ctx.openShop != dangine::kNoEntity) {
        ctx.openShop = dangine::kNoEntity;
        ctx.hud->message("\"Safe roads, traveller.\"");
        return "closed shop";
    }
    const EntityId focus = interactFocus(ctx);
    const dangine::Interactable* it = focus ? ctx.scene.registry.get<dangine::Interactable>(focus) : nullptr;
    if (!it) return dangine::advanceSpeech(ctx.scene, ctx.scene.playerEntity) ? "next line" : "nothing to use";
    if (it->action == "heal") {
        Health* h = ctx.scene.registry.get<Health>(ctx.scene.playerEntity);
        if (h && h->hp < h->max) {
            h->hp = h->max;
            ctx.hud->message("The cold well water mends your wounds.");
            return "healed";
        }
        ctx.hud->message("You drink. The water tastes of iron.");
        return "already healthy";
    }
    if (it->action == "talk" && dangine::advanceSpeech(ctx.scene, focus)) return "next line"; // E moves a conversation on
    if (it->action == "talk" && ctx.scene.quests) return dangine::talkTo(ctx.scene, *ctx.scene.quests, focus);
    if (it->action == "take") {
        const Pickup* p = ctx.scene.registry.get<Pickup>(focus);
        if (p && p->item.starts_with("weapon:") && giveWeapon(ctx, p->item.substr(7))) {
            ctx.scene.registry.destroy(focus);
            return "took " + p->item.substr(7);
        }
        ctx.hud->message("You already carry one.");
        return "already carried";
    }
    if (it->action == "open_chest") return openChest(ctx, focus);
    if (it->action == "door") return useDoor(ctx, focus);
    if (it->action == "gate_set" || it->action == "gate_enter") return useGate(ctx, focus);
    if (it->action == "shop" && ctx.scene.registry.get<Shop>(focus)) {
        ctx.openShop = focus;
        ctx.hud->message(ctx.scene.registry.get<Shop>(focus)->greeting);
        return "opened shop";
    }
    return "nothing happens";
}

bool buy(GameContext& ctx, int index) {
    const Shop* shop = ctx.openShop ? ctx.scene.registry.get<Shop>(ctx.openShop) : nullptr;
    Inventory* inv = ctx.scene.registry.get<Inventory>(ctx.scene.playerEntity);
    if (!shop || !inv || index < 0 || index >= static_cast<int>(shop->offers.size())) return false;
    const Shop::Offer& o = shop->offers[static_cast<std::size_t>(index)];
    const int price = offerPrice(o);
    if (owns(ctx, o.item)) {
        ctx.hud->message("\"You already carry one of those.\"");
        return false;
    }
    if (inv->gems < price) {
        ctx.hud->message(std::format("\"That's {} gems. Come back richer.\"", price));
        return false;
    }
    const int gemsBefore = inv->gems;
    ctx.hud->message(std::format("You buy {} for {} gem{}.", itemLabel(o.item, o.count), price, price == 1 ? "" : "s"));
    if (!giveItem(ctx, o.item, o.count)) return false;
    inv->gems = gemsBefore - price;
    return true;
}

bool drinkPotion(GameContext& ctx) {
    Inventory* inv = ctx.scene.registry.get<Inventory>(ctx.scene.playerEntity);
    Health* h = ctx.scene.registry.get<Health>(ctx.scene.playerEntity);
    if (!inv || !h) return false;
    if (inv->potions <= 0) {
        ctx.hud->message("You have no potions.");
        return false;
    }
    if (h->hp >= h->max) {
        ctx.hud->message("You are already hale.");
        return false;
    }
    --inv->potions;
    h->hp = std::min(h->max, h->hp + kPotionHeal);
    ctx.hud->message(std::format("You drink a potion. (HP {:.0f})", h->hp));
    return true;
}

void townSystem(GameContext& ctx) {
    // Walk away from the counter and the merchant stops talking.
    if (ctx.openShop) {
        const dangine::Transform* st = ctx.scene.registry.get<dangine::Transform>(ctx.openShop);
        const dangine::Interactable* it = ctx.scene.registry.get<dangine::Interactable>(ctx.openShop);
        if (!st || !it || horizontalDistance(ctx.scene.player->camera().position, st->position) > it->radius + 1.0f) {
            ctx.openShop = dangine::kNoEntity;
        }
    }
    std::vector<std::string> panel;
    if (const Shop* shop = ctx.openShop ? ctx.scene.registry.get<Shop>(ctx.openShop) : nullptr) {
        const Inventory* inv = ctx.scene.registry.get<Inventory>(ctx.scene.playerEntity);
        panel.push_back("- MERCHANT -");
        for (std::size_t i = 0; i < shop->offers.size(); ++i) {
            const Shop::Offer& o = shop->offers[i];
            std::string label = itemLabel(o.item, o.count);
            if (label.starts_with("a ")) label = label.substr(2);
            label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(label[0])));
            const std::string price = owns(ctx, o.item) ? "owned" : std::format("{} gem{}", offerPrice(o), offerPrice(o) == 1 ? "" : "s");
            panel.push_back(std::format("{}  {}\t{}", i + 1, label, price)); // tab: price right-aligned
        }
        panel.push_back(std::format("you have {} gem{}    E: leave", inv ? inv->gems : 0, inv && inv->gems == 1 ? "" : "s"));
        ctx.hud->setPrompt("");
    } else {
        const EntityId focus = interactFocus(ctx);
        const dangine::Interactable* it = focus ? ctx.scene.registry.get<dangine::Interactable>(focus) : nullptr;
        ctx.hud->setPrompt(it && !dangine::conversationActive(ctx.scene) ? "E: " + it->prompt : "");
    }
    ctx.hud->setPanel(std::move(panel));
}
