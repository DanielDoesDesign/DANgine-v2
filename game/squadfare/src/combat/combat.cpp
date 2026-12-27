#include "combat/combat.h"

#include "agents/agent_factory.h"
#include "agents/respawn/respawn.h"
#include "items/inventory.h"

#include "agents/archetypes.h"
#include "buildings/spawner/spawner_difficulty.h"
#include "common/death.h"
#include "common/death_drop.h"
#include "common/hit_flash.h"
#include "common/hurtbox.h"
#include "common/team.h"
#include "guns/explosions/explosions.h"
#include "guns/projectiles/projectiles.h"
#include "items/loot_table.h"

#include <dangine/combat/combat.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/files.h>
#include <dangine/loot/pickup.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;
namespace lt = dangine::loot;

namespace {
// A data table to reload: the source tree's (the CSV you edit) when the build knows it, else the copy.
std::string dataTable(const char* file) {
    const std::filesystem::path& src = sourceAssets();
    const std::filesystem::path dir = src.empty() ? std::filesystem::path("assets") : src;
    return (dir / "data" / file).string();
}
} // namespace

void Combat::init(Scene& scene) {
    cb::registerCombat(scene);
    lt::registerLoot(scene, 1);
    particles::registerParticles(particles_);
    registerExplosions(particles_);
    projectiles_.init(particles_);
    loadLootTables();
    // What the events mean here. Hits: the flash and sparks, the knockback, the number.
    registerHitFlash(particles_);
    registerHurtboxKnockback();
    labels_.init();
    // Deaths: the drop reads the body, then the body goes.
    registerDeathDrop();
    registerDeath();
    items_.init(particles_);
    targets_.init(scene);
    guns_.init(scene, particles_);
    Scene* sc = &scene;
    watch("sf_player_hp", [sc] { const cb::Health* h = sc->registry.get<cb::Health>(sc->playerEntity); return h ? h->value : -1.0; },
          "the player's health (-1: none yet)");
    // Tuning while playing: edit the tables, then reload them. Shots in flight keep their old spec.
    console().addCommand("sf_reload_data", "sf_reload_data: reads projectiles.csv, explosions.csv, guns.csv, mobs.csv and spawner_difficulty.csv again",
                         [this](const Console::Args&, std::string& out) {
                             loadProjectiles(dataTable("projectiles.csv"));
                             loadExplosions(dataTable("explosions.csv"));
                             guns_.reload(dataTable("guns.csv"));
                             reloadMobArchetypes(dataTable("mobs.csv"));
                             reloadSpawnerDifficulties(dataTable("spawner_difficulty.csv"));
                             reloadPlayerArchetypes(dataTable("players.csv"));
                             reloadAmmoTypes(dataTable("ammo.csv"));
                             out += "reloaded " + dataTable("") + " projectiles, explosions, guns, mobs, spawner_difficulty, players, ammo\n";
                         });
    watch("sf_numbers", [this] { return static_cast<double>(labels_.count()); }, "floating damage numbers showing");
}

void Combat::update(Scene& scene, float dt, const glm::vec3* aim, bool canFire) {
    Registry& reg = scene.registry;
    const EntityId player = scene.playerEntity;
    if (reg.has<Transform>(player) && !reg.has<cb::Health>(player)) { // a new player entity (a level load)
        targets_.clear(); // they went with the old level
        labels_.clear();
        particles_.clear();
        if (const PlayerArchetype* arch = findPlayerArchetype("")) applyPlayerArchetype(scene, player, *arch); // create_player: entries[0]
        else reg.add<cb::Health>(player, {});
        reg.add<cb::Hurtbox>(player, {});
        reg.add<cb::Team>(player, {.id = kPlayerTeam});
        reg.add<cb::SelfHit>(player, {.mode = cb::SelfHitMode::Ignore}); // PlayerAgent.tscn self_hit_mode = IGNORE
        giveStartingAmmo(reg.add<Inventory>(player, {})); // PlayerAgent.tscn's starting_ammo
        addRespawn(scene, player); // PlayerAgent.tscn's Respawn
        reg.add<lt::Collector>(player, {.radius = 3.0f}); // player_interaction_system.tscn: PickupBubble radius 3 (the script default is 1.2)
    }
    guns_.update(scene, dt, aim, canFire);
    gunVisual_.update(scene, guns_.active(), guns_.pitchDegrees());
    guns_.updateAgents(scene, dt); // the AI agents' guns
    cb::combatSystem(scene, dt);
    lt::lootSystem(scene, dt);
    particles_.update(dt);
    labels_.update(dt);
    projectiles_.dress(scene);
    items_.dress(scene);
}

void Combat::draw(Renderer& r, float alpha) { particles_.draw(r, alpha); }

} // namespace squadfare
