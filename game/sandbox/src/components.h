#pragma once
// Sandbox components: plain data, no behaviour. An entity is whatever set of these it has;
// prefabs.cpp assembles them, systems.cpp gives them behaviour. Add a feature by adding a
// component and a system, not by subclassing.
#include <dangine/dangine.h>

#include <optional>
#include <string>
#include <vector>

struct ModelAsset;

// What it is (prefab name), for tools, logs and messages.
struct Name {
    std::string kind;
};

// Spawned from the level file's "entities" list, at this index (the level editor edits it).
struct LevelRef {
    int index = -1;
};

struct Transform {
    glm::vec3 position{0.0f}; // feet / base
    float yawDeg = 0.0f;
    glm::vec3 scale{1.0f};
    // Tilt after the yaw (the editor's full gizmo; level params "pitch" / "roll"): about the local
    // x axis, then the local z. Drawn models and rigs follow; colliders stay upright.
    float pitchDeg = 0.0f, rollDeg = 0.0f;
};

// Billboard sprite, optionally an animated strip of `frames`.
struct SpriteVisual {
    dangine::TextureHandle texture = 0;
    glm::vec2 size{1.0f};
    int frames = 1;
    float fps = 0.0f;
    float lift = 0.0f;  // height above the transform
    float bob = 0.0f;   // up/down amplitude
    float phase = 0.0f; // desync identical props
    float minLight = 0.0f; // never darker than this (glinting pickups)
    bool fullbright = false; // ignores lighting (flames)
};

// A model drawn at the transform. Static models get per-instance baked lighting; moving ones
// are tinted with the light at their position every frame.
struct ModelVisual {
    const ModelAsset* model = nullptr;
    std::vector<dangine::MeshHandle> baked; // static only: one lit mesh per part
    float lift = 0.0f, bob = 0.0f; // metres off the ground, and up-down sway (pickups)
    float spin = 0.0f;             // degrees per second about the vertical (pickups)
    glm::vec3 tint{1.0f};          // multiplies the lit colour (> 1 glows: lamps)
};

// Light at the entity (static, sampled once after the lighting bake).
struct LitTint {
    glm::vec3 light{1.0f};
};

// Casts baked light into the level.
struct LightSource {
    glm::vec3 color{1.4f, 0.85f, 0.4f};
    float radius = 8.5f;
    float height = 1.4f;
};

// Blocks movement (added to the static collision world at spawn).
struct Solid {
    dangine::AABB box;
};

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

struct Interactable {
    std::string prompt; // shown on the HUD, e.g. "Drink from the well"
    std::string action; // "heal" or "shop"
    float radius = 2.4f;
    // > 0: a small target (a button) used only when the view ray passes within this many
    // metres of its position; the closest to the ray wins over the usual nearest-in-front.
    float aim = 0.0f;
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

// Moves with the engine's character physics (gravity, collide-and-slide), driven by
// a PlayerInput that a Brain (or anything else) fills in.
struct Body {
    dangine::PlayerController controller;
    dangine::PlayerMoveSettings settings;
    dangine::PlayerInput input;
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

// Colour multiplier on top of lighting (variants of one model or sprite).
struct Tint {
    glm::vec3 color{1.0f};
};

// Walking into `trigger` takes the player to `level`, at that level's spawn point `spawn`.
struct Portal {
    std::string level;
    std::string spawn = "start";
    dangine::AABB trigger;
    std::string message; // logged on the way through
    std::optional<glm::vec3> approach; // a point outside the doorway; the walk grid is kept open to it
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

// Far from the player: its costly per-frame systems (brain, body, animator, attacks) skip it.
// Set and cleared by sleepSystem (sleep.h).
struct Asleep {};

// The dungeon area (GameContext::areas id) an entity stands in, kept up to date as it moves; -1: none
// (outdoors, or above every area). Drawing and sleeping follow area visibility (STREAMING.md stage 3).
// The level's spawn point object ("player_start" entity): the player arrives on it, facing its front
// (+z at yaw 0, like every model). Selected, moved and turned in the editor like any entity.
struct PlayerStart {};

struct InArea {
    int area = -1;
};
