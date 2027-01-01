#include "data/reflection.h"

#include "agents/archetypes.h"
#include "agents/brain/melee_enemy_brain.h"
#include "agents/movement/jetpack.h"
#include "agents/movement/mover.h"
#include "agents/weapon/aim_controller.h"
#include "guns/gun_controller.h"
#include "agents/movement/move_rules.h"
#include "agents/player_archetypes.h"
#include "agents/visual/visual_config.h"
#include "agents/stats/stamina.h"
#include "agents/weapon/melee_attack.h"
#include "buildings/building.h"
#include "buildings/building_visual.h"
#include "buildings/income.h"
#include "buildings/spawner/spawner.h"
#include "buildings/spawner/spawner_difficulty.h"
#include "buildings/turret.h"
#include "buildings/upgradable.h"
#include "guns/gun.h"
#include "interaction/carry.h"
#include "interaction/interaction.h"
#include "items/armor.h"
#include "items/inventory.h"
#include "ui/overlays/health_bars.h"

#include <dangine/combat/explosion.h>
#include <dangine/combat/projectile.h>
#include <dangine/console.h>
#include <dangine/data_tables.h>
#include <dangine/reflect.h>
#include <dangine/tweaks.h>

#include <format>
#include <fstream>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {

void tables() {
    DANGINE_REFLECT(MobArchetype, DANGINE_FIELD(id), DANGINE_FIELD(brain), DANGINE_FIELD(health),
                    DANGINE_FIELD(speedFactor), DANGINE_FIELD(mass), DANGINE_FIELD(aggroRadius), DANGINE_FIELD(attackRange),
                    DANGINE_FIELD(forwardWeight), DANGINE_FIELD(strafeWeight), DANGINE_FIELD(preferredRange),
                    DANGINE_FIELD(strafeFlipInterval), DANGINE_FIELD(separationStrength), DANGINE_FIELD(separationRadius),
                    DANGINE_FIELD(aggression), DANGINE_FIELD(rushTarget), DANGINE_FIELD(attackCooldownOverride), DANGINE_FIELD(damage),
                    DANGINE_FIELD(attackCooldown), DANGINE_FIELD(knockback), DANGINE_FIELD(knockbackUp), DANGINE_FIELD(loot));
    DANGINE_REFLECT(PlayerArchetype, DANGINE_FIELD(id), DANGINE_FIELD(maxHealth));
    DANGINE_REFLECT(AgentVisualRow, DANGINE_FIELD(id), DANGINE_FIELD(system), DANGINE_FIELD(visualType), DANGINE_FIELD(visualId),
                    DANGINE_FIELD(protoMesh), DANGINE_FIELD(legsSheet), DANGINE_FIELD(torsoSheet),
                    DANGINE_FIELD(headMesh));
    DANGINE_REFLECT(AmmoType, DANGINE_FIELD(id), DANGINE_FIELD(name), DANGINE_FIELD(maxStack), DANGINE_FIELD(pickupAmount),
                    DANGINE_FIELD(unitAmount), DANGINE_FIELD(unitCost));
    DANGINE_REFLECT(GunSpec, DANGINE_FIELD(id), DANGINE_FIELD(name), DANGINE_FIELD(slot), DANGINE_FIELD(fire), DANGINE_FIELD(interval),
                    DANGINE_FIELD(speed), DANGINE_FIELD(pellets), DANGINE_FIELD(spread), DANGINE_FIELD(range),
                    DANGINE_FIELD(damage), DANGINE_FIELD(knockback), DANGINE_FIELD(damp), DANGINE_FIELD(pierce), DANGINE_FIELD(heal),
                    DANGINE_FIELD(reach), DANGINE_FIELD(latch), DANGINE_FIELD(ammo), DANGINE_FIELD(cost),
                    DANGINE_FIELD(baseAmmo));
    DANGINE_REFLECT(ArmorClass, DANGINE_FIELD(id), DANGINE_FIELD(mass), DANGINE_FIELD(jetpackBurnRate), DANGINE_FIELD(suitCost));
    DANGINE_REFLECT(MoveRules, DANGINE_FIELD(speedFactor), DANGINE_FIELD(mass), DANGINE_FIELD(baseSpeed), DANGINE_FIELD(runMultiplier),
                    DANGINE_FIELD(dodgeSpeed), DANGINE_FIELD(dodgeDuration), DANGINE_FIELD(dodgeCooldown), DANGINE_FIELD(lungeSpeed),
                    DANGINE_FIELD(lungeDuration), DANGINE_FIELD(gravity), DANGINE_FIELD_AS(terminalXZ, "terminal_xz"), DANGINE_FIELD(terminalDown),
                    DANGINE_FIELD(radius), DANGINE_FIELD(height), DANGINE_FIELD(stamina), DANGINE_FIELD(staminaRegen),
                    DANGINE_FIELD(staminaRegenDelay), DANGINE_FIELD(staminaRunDrain), DANGINE_FIELD(staminaDodgeCost),
                    DANGINE_FIELD(staminaMeleeCost));
    DANGINE_REFLECT(SpawnerDifficulty, DANGINE_FIELD_AS(level, "id"), DANGINE_FIELD(spawnDelay), DANGINE_FIELD(quantity));
    DANGINE_REFLECT(BuildingKind, DANGINE_FIELD_AS(name, "id"), DANGINE_FIELD(health), DANGINE_FIELD(cost), DANGINE_FIELD(modelScale),
                    DANGINE_FIELD(modelLift), DANGINE_FIELD(healthBar), DANGINE_FIELD(healthBarLift), DANGINE_FIELD(requiresFlat),
                    DANGINE_FIELD(footprint), DANGINE_FIELD(income), DANGINE_FIELD_AS(incomeEvery, "income_every"),
                    DANGINE_FIELD_AS(needsNear, "needs_near"), DANGINE_FIELD_AS(nearRange, "near_range"),
                    DANGINE_FIELD(power), DANGINE_FIELD(wreck));
    // The combat module's specs, as Squadfare's tables name their columns.
    DANGINE_REFLECT(cb::ExplosionSpec, DANGINE_FIELD_AS(name, "id"), DANGINE_FIELD(radius), DANGINE_FIELD_AS(expandTime, "expand"),
                    DANGINE_FIELD_AS(maxDamage, "damage"), DANGINE_FIELD(knockback), DANGINE_FIELD(damagePower),
                    DANGINE_FIELD(knockbackPower), DANGINE_FIELD_AS(horizontalMult, "horizontal"),
                    DANGINE_FIELD_AS(verticalMult, "vertical"), DANGINE_FIELD_AS(upwardBias, "upward"), DANGINE_FIELD(damp));
    DANGINE_REFLECT(cb::ProjectileSpec, DANGINE_FIELD_AS(name, "id"), DANGINE_FIELD(speed), DANGINE_FIELD(lifetime), DANGINE_FIELD(radius),
                    DANGINE_FIELD(gravity), DANGINE_FIELD(bounce), DANGINE_FIELD(health), DANGINE_FIELD(impactDamage),
                    DANGINE_FIELD(damage), DANGINE_FIELD(knockback), DANGINE_FIELD(damp), DANGINE_FIELD(hitType),
                    DANGINE_FIELD(explosion));
}

