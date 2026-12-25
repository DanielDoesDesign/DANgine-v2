#pragma once
// Sandbox components (the engine's core ones are in dangine/components.h): plain data, no behaviour. An entity is whatever set of these it has;
// prefabs.cpp assembles them, systems.cpp gives them behaviour. Add a feature by adding a
// component and a system, not by subclassing.
#include <dangine/components.h>
#include <dangine/dangine.h>

#include <optional>
#include <string>
#include <vector>

// Collected by walking over it. `item`: "gem", "arrows", "potion" or "weapon:<id>".
struct Pickup {
    std::string item;
    float radius = 0.7f;
    int count = 1;
};

struct Inventory {
    int gems = 0;
    int arrows = 0;
    int potions = 0;
    int shells = 0, spikes = 0, rockets = 0; // gun ammo (weapons.csv "ammo")
};

// Weapons carried (ids from weaponDefs(); "fists" always first) and the attack rhythm.
// Weapons carried: fists plus up to kSlots others; a new one when full swaps out the one in hand,
// which drops at the player's feet.
struct Armory {
    static constexpr int kSlots = 3;
    std::vector<std::string> owned{"fists"};
    int equipped = 0;
    float cooldown = 0.0f; // until the next attack
    float swing = 1e9f;    // seconds since the last attack (drives the view-model animation)
    int attack = 0;        // which of the weapon's attacks is swinging (0 primary, 1 secondary)
    float hitAt = -1.0f;   // seconds into the swing when the blow lands / the shot leaves (-1: none pending)
    bool charging = false; // a charging weapon's button held: winding up
    int chargeWhich = 0;   // which attack is being charged
    float charge = 0.0f;   // seconds held so far
    float power = 0.0f;     // the charge let go this frame, 0..1 (damage up to WeaponDef::chargeDamage times)
    float blowPower = 0.0f; // the swinging blow's charge, kept until its clip's "hit" moment
};

// Flies under (light) gravity; hurts the first damageable thing it touches, or sticks in the world.
struct Projectile {
    glm::vec3 velocity{0.0f};
    float damage = 10.0f;
    float knockback = 3.0f;
    float life = 4.0f; // seconds left (then removed)
    bool stuck = false;
    dangine::Entity owner = dangine::kNoEntity;
    float gravity = 0.3f;  // times g (arrows arc gently; spikes and rockets fly straight)
    float splash = 0.0f;   // > 0: bursts (hurting everything within this radius) instead of a plain hit
    bool bounce = false;   // grenades: off walls and floors, bursting when the fuse (life) runs out
    bool flash = false;    // an explosion's or a pellet's flash: only fades (life), never moves or hits
};

// Something the player can use with E when near and facing it.
// Shown in the gallery: its label appears when you look at it.
struct Exhibit {
    std::string label;
};

// A dungeon entrance (dungeon_gates.h) and the run it will start.
struct DungeonGate {
    std::string level, title;
    int danger = 1, size = 1, monsters = 1; // size/monsters: 0 small/few, 1 normal, 2 large/many
    bool fresh = false;                     // a new layout every time (random seed)
    bool generated = false;                 // the level has "generate": size, monsters and layout apply
    int baseDanger = 1, width = 36, height = 28, rooms = 8, count = 6; // from the level file
};

// A button on a gate's wall panel: which setting it changes; pressed in for a moment.
struct GateControl {
    dangine::Entity gate = 0;
    int setting = 0; // 0 danger, 1 size, 2 monsters, 3 layout
    float pressed = 0.0f;
    glm::vec3 rest{0.0f};
};

// The lamp on a gate's panel: its colour tells the danger.
struct GateLamp {
    dangine::Entity gate = 0;
};

// What a merchant sells. `item` uses Pickup's names; weapons carry their price in weaponDefs().
struct Shop {
    struct Offer {
        std::string item;
        int count = 1;
        int price = 1; // gems
    };
    std::string greeting;
    std::vector<Offer> offers;
};

struct Health {
    float hp = 100.0f;
    float max = 100.0f;
    float hurtFlash = 0.0f; // seconds of red tint left
};

// Simple monster mind: wander, chase what it can see, stop to attack.
struct Brain {
    enum class State { Wander, Chase, Attack };
    State state = State::Wander;
    float sightRange = 9.0f;
    float attackRange = 1.1f;
    glm::vec3 home{0.0f}; // where it spawned: it wanders near here
    float leash = 14.0f;  // chases end this far (x1.6) from home: monsters keep to their region
    float thinkTimer = 0.0f;
    std::vector<glm::vec3> path;
    std::size_t waypoint = 0;
    std::uint32_t rng = 1;
};

struct Attacker {
    float damage = 10.0f;
    float range = 1.2f;
    float cooldown = 1.0f;
    float timer = 0.0f;
};

// Squash and stretch from vertical speed (slimes).
struct Squash {
    float amount = 0.06f;
};

// Dropped when the entity dies.
struct Loot {
    std::string prefab;
    int count = 1;
};

// The player's progression (see progression.h).
struct Experience {
    int level = 1;
    int xp = 0;
};

// XP the player earns for killing this (scaled by its Level when placed).
struct Bounty {
    int xp = 10;
};

// Monster level (1..5): set from the danger where it spawns; stats are scaled once.
struct Level {
    int value = 1;
};

// An exit door's shut leaf, its own model entity ("door": false removes it, dungeons.h).
struct DoorLeaf {
    dangine::Entity leaf = dangine::kNoEntity;
};

// A person to talk to (E): quests in assets/quests.json name their giver by `id`.
struct Npc {
    std::string id;
    std::string name; // shown before their lines
};

// A Portal that stays shut until the world flag is set (dungeons open in order).
struct Sealed {
    std::string flag;
    std::string message; // said when the player tries the door
    float cooldown = 0.0f;
};

// A dungeon's master: when it dies the world flag is set (completing quests, opening doors).
struct Boss {
    std::string flag;
    std::string title; // "Grubmaw, the Crypt Slime"
};

// Marks the player's entity (mirrors the Player object: transform, health, inventory).
struct PlayerTag {};

const char* brainStateName(Brain::State s);

