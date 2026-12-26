#pragma once
// Items and town services. Items are named by string ("gem", "arrows", "potion", "weapon:<id>")
// so pickups, shops and loot all share one vocabulary. Interactables are used with E when the
// player is near and facing them: wells heal, merchants open their Shop (number keys buy).
#include "game_context.h"

#include <string>
#include <string_view>

// Adds `count` of `item` to the player. False if it cannot be taken (unknown, weapon already carried).
bool giveItem(GameContext& ctx, std::string_view item, int count);
// "Arrows x10", "Healing potion", "Sword", ...
std::string itemLabel(std::string_view item, int count);

// The Interactable the player would use now (nearest in front, within its radius), or kNoEntity.
dangine::EntityId interactFocus(GameContext& ctx);
// E: moves a conversation on (conversation.h), else closes an open shop, else uses the focus. Returns what happened (also logged on the HUD).
std::string interact(GameContext& ctx);
// Buys offer `index` (0-based) from the open shop.
bool buy(GameContext& ctx, int index);
// Q: drink a healing potion (+40 HP).
bool drinkPotion(GameContext& ctx);

// Closes the shop when the player walks away; feeds the HUD its prompt and shop panel.
void townSystem(GameContext& ctx);
