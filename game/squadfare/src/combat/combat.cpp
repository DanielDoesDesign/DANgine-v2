#include "combat/combat.h"

#include "agents/agent_factory.h"
#include "agents/respawn/respawn.h"
#include "combat/combat_sounds.h"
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
#include <dangine/data_tables.h>
#include <dangine/files.h>
#include <dangine/loot/pickup.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;
namespace lt = dangine::loot;

void Combat::init(Scene& scene) {
    cb::registerCombat(scene);
    lt::registerLoot(scene, 1);
    particles::registerParticles(particles_);
    registerExplosions(particles_);
    projectiles_.init(particles_);
    registerCombatSounds(); // gunshots are GunSystem::fire's
    trackLootTables();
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
    // Tuning while playing: an edit in the studio's tables reaches the game by itself (the engine's
    // table store); after editing a CSV by hand, read the files again. Shots in flight keep their spec.
    console().addCommand("sf_reload_data", "sf_reload_data: reads every data table's CSV again (the game's copies follow at once)",
                         [](const Console::Args&, std::string& out) {
                             for (const std::string& name : dataTableNames()) {
                                 std::string message;
                                 reloadDataTable(name, message);
                                 out += message + "\n";
                             }
                             pollDataTables();
                         });
    watch("sf_numbers", [this] { return static_cast<double>(labels_.count()); }, "floating damage numbers showing");
}

void Combat::update(Scene& scene, float dt) {
    guns_.update(scene, dt); // every agent's GunController
    cb::combatSystem(scene, dt);
    lt::lootSystem(scene, dt);
    particles_.follow(scene.registry, dt); // effects on projectiles and the like
    particles_.update(dt);
    labels_.update(dt);
    projectiles_.dress(scene);
    items_.dress(scene);
}

void Combat::levelLoaded() {
    targets_.clear();
    labels_.clear();
    particles_.clear();
}

void Combat::draw(Renderer& r, float alpha) { particles_.draw(r, alpha); }

} // namespace squadfare
