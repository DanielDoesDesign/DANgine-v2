#include "agents/agent_factory.h"
#include "ui/overlays/health_bars.h"

#include "agents/visual/visual_config.h"

#include "agents/brain/ai_brain.h"
#include "agents/respawn/respawn.h"
#include "agents/brain/melee_enemy_brain.h"
#include "agents/movement/jetpack.h"
#include "agents/movement/mover.h"
#include "agents/stats/stamina.h"
#include "agents/weapon/melee_attack.h"
#include "common/death_drop.h"
#include "common/team.h"
#include "agents/weapon/aim_controller.h"
#include "guns/gun_controller.h"
#include "items/inventory.h"
#include "navigation/tile_navigation.h"

#include <dangine/data_tables.h>
#include <dangine/tweaks.h>
#include <dangine/ai/brain.h>
#include <dangine/ai/navigation.h>
#include <dangine/combat/combat.h>
#include <dangine/combat/team.h>
#include <dangine/loot/pickup.h>
#include <dangine/components.h>
#include <dangine/log.h>
#include <dangine/player.h>
#include <dangine/scene_node.h>
#include <dangine/sleep.h>

#include <algorithm>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr glm::vec3 kEnemyTint{1.0f, 0.55f, 0.55f}; // an enemy's red cast
constexpr float kEarHeight = 1.5f; // the audio listener over the player's feet: its head

std::uint32_t gSeed = 12345; // every spawn draws a brain seed from it, so a scenario's mobs repeat
std::uint32_t nextSeed() {
    gSeed ^= gSeed << 13;
    gSeed ^= gSeed >> 17;
    gSeed ^= gSeed << 5;
    return gSeed | 1u;
}

// The movement numbers mobs start from: every agent's (agents/agent.json: base speed, gravity...), read again when the
// movement table changes (the studio's edits reach the next spawns).
const MoveRules& baseRules() {
    static MoveRules rules;
    static std::uint64_t version = ~0ull;
    const DataTable* t = dataTable("movement");
    if (t && t->version() == version) return rules;
    version = t ? t->version() : version;
    std::string error;
    if (!loadMoveRules("agent", rules, error)) log::warn("squadfare: {}", error);
    return rules;
}

// A new entity on the ground at (x, z), made an agent driven by a brain over a probed body.
EntityId spawnBrainAgent(Scene& scene, Occupancy& occ, glm::vec2 at, const char* name, const std::string& movement) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    const glm::vec3 p(at.x, occ.ground.heightAt(at.x, at.y), at.y);
    reg.add<Name>(e, {name});
    reg.add<Transform>(e, {.position = p});
    reg.add<PrevPose>(e, {.position = p});
    makeAgent(scene, e, {.controller = "brain", .movement = movement, .characterBody = false});
    return e;
}

// The agent kit the player and every AdvancedAIAgent share (agent.tscn with player_movement,
// player_weapons, concept_player_visual and Respawn): only the wiring around it differs.
void addAgentKit(Scene& scene, EntityId e, const MoveRules& rules, const PlayerArchetype* archetype, int team, const std::string& visual) {
    Registry& reg = scene.registry;
    reg.add<Mover>(e, {rules});                 // player_movement.tscn
    reg.add<Stamina>(e, staminaFrom(rules));
    reg.add<Jetpack>(e, Jetpack{});
    reg.add<MeleeAttack>(e, playerMelee());     // player_weapons.tscn's MeleeAttack
    reg.add<GunController>(e, {});              // and its GunController (guns/gun_controller.h)
    reg.add<AimController>(e, {});              // the aim, capped by the gun's radius (agents/weapon/aim_controller.h)
    giveStartingAmmo(reg.add<Inventory>(e, {})); // the player's starting ammo (agent.tscn has none, so the source's AI never fires: changed, by request)
    if (archetype) applyPlayerArchetype(scene, e, *archetype);
    else reg.add<cb::Health>(e, {});
    reg.add<cb::Hurtbox>(e, {});
    reg.add<cb::Team>(e, {.id = team});
    setVisualConfig(reg, e, agentKitVisual(archetype, visual)); // its look; agentVisualSystem dresses it
    addRespawn(scene, e);                       // the Respawn node
}

// Takes a cell, or gives the entity back: false when the grid is full.
bool place(Scene& scene, Occupancy& occ, EntityId e) {
    if (placeOccupant(scene, occ, e)) return true;
    scene.registry.destroy(e);
    return false;
}
} // namespace