// The tables whose rows read into those structs (the tables window types their cells by them).
void tableTypes() {
    reflectTable("mobs", *typeOf<MobArchetype>());
    reflectTable("players", *typeOf<PlayerArchetype>());
    reflectTable("visuals", *typeOf<AgentVisualRow>());
    reflectTable("ammo", *typeOf<AmmoType>());
    reflectTable("guns", *typeOf<GunSpec>());
    reflectTable("armor", *typeOf<ArmorClass>());
    reflectTable("movement", *typeOf<MoveRules>());
    reflectTable("spawner_difficulty", *typeOf<SpawnerDifficulty>());
    reflectTable("buildings", *typeOf<BuildingKind>());
    reflectTable("explosions", *typeOf<cb::ExplosionSpec>());
    reflectTable("projectiles", *typeOf<cb::ProjectileSpec>());
}

// The component fields the factory and the buildings fill from a table row (the row: the entity's
// kind, a mob archetype or a building kind). The inspector shows a cell tweak on them; an edit for
// the whole kind goes into the table (tweaks.h).
void links() {
    for (const char* f : {"damage", "knockback", "knockback_up"}) linkTableColumn("MeleeAttack", f, "mobs", f);
    linkTableColumn("MeleeAttack", "reach", "mobs", "attack_range");
    for (const char* f : {"aggro_radius", "attack_range", "forward_weight", "strafe_weight", "preferred_range", "strafe_flip_interval",
                          "rush_target", "separation_strength", "separation_radius"})
        linkTableColumn("MeleeEnemyTuning", f, "mobs", f);
    linkTableColumn("Health", "max", "mobs", "health");
    linkTableColumn("Health", "max", "buildings", "health");
}

