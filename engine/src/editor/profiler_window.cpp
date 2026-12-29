#include <dangine/editor/profiler_window.h>

#include <dangine/cvar.h>
#include <dangine/editor/frames.h>
#include <dangine/devtools.h>
#include <dangine/profiler.h>
#include <dangine/rich_text.h>

#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace dangine {

namespace {

constexpr float kBudgetMs = 1000.0f / 60.0f;
constexpr float kZoneBudgetMs = 4.0f; // a zone's time: amber from 2 ms, red from 4
constexpr int kAverageFrames = 120;

CVar* g_window = nullptr;

// A zone's colour: one of a fixed palette, picked by its name, so a zone keeps its colour everywhere.
ImU32 zoneColour(const char* name) {
    static constexpr ImU32 kPalette[] = {
        IM_COL32(102, 194, 255, 255), IM_COL32(255, 140, 90, 255),  IM_COL32(120, 220, 120, 255), IM_COL32(230, 120, 220, 255),
        IM_COL32(255, 210, 80, 255),  IM_COL32(90, 220, 210, 255),  IM_COL32(180, 150, 255, 255), IM_COL32(255, 110, 130, 255),
        IM_COL32(170, 210, 90, 255),  IM_COL32(240, 170, 200, 255), IM_COL32(140, 180, 220, 255), IM_COL32(210, 180, 130, 255)};
    std::uint32_t h = 2166136261u; // FNV-1a
    for (const char* c = name; *c; ++c) h = (h ^ static_cast<std::uint8_t>(*c)) * 16777619u;
    return kPalette[h % (sizeof(kPalette) / sizeof(kPalette[0]))];
}

// A time's colour against the frame budget: green, amber, red.
std::string msColour(float ms, float budget) {
    return ms < budget * 0.5f ? "{#78dc78}" : ms < budget ? "{#ffd250}" : "{#ff6e82}";
}

constexpr ImU32 kWaitColour = IM_COL32(120, 120, 128, 255); // a wait zone (blocked, not working)

// A zone's name in rich text: its colour, bold for a game's zone, plain for the engine's; a wait
// zone grey; a worker's zones carry the worker's number, dim.
std::string zoneText(const char* text, const char* name, bool game, int thread, bool wait = false) {
    std::string out = thread ? std::format("{{dim}}w{} {{/}}", thread) : std::string();
    if (wait) return out + "{dim}" + text + "{/}";
    out += (game ? "{b}" : "") + richColour(zoneColour(name)) + text + "{/}" + (game ? "{/b}" : "");
    return out;
}
void zoneLabel(const char* text, const char* name, bool game, int thread, bool wait) { richText(zoneText(text, name, game, thread, wait)); }

// A time: coloured against a share of the frame (a zone's 2 ms is worth a look, a frame's 16 is fine);
// a wait's grey (not work to cut).
void msCell(float ms, float budget, bool wait = false) {
    richText((wait ? std::string("{dim}") : msColour(ms, budget)) + std::format("{:.3f}", ms) + "{/}");
}

// A share of the frame: a thin bar in the zone's colour behind the number.
void shareCell(float share, ImU32 colour) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x, h = ImGui::GetTextLineHeight();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(at.x, at.y + h * 0.15f), ImVec2(at.x + w * std::clamp(share, 0.0f, 1.0f), at.y + h * 0.85f), (colour & 0x00ffffff) | 0x60000000);
    ImGui::Text("%.0f%%", share * 100.0f);
}
std::optional<prof::Frame> g_held; // the clicked frame, kept while held
bool g_wasOpen = false;
CVar* g_refresh = nullptr; // prof_refresh: seconds between the numbers' updates

// What the window shows, refreshed every prof_refresh seconds (the profiler measures every frame).
struct Shown {
    double at = -1.0e9;
    int frames = 0;
    float avg = 0.0f, worst = 0.0f, fps = 0.0f, frameAvg = 0.0f;
    std::vector<prof::Stat> stats;
    std::vector<prof::Total> totals;
};
Shown g_shown;

