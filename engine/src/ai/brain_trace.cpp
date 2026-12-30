// Seeing a brain think, and editing its tree (dangine/ai/brain_trace.h).
#include <dangine/ai/brain_trace.h>

#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/data_tables.h>
#include <dangine/devtools.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>
#include <dangine/tweaks.h>

#include <algorithm>
#include <format>
#include <map>

namespace dangine {

namespace {

std::map<std::string, std::vector<TreeNodeInfo>, std::less<>>& trees() {
    static std::map<std::string, std::vector<TreeNodeInfo>, std::less<>> m;
    return m;
}
std::map<std::string, BrainTuning, std::less<>>& tunings() {
    static std::map<std::string, BrainTuning, std::less<>> m;
    return m;
}

// The tracked agent and what it did.
struct Tracking {
    EntityId agent = kNoEntity;
    std::deque<ThinkRecord> records;
    std::uint64_t count = 0;
    float time = 0.0f;
    // The think under way.
    bool open = false;
    ThinkRecord pending;
    bool walked = false;
};
Tracking& tracking() {
    static Tracking t;
    return t;
}

const char* kEnabled = "enabled";
const char* kOrder = "order";

// The node's row in brain_nodes.csv, added to the file (and the store reloaded) when missing.
bool ensureRow(const std::string& id, std::string* why) {
    const auto fail = [&](std::string m) { if (why) *why = std::move(m); return false; };
    DataTable* t = dataTable(kBrainNodesTable);
    if (t && t->findRow(id) >= 0 && t->findColumn(kEnabled) >= 0 && t->findColumn(kOrder) >= 0) return true;
    // The file as it is on disk (not the store: its cell tweaks stay tweaks), with the row added.
    DataTable file;
    std::string error, message;
    if (!t || !file.load(dataTablePath(kBrainNodesTable).string(), error)) file.parse("id,enabled,order\n", error);
    file.addColumn(kEnabled, "1");
    file.addColumn(kOrder);
    if (file.findRow(id) < 0) file.setCell(file.addRow(id), file.findColumn(kEnabled), "1");
    if (!writeDataTable(kBrainNodesTable, file, message)) return fail(message);
    if (!reloadDataTable(kBrainNodesTable, message)) return fail(message);
    return true;
}

// The tweak on a brain_nodes cell, or null.
const Tweak* cellTweak(const std::string& row, const char* column) {
    for (const Tweak& tw : tweaks())
        if (tw.scope == Tweak::Scope::Cell && tw.table == kBrainNodesTable && tw.row == row && tw.column == column) return &tw;
    return nullptr;
}

// The cell to `value`: a tweak, or the tweak reverted when the file already has it.
bool setCell(Scene& scene, const std::string& row, const char* column, const std::string& value, std::string* why) {
    const DataTable* t = dataTable(kBrainNodesTable);
    if (!t) return false;
    const int r = t->findRow(row), c = t->findColumn(column);
    if (r < 0 || c < 0) return false;
    if (const Tweak* tw = cellTweak(row, column); tw && tw->was.is_string() && tw->was.get<std::string>() == value)
        return revertTweak(scene, tw->key());
    if (t->cell(r, c) == value) return true;
    Tweak tw;
    tw.scope = Tweak::Scope::Cell, tw.table = kBrainNodesTable, tw.row = row, tw.column = column, tw.value = value;
    return setTweak(scene, std::move(tw), why);
}

// The effective order of the node's siblings (indices into the tree), the node's own place in it.
std::vector<int> siblingsInOrder(std::string_view type, const std::vector<TreeNodeInfo>& nodes, int parent) {
    std::vector<int> sib;
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i)
        if (nodes[static_cast<std::size_t>(i)].parent == parent) sib.push_back(i);
    std::vector<std::pair<int, int>> keyed; // (key, index)
    for (std::size_t n = 0; n < sib.size(); ++n) {
        const int o = brainNodeEdit(type, nodes[static_cast<std::size_t>(sib[n])].path).order;
        keyed.push_back({o < 0 ? static_cast<int>(n) : o, sib[n]});
    }
    std::stable_sort(keyed.begin(), keyed.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (std::size_t n = 0; n < keyed.size(); ++n) sib[n] = keyed[n].second;
    return sib;
}

} // namespace

// ---- Trees ----

void registerBrainTree(const std::string& type, std::vector<TreeNodeInfo> nodes) { trees()[type] = std::move(nodes); }
const std::vector<TreeNodeInfo>* brainTree(std::string_view type) {
    const auto it = trees().find(type);
    return it == trees().end() ? nullptr : &it->second;
}
std::vector<std::string> brainTreeTypes() {
    std::vector<std::string> out;
    for (const auto& [type, nodes] : trees()) out.push_back(type);
    return out;
}

void setBrainTuning(const std::string& type, BrainTuning tuning) { tunings()[type] = std::move(tuning); }
const BrainTuning* brainTuning(std::string_view type) {
    const auto it = tunings().find(type);
    return it == tunings().end() ? nullptr : &it->second;
}

// ---- Node edits ----

std::string brainNodeId(std::string_view type, std::string_view path) { return std::format("{}: {}", type, path); }

NodeEdit brainNodeEdit(std::string_view type, std::string_view path) {
    NodeEdit e;
    const DataTable* t = dataTable(kBrainNodesTable);
    const int row = t ? t->findRow(brainNodeId(type, path)) : -1;
    if (row < 0) return e;
    e.enabled = t->getBool(row, kEnabled, true);
    e.order = t->getInt(row, kOrder, -1);
    return e;
}

std::uint64_t brainNodeEditsVersion() {
    const DataTable* t = dataTable(kBrainNodesTable);
    return t ? t->version() + 1 : 0;
}

bool setBrainNodeEdit(Scene& scene, std::string_view type, std::string_view path, const NodeEdit& edit, std::string* why) {
    const std::string id = brainNodeId(type, path);
    if (!ensureRow(id, why)) return false;
    return setCell(scene, id, kEnabled, edit.enabled ? "1" : "0", why) &&
           setCell(scene, id, kOrder, edit.order < 0 ? std::string() : std::to_string(edit.order), why);
}

std::vector<int> brainNodeChildren(std::string_view type, int parent) {
    const std::vector<TreeNodeInfo>* nodes = brainTree(type);
    return nodes ? siblingsInOrder(type, *nodes, parent) : std::vector<int>{};
}

bool moveBrainNode(Scene& scene, std::string_view type, std::string_view path, int step, std::string* why) {
    const std::vector<TreeNodeInfo>* nodes = brainTree(type);
    if (!nodes) return why && (*why = std::format("no tree '{}'", type), false);
    const auto it = std::ranges::find_if(*nodes, [&](const TreeNodeInfo& n) { return n.path == path; });
    if (it == nodes->end()) return why && (*why = std::format("no node '{}' in '{}'", path, type), false);
    std::vector<int> sib = siblingsInOrder(type, *nodes, it->parent);
    const int self = static_cast<int>(it - nodes->begin());
    const auto at = std::ranges::find(sib, self) - sib.begin();
    const auto to = at + step;
    if (to < 0 || to >= static_cast<std::ptrdiff_t>(sib.size())) return true; // already first / last
    std::swap(sib[static_cast<std::size_t>(at)], sib[static_cast<std::size_t>(to)]);
    // Back in the written order: no order at all (the rows' orders cleared).
    bool written = true;
    for (std::size_t n = 0; n < sib.size(); ++n)
        if (n > 0 && sib[n] < sib[n - 1]) written = false;
    for (std::size_t n = 0; n < sib.size(); ++n) {
        const TreeNodeInfo& node = (*nodes)[static_cast<std::size_t>(sib[n])];
        NodeEdit e = brainNodeEdit(type, node.path);
        e.order = written ? -1 : static_cast<int>(n);
        if (e == brainNodeEdit(type, node.path)) continue;
        if (!setBrainNodeEdit(scene, type, node.path, e, why)) return false;
    }
    return true;
}

bool resetBrainNode(Scene& scene, std::string_view type, std::string_view path, std::string* why) {
    const DataTable* t = dataTable(kBrainNodesTable);
    if (!t || t->findRow(brainNodeId(type, path)) < 0) return true; // no row: as written already
    return setBrainNodeEdit(scene, type, path, NodeEdit{}, why);
}

int unsavedBrainNodeEdits() {
    int n = 0;
    for (const Tweak& tw : tweaks()) n += tw.scope == Tweak::Scope::Cell && tw.table == kBrainNodesTable;
    return n;
}

bool saveBrainNodeEdits(std::string& message) {
    if (!saveDataTable(kBrainNodesTable, message)) return false;
    clearTableTweaks(kBrainNodesTable, false);
    return true;
}

void revertBrainNodeEdits() {
    clearTableTweaks(kBrainNodesTable, true);
    std::string message;
    reloadDataTable(kBrainNodesTable, message);
}

// ---- Tracking ----

const char* nodeResultName(NodeResult r) {
    switch (r) {
    case NodeResult::Off: return "off";
    case NodeResult::Failed: return "failed";
    case NodeResult::Passed: return "passed";
    case NodeResult::Taken: return "taken";
    default: return "-";
    }
}

void trackBrain(EntityId e) {
    Tracking& t = tracking();
    if (t.agent == e) return;
    t = Tracking{};
    t.agent = e;
}
EntityId trackedBrain() { return tracking().agent; }
const std::deque<ThinkRecord>& brainRecords() { return tracking().records; }

void beginThink(EntityId agent) {
    Tracking& t = tracking();
    t.open = agent != kNoEntity && agent == t.agent;
    if (!t.open) return;
    t.pending = ThinkRecord{};
    t.walked = false;
}

void endThink(const Brain& brain, float dt) {
    Tracking& t = tracking();
    if (!t.open) return;
    t.open = false;
    t.time += dt;
    const ThinkRecord* last = t.records.empty() ? nullptr : &t.records.back();
    // A tree's think, what it knew, or (a brain without a tree) a new state.
    const bool stateMoved = !last || last->state != brain.state;
    if (!t.walked && t.pending.fields.empty() && !stateMoved) return;
    ThinkRecord r = std::move(t.pending);
    r.index = ++t.count;
    r.time = t.time;
    r.state = brain.state;
    r.board = brain.board;
    r.changed = !last || (t.walked ? last->leaf != r.leaf : stateMoved);
    t.records.push_back(std::move(r));
    while (t.records.size() > kMaxRecords) t.records.pop_front();
}

bool thinkRecording() { return tracking().open; }

void recordField(std::string name, std::string value) {
    if (Tracking& t = tracking(); t.open) t.pending.fields.emplace_back(std::move(name), std::move(value));
}

void recordFields(const TypeInfo& type, const void* object) {
    if (!tracking().open) return;
    for (const FieldInfo& f : type.fields) recordField(f.label, fieldToText(f, object));
}

void recordWalk(std::string path, std::string leaf, std::vector<NodeResult> walk) {
    Tracking& t = tracking();
    if (!t.open) return;
    t.pending.path = std::move(path);
    t.pending.leaf = std::move(leaf);
    t.pending.walk = std::move(walk);
    t.walked = true;
}

std::string brainEntityText(const Registry& reg, EntityId e) {
    if (e == kNoEntity) return "-";
    const Name* n = reg.alive(e) ? reg.get<Name>(e) : nullptr;
    return n && !n->kind.empty() ? std::format("{} #{}", n->kind, e) : std::format("#{}", e);
}

// ---- Console ----

void registerBrainTraceCommands(std::function<Scene*()> source) {
    Console& c = console();
    c.addCommand("brain_track", "brain_track [<entity>|none]: track an agent's brain (the studio's Brain tab and Quick Edit's Brain panel show it); shows the tracked one",
                 [source](const Console::Args& a, std::string& out) {
                     if (a.size() > 1) {
                         const EntityId e = a[1] == "none" ? kNoEntity : static_cast<EntityId>(std::strtoul(a[1].c_str(), nullptr, 10));
                         Scene* s = source();
                         if (e != kNoEntity && (!s || !s->registry.has<Brain>(e))) return void(out += std::format("no brain on {}\n", a[1]));
                         trackBrain(e);
                     }
                     const EntityId e = trackedBrain();
                     Scene* s = source();
                     const Brain* b = s && e != kNoEntity ? s->registry.get<Brain>(e) : nullptr;
                     out += e == kNoEntity ? "tracking nobody\n" : std::format("tracking {} (brain {}), {} records\n", s ? brainEntityText(s->registry, e) : std::to_string(e), b ? b->type : "gone", brainRecords().size());
                 });
    c.addCommand("brain_trace", "brain_trace [n] [walk] [fields]: the tracked agent's last n think records (5): time, state, the path its tree took; walk: every node's result; fields: what it knew",
                 [source](const Console::Args& a, std::string& out) {
                     std::size_t n = 5;
                     bool walk = false, fields = false;
                     for (std::size_t i = 1; i < a.size(); ++i) {
                         if (a[i] == "walk") walk = true;
                         else if (a[i] == "fields") fields = true;
                         else n = static_cast<std::size_t>(std::max(1, std::atoi(a[i].c_str())));
                     }
                     const auto& recs = brainRecords();
                     if (trackedBrain() == kNoEntity) return void(out += "tracking nobody (brain_track <entity>)\n");
                     if (recs.empty()) return void(out += "no records yet (the game must run)\n");
                     const std::vector<TreeNodeInfo>* nodes = nullptr;
                     if (Scene* s = source(); s)
                         if (const Brain* b = s->registry.get<Brain>(trackedBrain())) nodes = brainTree(b->type);
                     for (std::size_t i = recs.size() > n ? recs.size() - n : 0; i < recs.size(); ++i) {
                         const ThinkRecord& r = recs[i];
                         out += std::format("#{} {:.2f}s state '{}'{} {}\n", r.index, r.time, r.state, r.changed ? " *" : "", r.path.empty() ? "" : "path '" + r.path + "'");
                         if (walk && nodes)
                             for (std::size_t k = 0; k < r.walk.size() && k < nodes->size(); ++k)
                                 if (r.walk[k] != NodeResult::NotReached)
                                     out += std::format("    {:<{}}{} {}\n", "", (*nodes)[k].depth * 2, (*nodes)[k].name, nodeResultName(r.walk[k]));
                         if (fields)
                             for (const auto& [name, value] : r.fields) out += std::format("    {} = {}\n", name, value);
                     }
                 });
    c.addCommand("brain_tree", "brain_tree [type]: a brain type's decision tree with its node edits (off, order); no type: the types with a tree",
                 [](const Console::Args& a, std::string& out) {
                     if (a.size() < 2) {
                         for (const std::string& t : brainTreeTypes()) out += t + "\n";
                         return;
                     }
                     const std::vector<TreeNodeInfo>* nodes = brainTree(a[1]);
                     if (!nodes) return void(out += std::format("no tree '{}'\n", a[1]));
                     for (const TreeNodeInfo& n : *nodes) {
                         const NodeEdit e = brainNodeEdit(a[1], n.path);
                         out += std::format("{:<{}}{}{}{}{}\n", "", n.depth * 2, n.name, n.why.empty() ? "" : " (" + n.why + ")", e.enabled ? "" : " OFF",
                                            e.order < 0 ? "" : std::format(" order {}", e.order));
                     }
                     out += std::format("{} unsaved node edits\n", unsavedBrainNodeEdits());
                 });
    c.addCommand("brain_node", "brain_node <type> <on|off|up|down|reset> <path...> | brain_node save | brain_node revert: switch a branch of a decision tree off or on, move it among its siblings, put it back; save bakes the edits into brain_nodes.csv",
                 [source](const Console::Args& a, std::string& out) {
                     if (a.size() == 2 && a[1] == "save") {
                         std::string message;
                         saveBrainNodeEdits(message);
                         return void(out += message + "\n");
                     }
                     if (a.size() == 2 && a[1] == "revert") return revertBrainNodeEdits(), void(out += "node edits reverted\n");
                     if (a.size() < 4) return void(out += "usage: brain_node <type> <on|off|up|down|reset> <path...>\n");
                     Scene* s = source();
                     if (!s) return void(out += "no scene\n");
                     std::string path;
                     for (std::size_t i = 3; i < a.size(); ++i) path += (path.empty() ? "" : " ") + a[i];
                     const std::vector<TreeNodeInfo>* nodes = brainTree(a[1]);
                     if (!nodes || std::ranges::none_of(*nodes, [&](const TreeNodeInfo& n) { return n.path == path; }))
                         return void(out += std::format("no node '{}' in tree '{}'\n", path, a[1]));
                     std::string why;
                     bool ok = false;
                     const std::string& op = a[2];
                     if (op == "on" || op == "off") {
                         NodeEdit e = brainNodeEdit(a[1], path);
                         e.enabled = op == "on";
                         ok = setBrainNodeEdit(*s, a[1], path, e, &why);
                     } else if (op == "up" || op == "down") ok = moveBrainNode(*s, a[1], path, op == "up" ? -1 : 1, &why);
                     else if (op == "reset") ok = resetBrainNode(*s, a[1], path, &why);
                     else return void(out += "on, off, up, down or reset\n");
                     out += ok ? std::format("{} {}: {} unsaved node edits\n", op, path, unsavedBrainNodeEdits()) : std::format("failed: {}\n", why);
                 });
    watch("brain_tracked", [] { return static_cast<double>(trackedBrain()); }, "the agent whose brain is tracked (brain_track), 0 none");
    watch("brain_records", [] { return brainRecords().empty() ? 0.0 : static_cast<double>(brainRecords().back().index); }, "think records of the tracked brain so far");
}

} // namespace dangine
