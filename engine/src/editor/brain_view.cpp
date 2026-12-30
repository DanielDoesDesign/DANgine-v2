// The editor's brain panels (dangine/editor/brain_view.h): the studio's Brain tab and Quick Edit's
// Brain panel, over the tracked agent's think records (dangine/ai/brain_trace.h).
#include <dangine/editor/brain_view.h>

#include <dangine/ai/brain.h>
#include <dangine/ai/brain_trace.h>
#include <dangine/data_tables.h>
#include <dangine/editor/editor.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>
#include <dangine/tweaks.h>

#include <imgui.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <functional>
#include <string>
#include <vector>

namespace dangine {

namespace {

struct ViewState {
    bool live = true;          // show the newest record
    std::uint64_t shown = 0;   // else this record (its index)
    int picked = -1;           // the node picked in the tree
    std::string pickedType;    // of this brain type
    std::string status;        // the last edit's outcome
    std::string filter;        // the Agents panel's
    std::string activeKey;     // a tuning field being dragged: its column
    float activeFloat = 0.0f;
    int activeInt = 0;
};
ViewState& view() {
    static ViewState v;
    return v;
}

Brain* trackedBrainOf(Scene* scene) {
    const EntityId e = trackedBrain();
    return scene && e != kNoEntity && scene->registry.alive(e) ? scene->registry.get<Brain>(e) : nullptr;
}

// The colours of a node's result (old school: flat fills, a bright border on the chosen leaf).
ImU32 resultFill(NodeResult r) {
    switch (r) {
    case NodeResult::Taken: return IM_COL32(52, 140, 70, 255);
    case NodeResult::Failed: return IM_COL32(130, 48, 48, 255);
    case NodeResult::Passed: return IM_COL32(140, 108, 36, 255);
    case NodeResult::Off: return IM_COL32(30, 30, 34, 255);
    default: return ImGui::GetColorU32(ImGuiCol_FrameBg);
    }
}

const char* resultWords(NodeResult r) {
    switch (r) {
    case NodeResult::Taken: return "taken";
    case NodeResult::Failed: return "its test failed";
    case NodeResult::Passed: return "its test passed, but none of its children did";
    case NodeResult::Off: return "switched off";
    default: return "not reached";
    }
}

float parseFloat(const std::string& s, float fallback) {
    float v = fallback;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}
int parseInt(const std::string& s, int fallback) {
    int v = fallback;
    std::from_chars(s.data(), s.data() + s.size(), v);
    return v;
}

const Tweak* cellTweakOf(std::string_view table, std::string_view row, std::string_view column) {
    for (const Tweak& tw : tweaks())
        if (tw.scope == Tweak::Scope::Cell && tw.table == table && tw.row == row && tw.column == column) return &tw;
    return nullptr;
}

bool& inPlayFlag() {
    static bool on = [] {
        const nlohmann::json j = editorSettingsEntry("brain_in_play");
        return !j.is_boolean() || j.get<bool>();
    }();
    return on;
}

} // namespace

bool brainPanelInPlay() { return inPlayFlag(); }
void setBrainPanelInPlay(bool on) {
    inPlayFlag() = on;
    setEditorSettingsEntry("brain_in_play", on);
}

const ThinkRecord* shownThinkRecord() {
    const auto& recs = brainRecords();
    if (recs.empty()) return nullptr;
    if (view().live) return &recs.back();
    for (const ThinkRecord& r : recs)
        if (r.index >= view().shown) return &r;
    return &recs.back();
}

// ---- Agents ----

void brainAgentsPanel(Scene* scene) {
    if (!scene) return ImGui::TextDisabled("No level.");
    ViewState& v = view();
    const EntityId tracked = trackedBrain();
    ImGui::Text("Tracking: %s", tracked == kNoEntity ? "nobody" : brainEntityText(scene->registry, tracked).c_str());
    if (tracked != kNoEntity) {
        ImGui::SameLine();
        if (ImGui::SmallButton("Stop")) trackBrain(kNoEntity);
    }
    char buf[64];
    std::snprintf(buf, sizeof buf, "%s", v.filter.c_str());
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##brain_filter", "filter: name or brain", buf, sizeof buf)) v.filter = buf;

    struct Row {
        EntityId e;
        std::string name, type, state, decision;
    };
    std::vector<Row> rows;
    scene->registry.each<Brain>([&](EntityId e, Brain& b) {
        Row r{e, brainEntityText(scene->registry, e), b.type, b.state, b.decision};
        if (!v.filter.empty() && r.name.find(v.filter) == std::string::npos && r.type.find(v.filter) == std::string::npos) return;
        rows.push_back(std::move(r));
    });
    std::ranges::sort(rows, [](const Row& a, const Row& b) { return a.type != b.type ? a.type < b.type : a.e < b.e; });
    if (rows.empty()) return ImGui::TextDisabled("No agent with a brain here.");
    if (!ImGui::BeginTable("##brain_agents", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Agent");
    ImGui::TableSetupColumn("Brain");
    ImGui::TableSetupColumn("Doing");
    ImGui::TableHeadersRow();
    for (const Row& r : rows) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::PushID(static_cast<int>(r.e));
        if (ImGui::Selectable(r.name.c_str(), r.e == tracked, ImGuiSelectableFlags_SpanAllColumns)) trackBrain(r.e), v.live = true;
        ImGui::SetItemTooltip("Track it: its thinking shows in the Tree, Knowledge and Timeline");
        ImGui::PopID();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(r.type.c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted((r.decision.empty() ? r.state : r.decision).c_str());
    }
    ImGui::EndTable();
}

// ---- Tree ----

namespace {

// A brain without a tree: the states its records went through, the shown one lit.
void statesView(const Brain& b) {
    ImGui::TextDisabled("The %s brain has no decision tree: its states as it went through them.", b.type.c_str());
    std::vector<std::string> states;
    for (const ThinkRecord& r : brainRecords())
        if (std::ranges::find(states, r.state) == states.end()) states.push_back(r.state);
    const ThinkRecord* shown = shownThinkRecord();
    for (std::size_t i = 0; i < states.size(); ++i) {
        if (i) ImGui::SameLine();
        const bool on = shown && shown->state == states[i];
        ImGui::PushStyleColor(ImGuiCol_Button, on ? resultFill(NodeResult::Taken) : ImGui::GetColorU32(ImGuiCol_FrameBg));
        ImGui::Button(states[i].empty() ? "(none)" : states[i].c_str());
        ImGui::PopStyleColor();
    }
}

void nodeEditor(Scene& scene, const std::string& type, const std::vector<TreeNodeInfo>& nodes, const ThinkRecord* rec) {
    ViewState& v = view();
    ImGui::Separator();
    if (v.pickedType == type && v.picked >= 0 && v.picked < static_cast<int>(nodes.size())) {
        const TreeNodeInfo& n = nodes[static_cast<std::size_t>(v.picked)];
        ImGui::Text("%s", n.path.c_str());
        ImGui::TextDisabled("Test: %s", n.why.empty() ? "none (always taken)" : n.why.c_str());
        if (rec && static_cast<std::size_t>(v.picked) < rec->walk.size())
            ImGui::TextDisabled("At think #%llu: %s", static_cast<unsigned long long>(rec->index), resultWords(rec->walk[static_cast<std::size_t>(v.picked)]));
        NodeEdit e = brainNodeEdit(type, n.path);
        bool on = e.enabled;
        if (ImGui::Checkbox("On", &on)) {
            e.enabled = on;
            if (!setBrainNodeEdit(scene, type, n.path, e, &v.status)) v.status = "failed: " + v.status;
            else v.status = std::format("{} switched {}", n.name, on ? "on" : "off");
        }
        ImGui::SetItemTooltip("Off: the walk never tries it (nor what is under it)");
        ImGui::SameLine();
        if (ImGui::ArrowButton("##node_up", ImGuiDir_Up)) moveBrainNode(scene, type, n.path, -1, &v.status);
        ImGui::SetItemTooltip("Tried one place earlier among its siblings");
        ImGui::SameLine();
        if (ImGui::ArrowButton("##node_down", ImGuiDir_Down)) moveBrainNode(scene, type, n.path, 1, &v.status);
        ImGui::SetItemTooltip("Tried one place later among its siblings");
        ImGui::SameLine();
        if (ImGui::Button("Reset")) resetBrainNode(scene, type, n.path, &v.status);
        ImGui::SetItemTooltip("Back as written in C++: on, in its place");
    } else {
        ImGui::TextDisabled("Click a node to switch it off or move it.");
    }
    const int unsaved = unsavedBrainNodeEdits();
    ImGui::BeginDisabled(unsaved == 0);
    if (ImGui::Button(std::format("Save edits ({})", unsaved).c_str())) {
        std::string message;
        saveBrainNodeEdits(message);
        v.status = message;
    }
    ImGui::SetItemTooltip("Bake the node edits into %s.csv (until then each is a tweak)", kBrainNodesTable);
    ImGui::SameLine();
    if (ImGui::Button("Revert edits")) revertBrainNodeEdits(), v.status = "node edits reverted";
    ImGui::EndDisabled();
    if (!v.status.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", v.status.c_str());
    }
}

} // namespace

void brainTreePanel(Scene* scene, bool edit) {
    const Brain* b = trackedBrainOf(scene);
    if (!b) return ImGui::TextDisabled("Track an agent: pick one in Agents (or Track in Quick Edit's Brain panel).");
    const ThinkRecord* rec = shownThinkRecord();
    const std::vector<TreeNodeInfo>* nodesPtr = brainTree(b->type);
    if (!nodesPtr) return statesView(*b);
    const std::vector<TreeNodeInfo>& nodes = *nodesPtr;
    ViewState& v = view();
    if (rec) ImGui::Text("Think #%llu at %.2f s: %s", static_cast<unsigned long long>(rec->index), rec->time, rec->path.empty() ? "(no leaf reached)" : rec->path.c_str());
    else ImGui::TextDisabled("No thinks yet: the game runs in play, or with Run in the Timeline.");

    // Left to right: a column per depth, a row per leaf, a branch level with the middle of its children.
    const ImGuiStyle& style = ImGui::GetStyle();
    const float pad = style.FramePadding.x * 2.0f, rowH = ImGui::GetFrameHeight() * 1.35f, gap = ImGui::GetFontSize() * 2.0f;
    std::vector<float> colW;
    for (const TreeNodeInfo& n : nodes) {
        if (static_cast<int>(colW.size()) <= n.depth) colW.resize(static_cast<std::size_t>(n.depth) + 1, 0.0f);
        colW[static_cast<std::size_t>(n.depth)] = std::max(colW[static_cast<std::size_t>(n.depth)], ImGui::CalcTextSize(n.name.c_str()).x + pad);
    }
    std::vector<float> colX(colW.size(), 0.0f);
    for (std::size_t d = 1; d < colW.size(); ++d) colX[d] = colX[d - 1] + colW[d - 1] + gap;
    std::vector<float> rowY(nodes.size(), 0.0f);
    float rows = 0.0f;
    const std::function<float(int)> place = [&](int parent) -> float { // returns the middle of the children placed
        const std::vector<int> kids = brainNodeChildren(b->type, parent);
        float first = 0.0f, last = 0.0f;
        for (std::size_t k = 0; k < kids.size(); ++k) {
            const int i = kids[k];
            const float y = nodes[static_cast<std::size_t>(i)].leaf ? rows++ : place(i);
            rowY[static_cast<std::size_t>(i)] = y;
            if (k == 0) first = y;
            last = y;
        }
        return (first + last) * 0.5f;
    };
    place(-1);
    const float width = colW.empty() ? 0.0f : colX.back() + colW.back();
    const float height = rows * rowH;

    const float editH = edit ? ImGui::GetFrameHeightWithSpacing() * 4.5f : 0.0f;
    ImGui::BeginChild("##brain_graph", ImVec2(0.0f, -editH), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const auto box = [&](int i) {
        const TreeNodeInfo& n = nodes[static_cast<std::size_t>(i)];
        const ImVec2 min(origin.x + colX[static_cast<std::size_t>(n.depth)], origin.y + rowY[static_cast<std::size_t>(i)] * rowH);
        return std::pair{min, ImVec2(min.x + ImGui::CalcTextSize(n.name.c_str()).x + pad, min.y + ImGui::GetFrameHeight())};
    };
    const auto resultOf = [&](int i) {
        if (rec && static_cast<std::size_t>(i) < rec->walk.size()) return rec->walk[static_cast<std::size_t>(i)];
        return brainNodeEdit(b->type, nodes[static_cast<std::size_t>(i)].path).enabled ? NodeResult::NotReached : NodeResult::Off;
    };
    // The links first: an elbow from the parent's right side to the child's left.
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i) {
        const TreeNodeInfo& n = nodes[static_cast<std::size_t>(i)];
        if (n.parent < 0) continue;
        const auto [pmin, pmax] = box(n.parent);
        const auto [cmin, cmax] = box(i);
        const float py = (pmin.y + pmax.y) * 0.5f, cy = (cmin.y + cmax.y) * 0.5f, mx = cmin.x - gap * 0.5f;
        const bool taken = resultOf(i) == NodeResult::Taken;
        const ImU32 col = taken ? resultFill(NodeResult::Taken) : ImGui::GetColorU32(ImGuiCol_Border);
        const float thick = taken ? 2.5f : 1.0f;
        dl->AddLine(ImVec2(pmax.x, py), ImVec2(mx, py), col, thick);
        dl->AddLine(ImVec2(mx, py), ImVec2(mx, cy), col, thick);
        dl->AddLine(ImVec2(mx, cy), ImVec2(cmin.x, cy), col, thick);
    }
    for (int i = 0; i < static_cast<int>(nodes.size()); ++i) {
        const TreeNodeInfo& n = nodes[static_cast<std::size_t>(i)];
        const auto [min, max] = box(i);
        const NodeResult r = resultOf(i);
        const NodeEdit e = brainNodeEdit(b->type, n.path);
        dl->AddRectFilled(min, max, resultFill(r), 3.0f);
        const bool chosen = rec && n.leaf && r == NodeResult::Taken;
        const bool picked = v.pickedType == b->type && v.picked == i;
        if (chosen || picked) dl->AddRect(min, max, chosen ? IM_COL32(255, 255, 255, 255) : ImGui::GetColorU32(ImGuiCol_CheckMark), 3.0f, 0, 2.0f);
        else dl->AddRect(min, max, ImGui::GetColorU32(ImGuiCol_Border), 3.0f);
        dl->AddText(ImVec2(min.x + pad * 0.5f, min.y + style.FramePadding.y), ImGui::GetColorU32(e.enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled), n.name.c_str());
        if (!e.enabled) dl->AddLine(ImVec2(min.x + 2.0f, (min.y + max.y) * 0.5f), ImVec2(max.x - 2.0f, (min.y + max.y) * 0.5f), ImGui::GetColorU32(ImGuiCol_TextDisabled));
        ImGui::SetCursorScreenPos(min);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##node", ImVec2(max.x - min.x, max.y - min.y))) v.picked = i, v.pickedType = b->type;
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            ImGui::TextUnformatted(n.path.c_str());
            ImGui::TextDisabled("Test: %s", n.why.empty() ? "none (always taken)" : n.why.c_str());
            ImGui::Text("%s", rec ? resultWords(r) : "no think yet");
            if (!e.enabled) ImGui::TextDisabled("Switched off (node edit)");
            if (e.order >= 0) ImGui::TextDisabled("Moved: place %d among its siblings", e.order + 1);
            ImGui::EndTooltip();
        }
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(width + gap, height));
    ImGui::EndChild();
    if (edit && scene) nodeEditor(*scene, b->type, nodes, rec);
}

// ---- Knowledge ----

void brainKnowledgePanel(Scene* scene) {
    const Brain* b = trackedBrainOf(scene);
    if (!b) return ImGui::TextDisabled("Track an agent to see what it knows.");
    const ThinkRecord* rec = shownThinkRecord();
    const auto pairs = [](const char* id, const std::vector<std::pair<std::string, std::string>>& rows) {
        if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) return;
        for (const auto& [name, value] : rows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%s", name.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(value.c_str());
        }
        ImGui::EndTable();
    };
    if (rec) {
        ImGui::SeparatorText(std::format("What it knew (think #{})", rec->index).c_str());
        if (rec->fields.empty()) ImGui::TextDisabled("Its brain records nothing it knows.");
        else pairs("##brain_fields", rec->fields);
        ImGui::SeparatorText("Blackboard");
        pairs("##brain_board", {{"target", brainEntityText(scene->registry, rec->board.target)},
                                {"goal", rec->board.hasGoal ? std::format("({:.1f}, {:.1f}, {:.1f})", rec->board.goal.x, rec->board.goal.y, rec->board.goal.z) : "-"},
                                {"state", rec->state}});
    }
    ImGui::SeparatorText("Its brain now");
    pairs("##brain_now", {{"type", b->type}, {"state", b->state}, {"in it for", std::format("{:.1f} s", b->stateTime)}, {"decision", b->decision.empty() ? "-" : b->decision}});
}

// ---- Tuning ----

void brainTuningPanel(Scene* scene) {
    const Brain* b = trackedBrainOf(scene);
    if (!b) return ImGui::TextDisabled("Track an agent to tune its brain.");
    const BrainTuning* tuning = brainTuning(b->type);
    if (!tuning) return ImGui::TextDisabled("The %s brain has no tuning table.", b->type.c_str());
    DataTable* t = dataTable(tuning->table);
    const int row = t ? t->findRow(tuning->row) : -1;
    if (row < 0) return ImGui::TextDisabled("No row %s in %s.csv.", tuning->row.c_str(), tuning->table.c_str());
    ViewState& v = view();
    const TypeInfo* type = tableType(tuning->table);
    ImGui::TextDisabled("%s.csv, row %s: each change a tweak until saved", tuning->table.c_str(), tuning->row.c_str());
    const auto commit = [&](const std::string& column, const std::string& text) {
        Tweak tw;
        tw.scope = Tweak::Scope::Cell, tw.table = tuning->table, tw.row = tuning->row, tw.column = column, tw.value = text;
        if (!setTweak(*scene, std::move(tw), &v.status)) v.status = "failed: " + v.status;
    };
    int tweaked = 0;
    for (int c = 1; c < t->columnCount(); ++c) {
        const std::string column = t->columnName(c);
        const std::string text = t->cell(row, c);
        const FieldInfo* f = type ? type->field(column) : nullptr;
        const std::string label = std::format("{}##{}", f ? f->label : column, column);
        const Tweak* tw = cellTweakOf(tuning->table, tuning->row, column);
        tweaked += tw != nullptr;
        if (tw) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_CheckMark));
        if (f && f->type == FieldType::Float) {
            float x = v.activeKey == column ? v.activeFloat : parseFloat(text, 0.0f);
            const float speed = f->max > f->min ? (f->max - f->min) / 400.0f : 0.01f;
            if (ImGui::DragFloat(label.c_str(), &x, speed, f->min, f->max, "%.3g")) v.activeKey = column, v.activeFloat = x;
            if (ImGui::IsItemDeactivatedAfterEdit()) commit(column, DataTable::formatFloat(v.activeFloat)), v.activeKey.clear();
        } else if (f && f->type == FieldType::Int) {
            int x = v.activeKey == column ? v.activeInt : parseInt(text, 0);
            if (ImGui::DragInt(label.c_str(), &x, 0.1f, static_cast<int>(f->min), static_cast<int>(f->max))) v.activeKey = column, v.activeInt = x;
            if (ImGui::IsItemDeactivatedAfterEdit()) commit(column, std::to_string(v.activeInt)), v.activeKey.clear();
        } else if (f && f->type == FieldType::Bool) {
            bool x = t->getBool(row, column);
            if (ImGui::Checkbox(label.c_str(), &x)) commit(column, x ? "1" : "0");
        } else {
            char buf[128];
            std::snprintf(buf, sizeof buf, "%s", text.c_str());
            if (ImGui::InputText(label.c_str(), buf, sizeof buf, ImGuiInputTextFlags_EnterReturnsTrue)) commit(column, buf);
        }
        if (tw) ImGui::PopStyleColor();
        if (tw) ImGui::SetItemTooltip("Tweaked: was %s. Right click to revert.", tw->was.is_string() ? tw->was.get<std::string>().c_str() : "?");
        if (tw && ImGui::BeginPopupContextItem(column.c_str())) {
            if (ImGui::MenuItem("Revert")) revertTweak(*scene, tw->key());
            ImGui::EndPopup();
        }
    }
    ImGui::BeginDisabled(tweaked == 0);
    if (ImGui::Button(std::format("Save tuning ({})", tweaked).c_str())) {
        std::string message;
        if (saveDataTable(tuning->table, message)) clearTableTweaks(tuning->table, false);
        v.status = message;
    }
    ImGui::SetItemTooltip("Bake the tweaked numbers into %s.csv", tuning->table.c_str());
    ImGui::SameLine();
    if (ImGui::Button("Revert tuning")) {
        clearTableTweaks(tuning->table, true);
        std::string message;
        reloadDataTable(tuning->table, message);
    }
    ImGui::EndDisabled();
}

