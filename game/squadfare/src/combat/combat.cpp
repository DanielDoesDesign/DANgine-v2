#include "combat/combat.h"

#include "common/death.h"
#include "common/death_drop.h"
#include "common/hit_flash.h"
#include "common/hurtbox.h"
#include "common/team.h"
#include "guns/explosions/explosions.h"
#include "items/loot_table.h"

#include <dangine/combat/combat.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/devtools.h>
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
    watch("sf_numbers", [this] { return static_cast<double>(labels_.count()); }, "floating damage numbers showing");
}

void Combat::update(Scene& scene, float dt, const glm::vec3* aim, bool canFire) {
    Registry& reg = scene.registry;
    const EntityId player = scene.playerEntity;
    if (reg.has<Transform>(player) && !reg.has<cb::Health>(player)) { // a new player entity (a level load)
        targets_.clear(); // they went with the old level
        labels_.clear();
        particles_.clear();
        reg.add<cb::Health>(player, {});
        reg.add<cb::Hurtbox>(player, {});
        reg.add<cb::Team>(player, {.id = kPlayerTeam});
        reg.add<lt::Collector>(player, {}); // the source's pickup bubble: 1.2 m
    }
    guns_.update(scene, dt, aim, canFire);
    cb::combatSystem(scene, dt);
    lt::lootSystem(scene, dt);
    particles_.update(dt);
    labels_.update(dt);
    projectiles_.dress(scene);
    items_.dress(scene);
}

void Combat::draw(Renderer& r, float alpha) { particles_.draw(r, alpha); }

} // namespace squadfare
