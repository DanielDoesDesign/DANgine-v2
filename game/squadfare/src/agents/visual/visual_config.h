#pragma once
// An agent's visual, as the source's AgentVisualConfig (an archetype's `visual`): which visual system
// it wears and what fills it. Read from the "visual" object of assets/agents/<id>.json (the visuals
// table, a row per archetype). The factory only puts it on the agent; agentVisualSystem does the rest
// (docs/diagrams/source_agent.md, section 7):
//
//   three_piece  the player's: a legs sheet and a torso sheet (legs_sheet, torso_sheet), the twisting
//                (torso.h); head_mesh (a 3D model) greyed out, never built in the source; type and id unused
//   one_piece    the mobs': ONE sheet (visual_id from characters.json, "random" within visual_type)
//                or ONE model (proto_mesh) in its place, one 8-direction state against the camera
//
// Any archetype may wear either. A one-piece visual with neither a sheet nor a model is an error,
// logged; nothing stands in.
#include <dangine/scene.h>

#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

inline constexpr const char* kThreePiece = "three_piece";
inline constexpr const char* kOnePiece = "one_piece";

// A row of the visuals table: the "visual" object of an archetype's file.
struct AgentVisualRow {
    std::string id;         // the archetype (its file's name)
    std::string system;     // three_piece or one_piece
    std::string visualType; // the characters.json type "random" picks within (PlayableCharacter, EnemyMob)
    std::string visualId;   // a characters.json id, or "random"
    std::string protoMesh;  // one_piece: an OBJ under assets/ drawn in place of the sheet
    std::string legsSheet;  // three_piece: the legs' sheet (a sprites8 .json)
    std::string torsoSheet; // three_piece: the torso's sheet, the upper body
    std::string headMesh;   // three_piece: the head's 3D model (not built: the source never did)
};

// The component: what the agent wears (applied by agentVisualSystem; a change re-dresses it).
struct VisualConfig {
    std::string system = kOnePiece;
    std::string visualType;
    std::string visualId;
    std::string protoMesh;
    std::string legsSheet, torsoSheet, headMesh; // three_piece: a sheet per piece
    std::string worn; // what agentVisualSystem last put on (its own: compared to notice a change)
};

// Puts `c` on the agent, or swaps it in when it differs (agentVisualSystem re-dresses on a change); the
// same look again does nothing.
void setVisualConfig(dangine::Registry& reg, dangine::EntityId e, const VisualConfig& c);

const std::vector<AgentVisualRow>& agentVisualRows();
// The archetype's visual; `defaultSystem` when its file has no visual (or no system).
VisualConfig visualConfigFor(std::string_view archetype, std::string_view defaultSystem);

// The visuals table's fields in the editor: dropdowns for the systems and the characters.json types and
// ids (setTableColumnChoices), the resource picker for the sheets and models (setTableColumnAsset).
void registerVisualChoices();

} // namespace squadfare