void refresh() {
    const double now = ImGui::GetTime();
    if (now - g_shown.at < std::max(g_refresh ? g_refresh->asFloat() : 0.5f, 0.0f)) return;
    g_shown.at = now;
    const int n = prof::count();
    g_shown.frames = n;
    g_shown.avg = g_shown.worst = 0.0f;
    for (int i = 0; i < n; ++i) g_shown.avg += prof::frame(i).ms, g_shown.worst = std::max(g_shown.worst, prof::frame(i).ms);
    g_shown.avg /= static_cast<float>(std::max(1, n));
    g_shown.fps = static_cast<float>(readWatch("fps").value_or(0.0)); // the engine's, as r_fps and the status bar show it
    const int first = std::max(0, n - kAverageFrames);
    g_shown.frameAvg = 0.0f;
    for (int i = first; i < n; ++i) g_shown.frameAvg += prof::frame(i).ms;
    g_shown.frameAvg /= static_cast<float>(std::max(1, n - first));
    g_shown.stats = prof::stats(kAverageFrames);
    g_shown.totals = prof::totals(kAverageFrames);
}

// The graph's frames: the live ring, or a copy taken when the mouse came over the graph, so the
// bars stand still while one is picked.
std::vector<prof::Frame> g_still;
bool g_graphHovered = false;
int graphCount() { return g_graphHovered ? static_cast<int>(g_still.size()) : prof::count(); }
const prof::Frame& graphFrame(int i) { return g_graphHovered ? g_still[static_cast<std::size_t>(i)] : prof::frame(i); }

// The frame times, newest on the right; still while the mouse is over it; a click holds a frame.
void frameGraph() {
    const int n = graphCount();
    const float em = ImGui::GetFontSize();
    const ImVec2 size(ImGui::GetContentRegionAvail().x, em * 5.0f);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##frames", size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(at, ImVec2(at.x + size.x, at.y + size.y), IM_COL32(20, 20, 24, 255));
    float top = kBudgetMs * 2.0f;
    for (int i = 0; i < n; ++i) top = std::max(top, graphFrame(i).ms * 1.1f);
    const auto y = [&](float ms) { return at.y + size.y - size.y * std::min(ms / top, 1.0f); };
    const float barW = size.x / static_cast<float>(prof::kFrames);
    int hovered = -1;
    for (int i = 0; i < n; ++i) {
        const prof::Frame& f = graphFrame(i);
        const float x = at.x + size.x - barW * static_cast<float>(n - i);
        const bool held = g_held && g_held->index == f.index;
        const float w = std::max(barW - 1.0f, 1.0f);
        dl->AddRectFilled(ImVec2(x, y(f.ms)), ImVec2(x + w, at.y + size.y), IM_COL32(110, 110, 120, 255)); // time in no zone
        float stacked = 0.0f; // the top-level zones, stacked in their colours; their waits grey on top
        for (std::size_t k = 0; k < f.zones.size(); ++k) {
            const prof::Zone& z = f.zones[k];
            if (z.parent >= 0 || z.thread) continue;
            float waited = z.wait ? z.ms : 0.0f;
            for (const prof::Zone& c : f.zones)
                if (c.wait && c.parent == static_cast<int>(k)) waited += c.ms;
            const float work = std::max(z.ms - waited, 0.0f);
            dl->AddRectFilled(ImVec2(x, y(stacked + work)), ImVec2(x + w, y(stacked)), zoneColour(z.name));
            if (waited > 0.0f) dl->AddRectFilled(ImVec2(x, y(stacked + z.ms)), ImVec2(x + w, y(stacked + work)), IM_COL32(70, 70, 78, 255));
            stacked += z.ms;
        }
        if (held) dl->AddRect(ImVec2(x - 1.0f, y(f.ms) - 1.0f), ImVec2(x + w + 1.0f, at.y + size.y), IM_COL32(255, 255, 255, 255));
        if (ImGui::IsItemHovered() && ImGui::GetIO().MousePos.x >= x && ImGui::GetIO().MousePos.x < x + barW) hovered = i;
    }
    for (const float line : {kBudgetMs, kBudgetMs * 2.0f}) { // 60 fps, 30 fps
        dl->AddLine(ImVec2(at.x, y(line)), ImVec2(at.x + size.x, y(line)), IM_COL32(255, 255, 255, 60));
        dl->AddText(ImVec2(at.x + 3.0f, y(line) - em), IM_COL32(255, 255, 255, 110), line < kBudgetMs * 1.5f ? "16.7 ms" : "33.3 ms");
    }
    if (g_graphHovered) dl->AddText(ImVec2(at.x + size.x - em * 3.2f, at.y + 2.0f), IM_COL32(255, 255, 255, 140), "still");
    if (hovered >= 0) {
        const prof::Frame& f = graphFrame(hovered);
        ImGui::BeginTooltip();
        richText(std::format("{{b}}frame {}{{/b}}  ", f.index) + msColour(f.ms, kBudgetMs) + std::format("{:.2f} ms{{/}}", f.ms));
        for (const prof::Zone& z : f.zones)
            if (!z.thread && (z.parent < 0 || z.wait))
                richText((z.parent < 0 ? "  " : "    ") + zoneText(z.name, z.name, z.game, 0, z.wait) + std::format("  {:.2f} ms", z.ms));
        richText("{dim}click to hold it{/}");
        ImGui::EndTooltip();
        if (ImGui::IsItemClicked()) g_held = f;
    }
    const bool over = ImGui::IsItemHovered();
    if (over && !g_graphHovered) { // the mouse came over: keep these frames still
        g_still.clear();
        for (int i = 0; i < prof::count(); ++i) g_still.push_back(prof::frame(i));
    }
    if (!over) g_still.clear();
    g_graphHovered = over;
}

