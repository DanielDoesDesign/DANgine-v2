#pragma once
// Weapons are data (one row in weaponDefs()); the player's Armory component lists the ones
// carried. Melee swings test a cone in front of the eye; the bow fires Projectile entities.
#include "game_context.h"

#include <span>
#include <string_view>

// Each weapon but fists has a Blockbench model, models/bb/<id>.obj: the pickup in the world
// and the held view-model.
struct WeaponDef {
    std::string_view id;
    std::string_view name;
    float damage = 10.0f;
    float reach = 1.8f;     // melee: metres from the eye
    float arc = 0.7f;       // melee: cosine of the half-angle of the hit cone
    int targets = 1;        // melee: how many enemies one swing can hit (cleave)
    float cooldown = 0.5f;  // seconds between attacks
    float knockback = 4.0f; // horizontal push on hit
    float arrowSpeed = 0.0f; // > 0: ranged, fires an arrow, costs one Inventory::arrows
    int price = 0;           // gems at the merchant
};

std::span<const WeaponDef> weaponDefs(); // [0] is bare fists
const WeaponDef* findWeapon(std::string_view id);
const WeaponDef& equippedWeapon(const GameContext& ctx);

// Attack with the equipped weapon (respects its cooldown). Returns the first entity hit, or kNoEntity.
dangine::Entity playerAttack(GameContext& ctx);
// Equip by slot (0-based, in the order carried) or step through the carried weapons.
bool selectWeapon(GameContext& ctx, int slot);
void cycleWeapon(GameContext& ctx, int step);
// Adds a weapon to the Armory (and equips it). False if already carried or unknown.
bool giveWeapon(GameContext& ctx, std::string_view id);

// Damage + knockback + hurt flash on one entity; `from` is where the blow came from.
void hurtEntity(GameContext& ctx, dangine::Entity target, float damage, const glm::vec3& from, float knockback);

// Arrows fly, fall a little, stick in walls and ground, and hurt what they hit.
void projectileSystem(GameContext& ctx, float dt);

// Ticks the Armory cooldown and swing animation.
void armorySystem(GameContext& ctx, float dt);

// The held weapon, drawn in front of the camera (bobs while walking, swings when attacking).
void drawViewModel(GameContext& ctx, dangine::Renderer& r, double time);