// ---- Timeline ----

void brainTimelinePanel(bool& running, bool& step, bool canRun) {
    ViewState& v = view();
    const auto& recs = brainRecords();
    ImGui::BeginDisabled(!canRun);
    if (ImGui::Button(running ? "Pause" : "Run")) running = !running;
    ImGui::SetItemTooltip("The game runs under the studio while this tab shows");
    ImGui::SameLine();
    if (ImGui::Button("Think >")) step = true, v.live = true;
    ImGui::SetItemTooltip("Run until the tracked agent thinks once more");
    ImGui::EndDisabled();
    ImGui::SameLine();
    const ThinkRecord* shown = shownThinkRecord();
    const auto showAt = [&](std::size_t i) {
        v.live = i + 1 >= recs.size();
        v.shown = recs[i].index;
    };
    std::size_t at = 0;
    for (std::size_t i = 0; i < recs.size(); ++i)
        if (shown && recs[i].index == shown->index) at = i;
    ImGui::BeginDisabled(recs.empty());
    if (ImGui::ArrowButton("##rec_prev", ImGuiDir_Left) && at > 0) showAt(at - 1);
    ImGui::SetItemTooltip("The think before");
    ImGui::SameLine();
    if (ImGui::ArrowButton("##rec_next", ImGuiDir_Right) && at + 1 < recs.size()) showAt(at + 1);
    ImGui::SetItemTooltip("The think after");
    ImGui::SameLine();
    ImGui::Checkbox("Live", &v.live);
    ImGui::SetItemTooltip("Follow the newest think");
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (recs.empty()) ImGui::TextDisabled("no thinks yet");
    else ImGui::TextDisabled("think %llu, %zu kept (%llu to %llu)", static_cast<unsigned long long>(shown->index), recs.size(),
                             static_cast<unsigned long long>(recs.front().index), static_cast<unsigned long long>(recs.back().index));
    if (!canRun) {
        ImGui::SameLine();
        ImGui::TextDisabled("(Run: open the studio from play, F10, so the game waits under it)");
    }

    // The strip: a tick per record, tall where the decision changed, the shown one marked.
    const ImVec2 min = ImGui::GetCursorScreenPos();
    const float w = std::max(ImGui::GetContentRegionAvail().x, 10.0f), h = ImGui::GetFrameHeight() * 1.6f;
    ImGui::InvisibleButton("##brain_strip", ImVec2(w, h));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 max(min.x + w, min.y + h);
    dl->AddRectFilled(min, max, ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);
    if (recs.empty()) return;
    const float span = static_cast<float>(kMaxRecords - 1);
    const auto xOf = [&](std::size_t i) { return min.x + 4.0f + (w - 8.0f) * static_cast<float>(i) / span; };
    for (std::size_t i = 0; i < recs.size(); ++i) {
        const float x = xOf(i);
        const bool changed = recs[i].changed;
        dl->AddLine(ImVec2(x, changed ? min.y + 3.0f : min.y + h * 0.55f), ImVec2(x, max.y - 3.0f),
                    changed ? IM_COL32(230, 200, 90, 255) : ImGui::GetColorU32(ImGuiCol_TextDisabled), changed ? 2.0f : 1.0f);
    }
    const float sx = xOf(at);
    dl->AddRectFilled(ImVec2(sx - 3.0f, min.y), ImVec2(sx + 3.0f, max.y), IM_COL32(255, 255, 255, 160), 2.0f);
    const auto nearest = [&](float mx) {
        const float f = (mx - min.x - 4.0f) / std::max(w - 8.0f, 1.0f) * span;
        return static_cast<std::size_t>(std::clamp(f + 0.5f, 0.0f, static_cast<float>(recs.size() - 1)));
    };
    if (ImGui::IsItemActive()) showAt(nearest(ImGui::GetIO().MousePos.x));
    if (ImGui::IsItemHovered()) {
        const ThinkRecord& r = recs[nearest(ImGui::GetIO().MousePos.x)];
        ImGui::SetTooltip("#%llu at %.2f s\n%s%s", static_cast<unsigned long long>(r.index), r.time, r.path.empty() ? r.state.c_str() : r.path.c_str(),
                          r.changed ? "\n(a new decision)" : "");
    }
}