const char* leaf(const std::string& path) { return path.c_str() + (path.rfind('/') == std::string::npos ? 0 : path.rfind('/') + 1); }

constexpr ImGuiTableFlags kTable = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp |
                                   ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Sortable;

// The sort the table's headers ask for: column 0 is the order the zones ran in (the default); another
// column orders each zone's children by it (slowest first unless flipped). Returns {column, descending}.
std::pair<int, bool> sortSpec() {
    const ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs();
    if (!specs || specs->SpecsCount == 0) return {0, false};
    return {specs->Specs[0].ColumnIndex, specs->Specs[0].SortDirection == ImGuiSortDirection_Descending};
}

// Rows as a tree: each zone under the one it ran in, indented, so a parent sits above everything that
// made up its time; a branch folds by its arrow. Siblings in the order the headers ask (`key`, or as
// they ran when `key` is null). `parent(i)`: its parent row, or -1. `id(i)`: keeps a branch folded
// across refreshes. `name(i)` draws its name after the arrow, `cells(i)` the other columns.
void treeRows(int n, const std::function<int(int)>& parent, const std::function<float(int)>& key, bool descending,
              const std::function<std::string(int)>& id, const std::function<void(int)>& name, const std::function<void(int)>& cells) {
    std::vector<std::vector<int>> children(static_cast<std::size_t>(n) + 1); // the last: the top-level rows
    for (int i = 0; i < n; ++i) {
        const int up = parent(i);
        children[static_cast<std::size_t>(up >= 0 && up < n ? up : n)].push_back(i);
    }
    if (key)
        for (std::vector<int>& list : children)
            std::stable_sort(list.begin(), list.end(), [&](int a, int b) { return descending ? key(a) > key(b) : key(a) < key(b); });
    const auto emit = [&](auto&& self, int row) -> void {
        const bool branch = !children[static_cast<std::size_t>(row)].empty();
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_SpanAvailWidth |
                                         (branch ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_NoTreePushOnOpen);
        const bool open = ImGui::TreeNodeEx(id(row).c_str(), flags, "%s", "");
        ImGui::SameLine(0.0f, 0.0f);
        name(row);
        cells(row);
        if (branch && open) {
            for (const int c : children[static_cast<std::size_t>(row)]) self(self, c);
            ImGui::TreePop();
        }
    };
    for (const int top : children[static_cast<std::size_t>(n)]) emit(emit, top);
}