// A building's model per damage state: one array in the component, a field each here.
std::vector<FieldInfo> buildingModelFields() {
    std::vector<FieldInfo> fields;
    for (std::size_t i = 0; const char* name : {"model", "model_half_damaged", "model_quarter_damaged", "model_destroyed"}) {
        FieldInfo f{.name = name, .label = reflect::labelOf(name), .type = FieldType::String};
        f.at = [i](void* o) -> void* { return &static_cast<BuildingVisual*>(o)->models[i]; };
        fields.push_back(std::move(f));
        ++i;
    }
    return fields;
}

void components() {
    // Run-time state (read only in tools): what the studio's component panels show when one is opened.
    DANGINE_REFLECT_LIVE(Mover, DANGINE_FIELD(state), DANGINE_FIELD(facing), DANGINE_FIELD(cooldown), DANGINE_FIELD(burstLeft));
    DANGINE_REFLECT_LIVE(GunController, DANGINE_FIELD(slot), DANGINE_FIELD(cooldown), DANGINE_FIELD(heldPitch), DANGINE_FIELD(trackedDeg),
                         DANGINE_FIELD(recoilDeg), DANGINE_FIELD(reaches), DANGINE_FIELD(shots));
    DANGINE_REFLECT_LIVE(AimController, DANGINE_FIELD(radius), DANGINE_FIELD(valid), DANGINE_FIELD(target), DANGINE_FIELD(angle),
                         DANGINE_FIELD(distance));
    DANGINE_REFLECT_COMPONENT(MeleeAttack, DANGINE_FIELD(damage), DANGINE_FIELD(cooldown, "Cooldown", 0.0f, 10.0f),
                              DANGINE_FIELD(reach, "Reach", 0.0f, 5.0f), DANGINE_FIELD(knockback), DANGINE_FIELD(knockbackUp),
                              DANGINE_FIELD(blend, "Blend", 0.0f, 1.0f), DANGINE_FIELD(agentsOnly));
    DANGINE_REFLECT_COMPONENT(Stamina, DANGINE_FIELD(current), DANGINE_FIELD(max), DANGINE_FIELD(regen), DANGINE_FIELD(regenDelay),
                              DANGINE_FIELD(runDrain), DANGINE_FIELD(dodgeCost), DANGINE_FIELD(meleeCost));
    DANGINE_REFLECT_COMPONENT(Jetpack, DANGINE_FIELD(force), DANGINE_FIELD(terminalUp), DANGINE_FIELD(fuel), DANGINE_FIELD(fuelMax),
                              DANGINE_FIELD(drain), DANGINE_FIELD(regen));
    DANGINE_REFLECT_COMPONENT(Spawner, DANGINE_FIELD(period), DANGINE_FIELD(difficulty, "Difficulty", 1.0f, 10.0f),
                              DANGINE_FIELD(archetype), DANGINE_FIELD(field), DANGINE_FIELD(interval), DANGINE_FIELD(onStart),
                              DANGINE_FIELD(enabled));
    DANGINE_REFLECT_COMPONENT(TurretGun, DANGINE_FIELD(range, "Range", 0.0f, 40.0f), DANGINE_FIELD(period, "Period", 0.0f, 5.0f),
                              DANGINE_FIELD(muzzleHeight), DANGINE_FIELD(muzzleReach));
    DANGINE_REFLECT_COMPONENT(Building, DANGINE_FIELD(size));
    reflectComponent<BuildingVisual>("BuildingVisual", buildingModelFields());
    DANGINE_REFLECT_COMPONENT(HealthBar, DANGINE_CHOICE(style, "health", "building", "wave"), DANGINE_FIELD(lift, "Lift", -5.0f, 10.0f));
    DANGINE_REFLECT_COMPONENT(Income, DANGINE_FIELD(amount), DANGINE_FIELD(every, "Every (seconds)", 0.0f, 60.0f));
    DANGINE_REFLECT_COMPONENT(Upgradable, DANGINE_FIELD(level), DANGINE_FIELD(maxLevel));
    DANGINE_REFLECT_COMPONENT(Carryable, DANGINE_FIELD(canCarry), DANGINE_FIELD(toInventory), DANGINE_FIELD(canStore), DANGINE_FIELD(canReposition));
    // By its full name: the engine has an Interactable of its own, reflected under the short one.
    using Self = Interactable;
    reflectComponent<Interactable>("squadfare::Interactable", {DANGINE_FIELD(prompt), DANGINE_FIELD(radius, "Radius", 0.0f, 10.0f),
                                                               DANGINE_FIELD(height, "Height", 0.0f, 10.0f), DANGINE_FIELD(centre),
                                                               DANGINE_FIELD(promptLift), DANGINE_FIELD(action)});
    DANGINE_REFLECT_COMPONENT(MeleeEnemyTuning, DANGINE_FIELD(aggroRadius), DANGINE_FIELD(attackRange), DANGINE_FIELD(forwardWeight),
                              DANGINE_FIELD(strafeWeight), DANGINE_FIELD(preferredRange), DANGINE_FIELD(strafeFlipInterval),
                              DANGINE_FIELD(rushTarget), DANGINE_FIELD(separationStrength), DANGINE_FIELD(separationRadius));
}

