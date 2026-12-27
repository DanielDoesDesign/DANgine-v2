#include "agents/archetypes.h"

#include <dangine/data_table.h>
#include <dangine/log.h>

namespace squadfare {

using namespace dangine;

namespace {
MobArchetype fromRow(const DataTable& t, int row) {
    MobArchetype a;
    a.id = t.id(row);
    a.brain = t.getString(row, "brain", a.brain);
    a.visual = t.getString(row, "visual", a.visual);
    a.health = t.getInt(row, "health", a.health);
    a.speedFactor = t.getFloat(row, "speed_factor", a.speedFactor);
    a.aggroRadius = t.getFloat(row, "aggro_radius", a.aggroRadius);
    a.attackRange = t.getFloat(row, "attack_range", a.attackRange);
    a.forwardWeight = t.getFloat(row, "forward_weight", a.forwardWeight);
    a.strafeWeight = t.getFloat(row, "strafe_weight", a.strafeWeight);
    a.preferredRange = t.getFloat(row, "preferred_range", a.preferredRange);
    a.strafeFlipInterval = t.getFloat(row, "strafe_flip_interval", a.strafeFlipInterval);
    a.mass = t.getFloat(row, "mass", a.mass);
    a.separationStrength = t.getFloat(row, "separation_strength", a.separationStrength);
    a.separationRadius = t.getFloat(row, "separation_radius", a.separationRadius);
    a.aggression = t.getFloat(row, "aggression", a.aggression);
    a.rushTarget = t.getInt(row, "rush_target", 0) != 0;
    a.attackCooldownOverride = t.getFloat(row, "attack_cooldown_override", a.attackCooldownOverride);
    a.damage = t.getFloat(row, "damage", a.damage);
    a.attackCooldown = t.getFloat(row, "attack_cooldown", a.attackCooldown);
    a.knockback = t.getFloat(row, "knockback", a.knockback);
    a.knockbackUp = t.getFloat(row, "knockback_up", a.knockbackUp);
    a.loot = t.getString(row, "loot", a.loot);
    return a;
}

std::vector<MobArchetype> load(const std::string& path) {
    std::vector<MobArchetype> out;
    DataTable t;
    std::string error;
    if (!t.load(path, error)) {
        log::warn("squadfare: {}", error);
        return out;
    }
    for (int row = 0; row < t.rowCount(); ++row) out.push_back(fromRow(t, row));
    return out;
}

std::vector<MobArchetype>& table() {
    static std::vector<MobArchetype> all = load(kMobTable);
    return all;
}
} // namespace

const std::vector<MobArchetype>& mobArchetypes() { return table(); }

void reloadMobArchetypes(const std::string& path) { table() = load(path); }

const MobArchetype* findMobArchetype(std::string_view id) {
    for (const MobArchetype& a : mobArchetypes())
        if (a.id == id) return &a;
    return nullptr;
}

} // namespace squadfare
