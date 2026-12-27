#pragma once
// Mob archetypes (archetypes_mob/: zombie_grunt.tres, its MobStrategy, the melee weapon): one row
// of assets/data/mobs.csv each. The factory builds a mob from its archetype.
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

struct MobArchetype {
    std::string id;
    std::string brain = "melee_enemy"; // a registered brain type (ai/brain.h)
    std::string visual = "MaleSpear";  // a characters.json id
    int health = 100;
    float speedFactor = 0.3f;          // times the player's base speed (movement.csv)
    float mass = 1.0f;                 // agent_stat_config.gd: knockback / mass, gravity x mass
    // The melee brain (melee_enemy_brain.gd, mob_strategy.gd).
    float aggroRadius = 15.0f;
    float attackRange = 0.8f;          // attack_range_dynamic: against a moving target
    float forwardWeight = 0.8f, strafeWeight = 0.3f;
    float preferredRange = 1.5f;
    float strafeFlipInterval = 2.5f;
    float separationStrength = 0.5f, separationRadius = 1.2f; // the push from nearby mobs (perception.h)
    float aggression = 1.0f;           // mob_strategy.gd (unused there too)
    bool rushTarget = false;           // straight at the target, no strafe
    float attackCooldownOverride = -1.0f; // >= 0: replaces the weapon's cooldown
    // Its weapon (melee_attack.gd).
    float damage = 10.0f, attackCooldown = 3.0f;
    float knockback = 10.0f, knockbackUp = 0.2f;
    std::string loot = "basic_enemy";  // a loot table; "-" for none
};

inline constexpr const char* kMobTable = "assets/data/mobs.csv";

// Every row of kMobTable, loaded on first use (a missing table: none, with a warning).
const std::vector<MobArchetype>& mobArchetypes();
const MobArchetype* findMobArchetype(std::string_view id);
// Reads the table again (sf_reload_data): mobs spawned from now on use it.
void reloadMobArchetypes(const std::string& path);

} // namespace squadfare
