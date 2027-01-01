#include "agents/visual/visual_config.h"

#include "agents/visual/characters.h"
#include "data/reflection.h"

#include <dangine/data_tables.h>
#include <dangine/prefabs.h>

namespace squadfare {

using namespace dangine;

const std::vector<AgentVisualRow>& agentVisualRows() {
    registerSquadfareReflection();
    return tableRows<AgentVisualRow>("visuals");
}

void setVisualConfig(Registry& reg, EntityId e, const VisualConfig& c) {
    VisualConfig* have = reg.get<VisualConfig>(e);
    if (!have) return void(reg.add<VisualConfig>(e, c));
    if (have->system == c.system && have->visualType == c.visualType && have->visualId == c.visualId && have->protoMesh == c.protoMesh &&
        have->legsSheet == c.legsSheet && have->torsoSheet == c.torsoSheet && have->headMesh == c.headMesh)
        return;
    const std::string worn = have->worn; // agentVisualSystem compares it with the new look
    *have = c;
    have->worn = worn;
}

VisualConfig visualConfigFor(std::string_view archetype, std::string_view defaultSystem) {
    VisualConfig c{.system = std::string(defaultSystem)};
    for (const AgentVisualRow& r : agentVisualRows()) {
        if (r.id != archetype) continue;
        if (!r.system.empty()) c.system = r.system;
        c.visualType = r.visualType, c.visualId = r.visualId, c.protoMesh = r.protoMesh;
        c.legsSheet = r.legsSheet, c.torsoSheet = r.torsoSheet, c.headMesh = r.headMesh;
        break;
    }
    return c;
}

void registerVisualChoices() {
    static bool done = false;
    if (done) return;
    done = true;
    registerParamChoices("visual_systems", [] { return std::vector<std::string>{kThreePiece, kOnePiece}; });
    registerParamChoices("character_types", characterTypes);
    registerParamChoices("characters", characterIds);
    setTableColumnChoices("visuals", "system", "visual_systems");
    setTableColumnChoices("visuals", "visual_type", "character_types");
    setTableColumnChoices("visuals", "visual_id", "characters");
    // The files: the editor's resource picker, filtered to what each takes.
    setTableColumnAsset("visuals", "proto_mesh", "model");
    setTableColumnAsset("visuals", "legs_sheet", "sheet");
    setTableColumnAsset("visuals", "torso_sheet", "sheet");
    setTableColumnAsset("visuals", "head_mesh", "model");
    // The row form shows the fields of the system picked; the head waits (the source never built it).
    for (const char* column : {"visual_type", "visual_id", "proto_mesh"}) setTableColumnShownWhen("visuals", column, "system", kOnePiece);
    for (const char* column : {"legs_sheet", "torso_sheet", "head_mesh"}) setTableColumnShownWhen("visuals", column, "system", kThreePiece);
    setTableColumnLocked("visuals", "head_mesh", "Not built: the head as its own 3D model, unimplemented in the source");
}

} // namespace squadfare