void averageTable() {
    if (!ImGui::BeginTable("##avg", 5, kTable)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("zone", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 4.0f);
    ImGui::TableSetupColumn("avg ms", ImGuiTableColumnFlags_PreferSortDescending);
    ImGui::TableSetupColumn("% frame", ImGuiTableColumnFlags_PreferSortDescending);
    ImGui::TableSetupColumn("max ms", ImGuiTableColumnFlags_PreferSortDescending);
    ImGui::TableSetupColumn("calls", ImGuiTableColumnFlags_PreferSortDescending);
    ImGui::TableHeadersRow();
    const auto [column, descending] = sortSpec();
    const std::vector<prof::Stat>& rows = g_shown.stats;
    std::unordered_map<std::string_view, int> byPath;
    for (std::size_t i = 0; i < rows.size(); ++i) byPath[rows[i].path] = static_cast<int>(i);
    const auto stat = [&](int i) -> const prof::Stat& { return rows[static_cast<std::size_t>(i)]; };
    treeRows(
        static_cast<int>(rows.size()),
        [&](int i) {
            const std::string& path = stat(i).path;
            const std::size_t cut = path.rfind('/');
            if (cut == std::string::npos || stat(i).depth == 0) return -1;
            const auto it = byPath.find(std::string_view(path).substr(0, cut));
            return it == byPath.end() ? -1 : it->second;
        },
        column > 0 ? std::function<float(int)>([&, c = column](int i) { return c == 3 ? stat(i).maxMs : c == 4 ? stat(i).calls : stat(i).avgMs; })
                   : std::function<float(int)>(),
        descending, [&](int i) { return "##" + stat(i).path; },
        [&](int i) { zoneLabel(leaf(stat(i).path), stat(i).name, stat(i).game, stat(i).thread, stat(i).wait); },
        [&](int i) {
            const prof::Stat& st = stat(i);
            ImGui::TableNextColumn();
            msCell(st.avgMs, kZoneBudgetMs, st.wait);
            ImGui::TableNextColumn();
            if (!st.thread) shareCell(g_shown.frameAvg > 0.0f ? st.avgMs / g_shown.frameAvg : 0.0f, st.wait ? kWaitColour : zoneColour(st.name));
            ImGui::TableNextColumn();
            msCell(st.maxMs, kZoneBudgetMs, st.wait);
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%.1f", st.calls);
        });
    ImGui::EndTable();
}

// The totals: a zone name that runs under several paths, summed over them ("raycast" from the hover
// pick, the hint line and the tile pick together). Shown above the tree, folded away by its header.
void totalsTable() {
    if (g_shown.totals.empty()) return;
    if (!ImGui::CollapsingHeader("Summed by name: a zone that runs in several places, all its places added up###totals", ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::SetItemTooltip("Not more zones: each row adds up every row of that name in the tree below (one inside another of the same name counts once). Hover a row for its places.");
    const float rowH = ImGui::GetTextLineHeightWithSpacing();
    const int rows = std::min<int>(static_cast<int>(g_shown.totals.size()), 6);
    if (!ImGui::BeginTable("##totals", 5, (kTable & ~ImGuiTableFlags_Sortable), ImVec2(0.0f, rowH * static_cast<float>(rows + 1) + 4.0f))) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("all of", ImGuiTableColumnFlags_WidthStretch, 4.0f);
    ImGui::TableSetupColumn("sum ms");
    ImGui::TableSetupColumn("% frame");
    ImGui::TableSetupColumn("max ms");
    ImGui::TableSetupColumn("calls");
    ImGui::TableHeadersRow();
    for (const prof::Total& t : g_shown.totals) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        richText("{dim}all{/} " + zoneText(t.name.c_str(), t.name.c_str(), t.game, 0) + std::format(" {{dim}}in {} places{{/}}", t.paths));
        if (ImGui::IsItemHovered()) { // its places: the tree's rows it adds up
            std::string places;
            for (const prof::Stat& st : g_shown.stats)
                if (t.name == st.name) places += std::format("{}  {:.3f} ms\n", st.path, st.avgMs);
            ImGui::SetTooltip("%s", places.c_str());
        }
        ImGui::TableNextColumn();
        msCell(t.avgMs, kZoneBudgetMs);
        ImGui::TableNextColumn();
        shareCell(g_shown.frameAvg > 0.0f ? t.avgMs / g_shown.frameAvg : 0.0f, zoneColour(t.name.c_str()));
        ImGui::TableNextColumn();
        msCell(t.maxMs, kZoneBudgetMs);
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%.1f", t.calls);
    }
    ImGui::EndTable();
}

void frameTable(const prof::Frame& f) {
    if (!ImGui::BeginTable("##frame", 4, kTable)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("zone", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_DefaultSort, 4.0f);
    ImGui::TableSetupColumn("ms", ImGuiTableColumnFlags_PreferSortDescending);
    ImGui::TableSetupColumn("% frame", ImGuiTableColumnFlags_PreferSortDescending);
    ImGui::TableSetupColumn("at ms");
    ImGui::TableHeadersRow();
    const auto [column, descending] = sortSpec();
    const auto zone = [&](int i) -> const prof::Zone& { return f.zones[static_cast<std::size_t>(i)]; };
    treeRows(
        static_cast<int>(f.zones.size()), [&](int i) { return zone(i).thread ? -1 : zone(i).parent; },
        column > 0 ? std::function<float(int)>([&, c = column](int i) { return c == 3 ? zone(i).startMs : zone(i).ms; }) : std::function<float(int)>(),
        descending, [&](int i) { return std::format("##{}", i); },
        [&](int i) { zoneLabel(zone(i).name, zone(i).name, zone(i).game, zone(i).thread, zone(i).wait); },
        [&](int i) {
            const prof::Zone& z = zone(i);
            ImGui::TableNextColumn();
            msCell(z.ms, kZoneBudgetMs, z.wait);
            ImGui::TableNextColumn();
            if (!z.thread) shareCell(f.ms > 0.0f ? z.ms / f.ms : 0.0f, z.wait ? kWaitColour : zoneColour(z.name));
            ImGui::TableNextColumn();
            ImGui::TextDisabled("%.2f", z.startMs);
        });
    ImGui::EndTable();
}

} // namespace

void registerProfilerWindow() {
    g_window = cvars().add("prof_window", "0", "the Profiler window (frame times, zones), in play too; showing it turns the profiler on (prof_on)");
    g_refresh = cvars().add("prof_refresh", "0.5", "the Profiler window: seconds between its numbers' updates (it measures every frame)");
}

void profilerWindow() {
    if (!g_window) return;
    const bool open = g_window->asBool();
    if (open != g_wasOpen) { // showing it measures; closing it stops
        cvars().set("prof_on", open ? "1" : "0");
        g_wasOpen = open;
        if (!open) g_held.reset();
    }
    if (!open) return;
    const float em = ImGui::GetFontSize();
    ImGui::SetNextWindowSize(ImVec2(em * 34.0f, em * 30.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x - em * 36.0f, em * 3.0f), ImGuiCond_FirstUseEver);
    bool keep = true;
    if (ImGui::Begin("Profiler", &keep)) {
        editor::keepFramesComing(); // it measures frames: the studio does not idle while it shows
        refresh();
        richText(std::format("{{b}}{}{{/b}} {{dim}}frames{{/}}   {{dim}}avg{{/}} ", g_shown.frames) + msColour(g_shown.avg, kBudgetMs) +
                 std::format("{{b}}{:.2f}{{/b}} ms{{/}}", g_shown.avg) + "   {dim}worst{/} " + msColour(g_shown.worst, kBudgetMs) +
                 std::format("{{b}}{:.2f}{{/b}} ms{{/}}", g_shown.worst) + "   " + msColour(1000.0f / std::max(g_shown.fps, 1.0f), kBudgetMs) +
                 std::format("{{b}}{:.0f}{{/b}} fps{{/}}", g_shown.fps));
        if (g_held) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Live")) g_held.reset();
        }
        ImGui::SameLine();
        const bool running = prof::on();
        ImGui::PushStyleColor(ImGuiCol_Button, running ? ImVec4(0.6f, 0.2f, 0.25f, 1.0f) : ImVec4(0.2f, 0.5f, 0.25f, 1.0f));
        if (ImGui::SmallButton(running ? "Stop" : "Start")) cvars().set("prof_on", running ? "0" : "1"); // stopped: the frames so far stay
        ImGui::PopStyleColor();
        ImGui::SetItemTooltip(running ? "Stop measuring; the frames so far stay to look at." : "Measure again, after the frames kept.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Reset")) prof::reset(), g_held.reset(), g_shown.at = -1.0e9;
        ImGui::SameLine();
        static constexpr float kRates[] = {0.25f, 0.5f, 1.0f};
        const float rate = g_refresh->asFloat();
        ImGui::SetNextItemWidth(em * 4.5f);
        if (ImGui::BeginCombo("##refresh", std::format("{:g} s", rate).c_str())) {
            for (const float r : kRates)
                if (ImGui::Selectable(std::format("{:g} s", r).c_str(), r == rate)) cvars().set("prof_refresh", std::format("{:g}", r));
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("How often the numbers update (prof_refresh). It still measures every frame.");
        if (!running) {
            ImGui::SameLine();
            richText("{#ff6e82}{b}stopped{/b}{/}");
        }
        frameGraph();
        if (g_held) {
            richText(std::format("{{b}}Frame {}{{/b}}  ", g_held->index) + msColour(g_held->ms, kBudgetMs) + std::format("{:.2f} ms{{/}}  {{dim}}(held){{/}}", g_held->ms));
            frameTable(*g_held);
        } else {
            richText(std::format("{{dim}}Last {} frames. Mouse on the graph: still, click holds. Each zone holds what made it up; headers sort inside each, arrows fold.{{/}}  {{b}}Bold{{/b}}{{dim}}: game{{/}}", kAverageFrames));
            totalsTable();
            averageTable();
        }
    }
    ImGui::End();
    if (!keep) cvars().set("prof_window", "0");
}

} // namespace dangine
