#include "agents/agent_factory.h"
#include "ui/overlays/health_bars.h"

#include "agents/visual/proto_mesh.h"
#include "agents/visual/torso.h"

#include "agents/brain/ai_brain.h"
#include "agents/respawn/respawn.h"
#include "agents/brain/melee_enemy_brain.h"
#include "agents/movement/jetpack.h"
#include "agents/movement/mover.h"
#include "agents/stats/stamina.h"
#include "agents/weapon/melee_attack.h"
#include "common/death_drop.h"
#include "common/team.h"
#include "guns/gun_controller.h"
#include "items/inventory.h"
#include "navigation/tile_navigation.h"

#include <dangine/data_tables.h>
#include <dangine/tweaks.h>
#include <dangine/ai/brain.h>
#include <dangine/ai/navigation.h>
#include <dangine/combat/combat.h>
#include <dangine/combat/team.h>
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

// The movement numbers mobs start from: the player row (base speed, gravity...), read again when the
// movement table changes (the studio's edits reach the next spawns).
const MoveRules& baseRules() {
    static MoveRules rules;
    static std::uint64_t version = ~0ull;
    const DataTable* t = dataTable("movement");
    if (t && t->version() == version) return rules;
    version = t ? t->version() : version;
    std::string error;
    if (!loadMoveRules("player", rules, error)) log::warn("squadfare: {}", error);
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

// Takes a cell, or gives the entity back: false when the grid is full.
bool place(Scene& scene, Occupancy& occ, EntityId e) {
    if (placeOccupant(scene, occ, e)) return true;
    scene.registry.destroy(e);
    return false;
}
} // namespace

Agent wirePlayer(Scene& scene, const MoveRules& rules, const std::string& visual) {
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
    scene.registry.add<Mover>(scene.playerEntity, {rules});
    scene.registry.add<Stamina>(scene.playerEntity, staminaFrom(rules));
    scene.registry.add<Jetpack>(scene.playerEntity, jet);
    scene.registry.add<Visual>(scene.playerEntity, {visual});
    scene.registry.add<PartVisual>(scene.playerEntity); // the player agent type: its own three-piece look
    scene.registry.add<MeleeAttack>(scene.playerEntity, playerMelee()); // player_weapons.tscn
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
    // Movement: player_movement.tscn, as the player's.
    reg.add<Mover>(e, {rules});
    reg.add<Stamina>(e, staminaFrom(rules));
    reg.add<Jetpack>(e, Jetpack{});
    // Brain: brain_system.tscn (ai_brain.gd).
    reg.add<Brain>(e, {.type = "ai", .rng = nextSeed()});
    reg.add<StayAwake>(e);
    // Weapons: player_weapons.tscn's GunController and MeleeAttack.
    reg.add<GunHand>(e, {});
    reg.add<MeleeAttack>(e, playerMelee()); // its MeleeAttack
    giveStartingAmmo(reg.add<Inventory>(e, {})); // the player's starting ammo (agent.tscn has none, so the source's AI never fires: changed, by request)
    // Health, side; the look: concept_player_visual.tscn, the player's three pieces.
    applyPlayerArchetype(scene, e, archetype);
    reg.add<cb::Hurtbox>(e, {});
    reg.add<cb::Team>(e, {.id = team});
    reg.add<Visual>(e, {""});
    reg.add<PartVisual>(e);
    addRespawn(scene, e); // AdvancedAIAgent.tscn's Respawn
    applyTweaks(scene, e);
    return e;
}

EntityId spawnMob(Scene& scene, Occupancy& occ, const MobArchetype& m, glm::vec2 at, const MobSpawn& how) {
    Registry& reg = scene.registry;
    const EntityId e = spawnBrainAgent(scene, occ, at, m.id.c_str(), "squadfare_mob");
    MoveRules rules = baseRules();
    rules.speedFactor = m.speedFactor;
    rules.mass = m.mass;
    ProbedBody body;
    applyMoveRules(rules, body);
    reg.add<ProbedBody>(e, body);
    reg.add<Mover>(e, {rules});
    reg.add<PickBox>(e, {}); // its hitbox for the editor's picking: the drawn sprite's column (0.6 x 1 m), not the 0.4 m body
    reg.add<Brain>(e, {.type = m.brain, .rng = nextSeed()});
    reg.add<MeleeEnemyTuning>(e, {.aggroRadius = m.aggroRadius, .attackRange = m.attackRange, .forwardWeight = m.forwardWeight,
                                  .strafeWeight = m.strafeWeight, .preferredRange = m.preferredRange,
                                  .strafeFlipInterval = m.strafeFlipInterval, .rushTarget = m.rushTarget,
                                  .separationStrength = m.separationStrength, .separationRadius = m.separationRadius,
                                  .rng = nextSeed()});
    reg.add<Navigation>(e, {how.field});
    if (how.stayAwake) reg.add<StayAwake>(e);
    // Its weapon, health and side.
    reg.add<MeleeAttack>(e, {.damage = m.damage, .cooldown = m.attackCooldownOverride >= 0.0f ? m.attackCooldownOverride : m.attackCooldown, .reach = m.attackRange,
                             .knockback = m.knockback, .knockbackUp = m.knockbackUp});
    reg.add<cb::Health>(e, {.value = m.health, .max = m.health});
    reg.add<HealthBar>(e, {HealthBarStyle::Wave, 0.5645193f}); // mob_visual_system.tscn: WaveHealthOverlay at HealthOverlayPosition
    reg.add<cb::Hurtbox>(e, {}); // the source's agents: radius 0.1, height 0.4
    reg.add<cb::Team>(e, {.id = kEnemyTeam});
    if (!m.loot.empty() && m.loot != "-") reg.add<LootDrop>(e, {m.loot});
    // How it looks: its sheet, or its archetype's placeholder model (proto_mesh.h) in its place.
    if (!m.protoMesh.empty()) reg.add<ProtoMesh>(e, {m.protoMesh});
    else reg.add<Visual>(e, {m.visual});
    reg.add<Tint>(e, {kEnemyTint});
    applyTweaks(scene, e); // its kind's (the archetype id) tweaks, over the table's values (tweaks.h)
    return place(scene, occ, e) ? e : kNoEntity;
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
