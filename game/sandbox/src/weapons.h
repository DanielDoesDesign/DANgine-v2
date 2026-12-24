#pragma once
// Weapons are data (rows of assets/data/weapons.csv, read through weaponDefs()); the player's Armory component lists the ones
// carried. Melee swings test a cone in front of the eye; the bow fires Projectile entities.
#include "game_context.h"

#include <span>
#include <string>
#include <string_view>

// Each weapon but fists has a Blockbench model, models/bb/<model>.obj: the pickup in the world
// and the held view-model. Defaults here are what a missing column or empty cell gives.
struct WeaponDef {
    std::string id;
    std::string name;
    std::string model; // Blockbench model name ("" = none: fists)
    float damage = 10.0f;
    float reach = 1.8f;     // melee: metres from the eye
    float arc = 0.7f;       // melee: cosine of the half-angle of the hit cone
    int targets = 1;        // melee: how many enemies one swing can hit (cleave)
    float cooldown = 0.5f;  // seconds between attacks
    float knockback = 4.0f; // horizontal push on hit
    float arrowSpeed = 0.0f; // > 0: ranged, fires an arrow, costs one Inventory::arrows
    int price = 0;           // gems at the merchant
    std::string attack;      // clip in assets/anims/weapon_attacks.bbmodel played on the held weapon ("" = generic swing)
    std::string attack2;     // the second attack's clip (right mouse; "" = the first attack again)
    float attack2Damage = 1.35f;   // second attack: damage multiplier
    float attack2Cooldown = 1.4f;  // second attack: cooldown multiplier
};

// The attack library every held weapon's clips come from (bone "grip", events "hit" / "release").
inline constexpr const char* kWeaponAttackLibrary = "assets/anims/weapon_attacks.bbmodel";
// The clip of attack `which` (0, 1) of `w`, or nullptr (generic swing).
const dangine::Clip* weaponAttackClip(GameContext& ctx, const WeaponDef& w, int which);
// Playback speed of a clip for one attack: fast enough to end within the attack's cooldown.
float weaponClipSpeed(const dangine::Clip& clip, float cooldown);
// True when the Armory holds kSlots weapons besides fists.
bool armoryFull(GameContext& ctx);

// The weapons table, rebuilt when the data changes (so do not keep pointers across frames).
std::span<const WeaponDef> weaponDefs(); // [0] is bare fists
const WeaponDef* findWeapon(std::string_view id);
const WeaponDef& equippedWeapon(const GameContext& ctx);

// Attack with the equipped weapon (respects its cooldown): `which` 0 = primary, 1 = secondary.
// With an attack clip the blow lands at the clip's "hit" event (arrows leave at "release"), applied
// by armorySystem; `immediate` resolves it now instead (tools). Returns the first entity hit now, or kNoEntity.
dangine::Entity playerAttack(GameContext& ctx, int which = 0, bool immediate = false);
// Equip by slot (0-based, in the order carried) or step through the carried weapons.
bool selectWeapon(GameContext& ctx, int slot);
void cycleWeapon(GameContext& ctx, int step);
// Adds a weapon to the Armory (and equips it). When all slots are full it takes the place of the
// weapon in hand (or slot 1 with fists in hand), which drops at the player's feet. False if already
// carried or unknown.
bool giveWeapon(GameContext& ctx, std::string_view id, bool ignoreSlots = false); // ignoreSlots: the giveall cheat

// Damage + knockback + hurt flash on one entity; `from` is where the blow came from.
void hurtEntity(GameContext& ctx, dangine::Entity target, float damage, const glm::vec3& from, float knockback);

// Arrows fly, fall a little, stick in walls and ground, and hurt what they hit.
void projectileSystem(GameContext& ctx, float dt);

// Ticks the Armory cooldown and swing animation.
void armorySystem(GameContext& ctx, float dt);

// The held weapon, drawn in front of the camera (bobs while walking, swings when attacking).
void drawViewModel(GameContext& ctx, dangine::Renderer& r, double time);
