#include "agents/movement/move_rules.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/occupancy/probed_body.h>

#include <algorithm>
#include <format>

namespace squadfare {

using namespace dangine;

bool moveRulesFromTable(const DataTable& t, std::string_view id, MoveRules& r) {
    const int row = t.findRow(id);
    if (row < 0) return false;
    registerSquadfareReflection();
    readRow(t, row, r); // a reflected field per column (data/reflection.cpp)
    return true;
}

bool loadMoveRules(std::string_view id, MoveRules& out, std::string& error) {
    const DataTable* t = dataTable("movement");
    if (!t) return error = "no movement table", false;
    if (!moveRulesFromTable(*t, id, out)) return error = std::format("movement.csv: no row '{}'", id), false;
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