// ---- Quick Edit ----

void brainQuickPanel(Scene* scene, EntityId selected) {
    if (!scene) return ImGui::TextDisabled("No level.");
    const EntityId tracked = trackedBrain();
    if (selected != kNoEntity && scene->registry.has<Brain>(selected) && selected != tracked) {
        if (ImGui::Button(std::format("Track {}", brainEntityText(scene->registry, selected)).c_str())) trackBrain(selected), view().live = true;
    } else if (selected == kNoEntity && tracked == kNoEntity) {
        ImGui::TextDisabled("Select an agent, then Track it.");
    } else if (selected != kNoEntity && !scene->registry.has<Brain>(selected) && tracked == kNoEntity) {
        ImGui::TextDisabled("The selection has no brain.");
    }
    if (tracked == kNoEntity) return;
    const Brain* b = trackedBrainOf(scene);
    ImGui::Text("%s", brainEntityText(scene->registry, tracked).c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Stop")) return trackBrain(kNoEntity);
    if (!b) return ImGui::TextDisabled("Gone (dead, or the level changed).");
    bool inPlay = brainPanelInPlay();
    if (ImGui::Checkbox("Show in play", &inPlay)) setBrainPanelInPlay(inPlay);
    ImGui::SetItemTooltip("The game only runs in play: keep this panel up there to watch it think");
    ImGui::TextDisabled("%s brain, %s for %.1f s", b->type.c_str(), b->state.c_str(), b->stateTime);
    const ThinkRecord* rec = brainRecords().empty() ? nullptr : &brainRecords().back();
    if (!rec) return ImGui::TextDisabled("No thinks yet: play on.");
    ImGui::TextWrapped("%s", rec->path.empty() ? rec->state.c_str() : rec->path.c_str());
    if (!rec->leaf.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, resultFill(NodeResult::Taken));
        ImGui::Text("> %s", rec->leaf.c_str());
        ImGui::PopStyleColor();
    }
    if (!rec->fields.empty() && ImGui::CollapsingHeader("What it knew", ImGuiTreeNodeFlags_DefaultOpen))
        for (const auto& [name, value] : rec->fields) {
            ImGui::TextDisabled("%s", name.c_str());
            ImGui::SameLine();
            ImGui::TextUnformatted(value.c_str());
        }
    ImGui::TextDisabled("The studio's Brain tab shows its tree and timeline.");
}

} // namespace dangine
