#pragma once
// Seeing a brain think, and editing its tree (docs/design/BRAIN_EDITOR.md, docs/engine/ai.md).
//
// Trees. A decision tree built with a brain type's name (decision_tree.h) registers its shape here, so
// the editor can draw it without knowing the game's context. Its branches can be switched off and
// reordered from the editor: node edits, kept in the data table brain_nodes (id "<type>: <path>",
// columns enabled and order), each edit a cell tweak (tweaks.h) until the table is saved.
//
// Tracking. One agent at a time is tracked (the studio's Brain tab, Quick Edit's Track, console
// brain_track). While its brain runs, what it does is recorded: a think record per think of its tree
// (every node's result, the path taken, what it knew), or per state change for a brain without one.
// The last kMaxRecords are kept. Nothing is recorded for any other agent.
//
//   // the game, inside its brain, when it thinks:
//   if (thinkRecording()) recordField("health", std::format("{:.0f}%", k.health * 100));
//   const Decision d = tree.decide(view); // records its walk itself when named
#include <dangine/ai/brain.h>
#include <dangine/registry.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dangine {

struct Scene;
struct TypeInfo;

// ---- Trees ----

// One node of a registered tree, in walk order (a node before its children).
struct TreeNodeInfo {
    std::string name;
    std::string why;  // its test, in words ("health below 30%"); "" when it has none (always taken)
    std::string path; // "base needs > repair": the key of its node edit
    int parent = -1;  // index of its parent, -1 for a root
    int depth = 0;
    bool leaf = true;
};

void registerBrainTree(const std::string& type, std::vector<TreeNodeInfo> nodes);
const std::vector<TreeNodeInfo>* brainTree(std::string_view type); // null: the type has no tree
std::vector<std::string> brainTreeTypes();

// The data table row a brain type's numbers are tuned in (the Brain tab shows its cells to edit).
struct BrainTuning {
    std::string table, row;
};
void setBrainTuning(const std::string& type, BrainTuning tuning);
const BrainTuning* brainTuning(std::string_view type);

// ---- Node edits (the table brain_nodes) ----

inline constexpr const char* kBrainNodesTable = "brain_nodes";

struct NodeEdit {
    bool enabled = true; // off: never tried
    int order = -1;      // its place among its siblings (-1: as written in C++)
    bool operator==(const NodeEdit&) const = default;
};

std::string brainNodeId(std::string_view type, std::string_view path); // "ai: base needs > repair"
// The node's edit as the table has it now (tweaks applied); the default when it has no row.
NodeEdit brainNodeEdit(std::string_view type, std::string_view path);
// Sets the node's edit as cell tweaks (its row is added to the CSV first when it has none).
bool setBrainNodeEdit(Scene& scene, std::string_view type, std::string_view path, const NodeEdit& edit, std::string* why = nullptr);
// The children of `parent` (-1: the roots) as indices into brainTree(type), in the order the walk
// tries them (the node edits' order).
std::vector<int> brainNodeChildren(std::string_view type, int parent);
// Moves a node one place among its siblings (-1 up, +1 down), writing every sibling's order.
bool moveBrainNode(Scene& scene, std::string_view type, std::string_view path, int step, std::string* why = nullptr);
// Puts the node back as written (its tweaks reverted, the row set to the defaults).
bool resetBrainNode(Scene& scene, std::string_view type, std::string_view path, std::string* why = nullptr);
// Moves whenever the edits may have changed (the table's version): trees re-read theirs then.
std::uint64_t brainNodeEditsVersion();
// The node edits not saved yet (cell tweaks of brain_nodes).
int unsavedBrainNodeEdits();
// Bakes them into brain_nodes.csv / drops them.
bool saveBrainNodeEdits(std::string& message);
void revertBrainNodeEdits();

// ---- Tracking and think records ----

enum class NodeResult : std::uint8_t {
    NotReached, // the walk ended before it
    Off,        // switched off (a node edit)
    Failed,     // its test failed
    Passed,     // its test passed, but none of its children did: the walk went on past it
    Taken,      // on the path
};
const char* nodeResultName(NodeResult r);

struct ThinkRecord {
    std::uint64_t index = 0; // counts the tracked agent's records from 1
    float time = 0.0f;       // seconds of brain time since tracking began
    std::string state;       // the brain's state after the think
    std::string path, leaf;  // the tree's choice ("" for a brain without a tree)
    std::vector<NodeResult> walk; // per node of the tree (brainTree), walk order
    std::vector<std::pair<std::string, std::string>> fields; // what it knew (recordField)
    Blackboard board;
    bool changed = false; // the leaf (or the state, without a tree) differs from the record before
};

inline constexpr std::size_t kMaxRecords = 300;

// Tracks `e` (kNoEntity: nobody); the records start again.
void trackBrain(EntityId e);
EntityId trackedBrain();
const std::deque<ThinkRecord>& brainRecords();

// During a brain's tick (the controller "brain" opens and closes it):
void beginThink(EntityId agent);
void endThink(const Brain& brain, float dt);
// True while the tracked agent's brain runs: record what it knows.
bool thinkRecording();
void recordField(std::string name, std::string value);
// Every field of a reflected struct, as text.
void recordFields(const TypeInfo& type, const void* object);
void recordWalk(std::string path, std::string leaf, std::vector<NodeResult> walk);

// An entity in words, for records: "zombie_grunt #12", "#12", "-" for none.
std::string brainEntityText(const Registry& reg, EntityId e);

// Console brain_track / brain_trace / brain_tree / brain_node, watches brain_tracked and
// brain_records (MCP sees what the tab shows). From registerSceneCommands.
void registerBrainTraceCommands(std::function<Scene*()> source);

} // namespace dangine
