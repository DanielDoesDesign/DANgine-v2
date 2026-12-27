#include "agents/movement/move_rules.h"

#include <dangine/data_table.h>
#include <dangine/occupancy/probed_body.h>

#include <algorithm>
#include <format>

namespace squadfare {

using namespace dangine;

bool moveRulesFromTable(const DataTable& t, std::string_view id, MoveRules& r) {
    const int row = t.findRow(id);
    if (row < 0) return false;
    const auto f = [&](const char* column, float& v) { v = t.getFloat(row, column, v); };
    f("speed_factor", r.speedFactor);
    f("mass", r.mass);
    f("base_speed", r.baseSpeed);
    f("run_multiplier", r.runMultiplier);
    f("dodge_speed", r.dodgeSpeed);
    f("dodge_duration", r.dodgeDuration);
    f("dodge_cooldown", r.dodgeCooldown);
    f("lunge_speed", r.lungeSpeed);
    f("lunge_duration", r.lungeDuration);
    f("gravity", r.gravity);
    f("terminal_xz", r.terminalXZ);
    f("terminal_down", r.terminalDown);
    f("radius", r.radius);
    f("height", r.height);
    f("stamina", r.stamina);
    f("stamina_regen", r.staminaRegen);
    f("stamina_regen_delay", r.staminaRegenDelay);
    f("stamina_run_drain", r.staminaRunDrain);
    f("stamina_dodge_cost", r.staminaDodgeCost);
    f("stamina_melee_cost", r.staminaMeleeCost);
    return true;
}

bool loadMoveRules(std::string_view id, MoveRules& out, std::string& error, const std::string& path) {
    DataTable t;
    if (!t.load(path, error)) return false;
    if (!moveRulesFromTable(t, id, out)) {
        error = std::format("{}: no row '{}'", path, id);
        return false;
    }
    return true;
}

void applyMoveRules(const MoveRules& r, PlayerMoveSettings& s) {
    s.directVelocity = true;
    s.walkSpeed = r.walkSpeed();
    s.runMultiplier = r.runMultiplier;
    s.gravity = r.gravity;
    s.mass = r.mass;
    s.terminalXZ = r.terminalXZ;
    s.terminalDown = r.terminalDown;
    s.halfWidth = r.radius;
    s.height = r.height;
    s.eyeHeight = r.height * 0.75f;
    s.stepHeight = std::min(s.stepHeight, r.height * 0.5f);
}

void applyMoveRules(const MoveRules& r, ProbedBody& b) {
    b.walkSpeed = r.walkSpeed();
    b.runMultiplier = r.runMultiplier;
    b.gravity = r.gravity * r.mass;
    b.mass = r.mass;
    b.radius = std::max(r.radius, 0.1f);
    b.height = r.height;
}

} // namespace squadfare