Agent spawnPlayerAgent(Scene& scene, const MoveRules& rules, const PlayerArchetype* archetype, int team, const std::string& visual,
                       const glm::vec3& feet) {
    if (!archetype) archetype = findPlayerArchetype(""); // create_player: entries[0]
    scene.playerEntity = scene.registry.create();
    scene.registry.add<Name>(scene.playerEntity, {"player"});
    scene.registry.add<Transform>(scene.playerEntity, {.position = feet});
    const Agent player = makeAgent(scene, scene.playerEntity, {.controller = "squadfare_player", .movement = "squadfare"});
    possess(scene, player);
    const Jetpack jet;
    if (scene.player) { // the capsule, mass and speeds on its body (the Player drives it now)
        PlayerMoveSettings& s = scene.player->playerBody().settings();
        applyMoveRules(rules, s);
        s.terminalUp = jet.terminalUp;
    }
    // Moved in game ticks, drawn blended between them (as the mobs and the camera rig): without it the
    // sprite stood at the last tick while the camera was blended, a part of a tick's step apart (jitter).
    if (const Transform* t = scene.registry.get<Transform>(scene.playerEntity); t && !scene.registry.has<PrevPose>(scene.playerEntity))
        scene.registry.add<PrevPose>(scene.playerEntity, {t->position, t->yawDeg});
    addAgentKit(scene, scene.playerEntity, rules, archetype, team, visual);
    // The player's own: PlayerAgent.tscn self_hit_mode = IGNORE; player_interaction_system.tscn's
    // PickupBubble (radius 3; the script default is 1.2).
    scene.registry.add<cb::SelfHit>(scene.playerEntity, {.mode = cb::SelfHitMode::Ignore});
    scene.registry.add<loot::Collector>(scene.playerEntity, {.radius = 3.0f});
    // The ears: a child at head height, so sounds are heard from the player, turned as the camera (the
    // source heard from its camera, Godot's default with no AudioListener3D).
    const std::vector<EntityId>& kids = childrenOf(scene, scene.playerEntity);
    if (std::none_of(kids.begin(), kids.end(), [&](EntityId c) { return scene.registry.has<AudioListener>(c); })) {
        const EntityId ear = scene.registry.create();
        scene.registry.add<Name>(ear, {"audio_listener"});
        scene.registry.add<Transform>(ear, {.position = {0.0f, kEarHeight, 0.0f}});
        scene.registry.add<AudioListener>(ear, {});
        attachChild(scene, scene.playerEntity, ear);
    }
    return player;
}

VisualConfig agentKitVisual(const PlayerArchetype* archetype, const std::string& visual) {
    VisualConfig look = visualConfigFor(archetype ? archetype->id : "", kThreePiece);
    if (!visual.empty()) look = {.system = kOnePiece, .visualType = look.visualType, .visualId = visual};
    return look;
}

void applyPlayerArchetype(Scene& scene, EntityId e, const PlayerArchetype& archetype) {
    Registry& reg = scene.registry;
    const cb::Health h{.value = archetype.maxHealth, .max = archetype.maxHealth};
    if (cb::Health* have = reg.get<cb::Health>(e)) *have = h;
    else reg.add<cb::Health>(e, h);
}

EntityId spawnAiAgent(Scene& scene, const MoveRules& rules, const PlayerArchetype& archetype, int team, const std::string& name,
                      const glm::vec3& feet) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Name>(e, {name});
    reg.add<Transform>(e, {.position = feet});
    reg.add<PrevPose>(e, {.position = feet});
    PlayerMoveSettings settings;
    applyMoveRules(rules, settings);
    makeAgent(scene, e, {.controller = "brain", .movement = "squadfare", .settings = settings});
    addAgentKit(scene, e, rules, &archetype, team, ""); // the player's kit
    // The bot's own: brain_system.tscn (ai_brain.gd).
    reg.add<Brain>(e, {.type = "ai", .rng = nextSeed()});
    reg.add<StayAwake>(e);
    applyTweaks(scene, e);
    return e;
}