template <class T> void dumpRows(std::string& out, const char* table, const std::vector<T>& rows) {
    for (const T& r : rows) out += std::format("[{}]\n{}", table, describe(*typeOf<T>(), &r));
}

// Every table's rows as the game holds them (the proof that a reader reads what it should).
std::string dump() {
    std::string out;
    dumpRows(out, "mobs", mobArchetypes());
    dumpRows(out, "players", playerArchetypes());
    dumpRows(out, "visuals", agentVisualRows());
    dumpRows(out, "ammo", ammoTypes());
    dumpRows(out, "guns", gunSpecs());
    for (const GunSpec& g : gunSpecs())
        for (const std::string& c : g.classes) out += std::format("[guns] {} class {}\n", g.id, c);
    dumpRows(out, "armor", armorClasses());
    for (const ArmorClass& a : armorClasses())
        for (const std::string& s : a.slots) out += std::format("[armor] {} slot {}\n", a.id, s);
    dumpRows(out, "spawner_difficulty", spawnerDifficulties());
    for (const SpawnerDifficulty& d : spawnerDifficulties())
        for (const auto& [id, w] : d.ratios) out += std::format("[spawner_difficulty] {} {} {}\n", d.level, id, w);
    dumpRows(out, "buildings", buildingKinds());
    for (const BuildingKind& k : buildingKinds())
        out += std::format("[buildings] {} size {};{};{} models {}|{}|{}|{}\n", k.name, k.size.x, k.size.y, k.size.z, k.models[0], k.models[1],
                           k.models[2], k.models[3]);
    if (const DataTable* t = dataTable("movement")) {
        for (int row = 0; row < t->rowCount(); ++row) {
            MoveRules r;
            moveRulesFromTable(*t, t->id(row), r);
            out += std::format("[movement] {}\n{}", t->id(row), describe(*typeOf<MoveRules>(), &r));
        }
    }
    if (const DataTable* t = dataTable("explosions"))
        for (int row = 0; row < t->rowCount(); ++row)
            if (const cb::ExplosionSpec* x = cb::findExplosion(t->id(row))) out += "[explosions]\n" + describe(*typeOf<cb::ExplosionSpec>(), x);
    if (const DataTable* t = dataTable("projectiles"))
        for (int row = 0; row < t->rowCount(); ++row)
            if (const cb::ProjectileSpec* p = cb::findProjectile(t->id(row)))
                out += "[projectiles]\n" + describe(*typeOf<cb::ProjectileSpec>(), p) +
                       std::format("on = {} {} {}\n", static_cast<int>(p->onHit), static_cast<int>(p->onWorld), static_cast<int>(p->onExpire));
    return out;
}

} // namespace

// The tables kept as a file per thing, like the source's resources (data_tables.h's bindTableToFiles):
// an agent archetype per file (assets/agents: the player's, each mob's, and agent.json for what every
// agent shares, as agent.tscn), a gun's recoil in its gun file, a projectile's look in its own.
void bindTableFiles() {
    bindTableToFiles("players", "agents", "player");
    bindTableToFiles("mobs", "agents", "mob");
    bindTableToFiles("visuals", "agents", "visual"); // each archetype's look (AgentVisualConfig)
    bindTableToFiles("movement", "agents", "movement");
    bindTableToFiles("gun_aim", "guns", "aim");
    bindTableToFiles("projectile_visuals", "projectiles", "visual");
}

void registerSquadfareReflection() {
    static bool done = false;
    if (done) return;
    done = true;
    bindTableFiles(); // before any table is read
    tables();
    tableTypes();
    components();
    links();
    console().addCommand("sf_data_dump", "sf_data_dump [file]: every data table's rows as the game holds them, field by field (to the file, else here)",
                         [](const Console::Args& a, std::string& out) {
                             const std::string text = dump();
                             if (a.size() < 2) return void(out += text);
                             std::ofstream f(a[1]);
                             out += f && (f << text) ? std::format("wrote {}\n", a[1]) : std::format("cannot write {}\n", a[1]);
                         });
}

} // namespace squadfare
