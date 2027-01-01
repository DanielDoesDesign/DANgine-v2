#pragma once
// An entity's makeup (docs/design/AGENTS_TAB.md step 6), as the source's agent.tscn reads in Godot's
// Scene dock: the entity, then its **slots** (Body, Movement, Weapons...), each filled by the
// components it has or a dark `<empty>` row, then its children. A filled slot is drawn in its own
// colour, so what one agent has and another lacks shows at a glance. The game gives the slots
// (setCompositionSlots: its names, which components fill each, a colour); components no slot names go
// under "Other". Name and SceneNode are left out (the tree says them). A click on a slot picks it (its
// arrow opens it to list its components); compositionInspector shows all of its components' fields.
// Generic: any scene and entity.
//
//   setCompositionSlots({{"Body", {"AgentBody", "ProbedBody"}, {0.45f, 0.85f, 0.45f, 1.0f}}, ...}); // the game, once
//   CompositionPick pick;                       // the tab's, kept
//   compositionTree(benchScene, agent, pick);   // the tree panel
//   compositionInspector(benchScene, pick);     // the picked slot's components and their fields
#include <dangine/registry.h>

#include <glm/vec4.hpp>

#include <functional>
#include <string>
#include <vector>

namespace dangine {

struct Scene;

struct CompositionSlot {
    std::string name;                    // "Body"
    std::vector<std::string> components; // the short names that fill it: "AgentBody", "ProbedBody"
    glm::vec4 colour{1.0f};              // drawn in it when filled
    std::string help;                    // its tooltip
    // A note after its components (who writes the intent...); may be null or return "".
    std::function<std::string(const Registry&, EntityId)> note;
};
void setCompositionSlots(std::vector<CompositionSlot> slots);
const std::vector<CompositionSlot>& compositionSlots();

// The pick: a slot (a click on its row; its arrow only opens it), or one part listed under it (a click
// on that line), or a child entity as a whole (slot ""). None: entity kNoEntity.
struct CompositionPick {
    EntityId entity = kNoEntity;
    std::string slot;      // "Body", "Other" for the leftovers; "" a child entity
    std::string component; // one part of it; "" the whole slot (or child)
};
// The components the pick holds: the one part, the slot's on its entity, or all of a picked child's.
std::vector<std::string> compositionPickComponents(const Scene& scene, const CompositionPick& pick);

void compositionTree(Scene& scene, EntityId root, CompositionPick& pick);
// The pick's components, a header each with its reflected fields, read only (live values).
void compositionInspector(Scene& scene, const CompositionPick& pick);
// The tree as text: a line per slot ("Body: AgentBody, BodyState" or "Perception: <empty>"), then the children.
std::string printComposition(const Scene& scene, EntityId root);

} // namespace dangine