EntityId spawnMob(Scene& scene, Occupancy& occ, const MobArchetype& m, glm::vec2 at, const MobSpawn& how) {
    Registry& reg = scene.registry;
    const EntityId e = spawnBrainAgent(scene, occ, at, m.id.c_str(), "squadfare_mob");
    // Its components (the source's BasicEnemyAgent); applyMobArchetype fills them from the archetype's file.
    reg.add<ProbedBody>(e, {});
    reg.add<Mover>(e, {baseRules()});
    reg.add<PickBox>(e, {}); // its hitbox for the editor's picking: the drawn sprite's column (0.6 x 1 m), not the 0.4 m body
    reg.add<Brain>(e, {.type = m.brain, .rng = how.seed ? how.seed : nextSeed()});
    reg.add<MeleeEnemyTuning>(e, {.rng = how.seed ? how.seed : nextSeed()});
    reg.add<Navigation>(e, {how.field});
    if (how.stayAwake) reg.add<StayAwake>(e);
    // Its weapon, health and side.
    reg.add<MeleeAttack>(e, {});
    reg.add<cb::Health>(e, {.value = m.health, .max = m.health});
    reg.add<HealthBar>(e, {HealthBarStyle::Wave, 0.5645193f}); // mob_visual_system.tscn: WaveHealthOverlay at HealthOverlayPosition
    reg.add<cb::Hurtbox>(e, {}); // the source's agents: radius 0.1, height 0.4
    reg.add<cb::Team>(e, {.id = kEnemyTeam});
    reg.add<Tint>(e, {kEnemyTint});
    applyMobArchetype(scene, e, m);
    return place(scene, occ, e) ? e : kNoEntity;
}

void applyMobArchetype(Scene& scene, EntityId e, const MobArchetype& m) {
    Registry& reg = scene.registry;
    MoveRules rules = baseRules();
    rules.speedFactor = m.speedFactor;
    rules.mass = m.mass;
    if (ProbedBody* body = reg.get<ProbedBody>(e)) applyMoveRules(rules, *body);
    if (Mover* mover = reg.get<Mover>(e)) mover->rules = rules;
    if (Brain* b = reg.get<Brain>(e)) b->type = m.brain;
    if (MeleeEnemyTuning* t = reg.get<MeleeEnemyTuning>(e)) {
        t->aggroRadius = m.aggroRadius, t->attackRange = m.attackRange, t->forwardWeight = m.forwardWeight, t->strafeWeight = m.strafeWeight;
        t->preferredRange = m.preferredRange, t->strafeFlipInterval = m.strafeFlipInterval, t->rushTarget = m.rushTarget;
        t->separationStrength = m.separationStrength, t->separationRadius = m.separationRadius;
    }
    if (MeleeAttack* a = reg.get<MeleeAttack>(e)) {
        a->damage = m.damage, a->cooldown = m.attackCooldownOverride >= 0.0f ? m.attackCooldownOverride : m.attackCooldown;
        a->reach = m.attackRange, a->knockback = m.knockback, a->knockbackUp = m.knockbackUp;
    }
    if (cb::Health* h = reg.get<cb::Health>(e)) { // full stays full; hurt keeps its damage, within the new max
        const bool full = h->value >= h->max;
        h->max = m.health;
        h->value = full ? m.health : std::min(h->value, m.health);
    }
    // Its drop: the LootSpawner, or none ("-").
    if (m.loot.empty() || m.loot == "-") reg.remove<LootDrop>(e);
    else if (LootDrop* l = reg.get<LootDrop>(e)) l->table = m.loot;
    else reg.add<LootDrop>(e, {m.loot});
    // How it looks: its archetype's visual (one-piece by default, mob_visual_system.tscn); agentVisualSystem
    // dresses it, and again when it changes.
    setVisualConfig(reg, e, visualConfigFor(m.id, kOnePiece));
    applyTweaks(scene, e); // its kind's (the archetype id) tweaks, over the table's values (tweaks.h)
}

EntityId spawnWanderer(Scene& scene, Occupancy& occ, glm::vec2 at, bool awake) {
    Registry& reg = scene.registry;
    const EntityId e = spawnBrainAgent(scene, occ, at, "sf_mob", "");
    reg.add<ProbedBody>(e, {.walkSpeed = 1.5f});
    reg.add<Brain>(e, {.type = "wander", .rng = nextSeed()});
    reg.add<Wanderer>(e);
    if (awake) reg.add<StayAwake>(e);
    return place(scene, occ, e) ? e : kNoEntity;
}

} // namespace squadfare
