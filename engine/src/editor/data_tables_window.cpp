// The "Data tables" window (data_tables_window.h): the game's CSV tables as spreadsheets.
//
// The window edits the game's own DataTables (DataTableSource) in place: the game's readers
// rebuild when a table's version moves, so a change shows in the running game the next frame. Each table keeps a
// copy of itself as last loaded or saved; a cell that differs from it is highlighted and the table
// is dirty until saved or reverted. Undo keeps whole-table snapshots (the tables are small).
//
// The game reloads a table whose file changes on disk. When that happens under unsaved
// edits, sync() puts the edits back and raises the "changed on disk" notice (Reload / Keep mine).
#include <dangine/editor/data_tables_window.h>

#include "entity_tab_ui.h"

#include <dangine/data_tables.h>
#include <dangine/editor/asset_picker.h>
#include <dangine/editor/editor.h>

#include <dangine/console.h>
#include <dangine/data_table.h>
#include <dangine/devtools.h>
#include <dangine/prefabs.h>
#include <dangine/reflect.h>
#include <dangine/tweaks.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace dangine {

namespace {

enum class Kind { Text, Int, Float, Bool };

// How a column is shown and edited, worked out from its cells.
struct Column {
    Kind kind = Kind::Text;
    int decimals = 0;    // Float: digits after the point (at least 1)
    float speed = 1.0f;  // drag speed per pixel
    std::string format;  // drag format ("%d", "%.2f")
    std::string yes = "1", no = "0"; // Bool: what to write
};

struct Sheet {
    std::string name;            // the game's table name ("weapons")
    DataTable saved;    // as last loaded or saved: the highlights and the dirty state
    std::string savedText;       // saved.serialize()
    std::unordered_map<std::string, int> savedRows; // id -> row of `saved`
    std::uint64_t known = ~0ull; // the table version everything here was built for
    bool dirty = false;
    std::string mine;            // the edited text while dirty (put back over a reload from disk)
    bool diskChanged = false;    // the file changed on disk under unsaved edits
    bool tweaksStale = false;    // edited since the table's cell tweaks were last written (tweaks.h)
    std::vector<std::string> undo; // snapshots (serialize()) before each edit
    std::vector<Column> columns;
    const TypeInfo* typedBy = nullptr; // the reflected type the columns were built from (tableType; null: guessed)
    std::vector<int> order;      // rows in display order (sorted)
    int orderRows = -1;          // the row count `order` was built for
    bool resort = true;
    int selected = -1;           // a row index
    int scrollTo = -1;           // a row to bring into view next frame
    std::string filter;
    std::string status;
    std::string rename;          // the row context menu's id field
};

struct State {
    bool open = false;
    bool focused = false;  // the window had focus last frame
    std::vector<Sheet> sheets;
    int current = 0;       // the tab shown
    int selectTab = -1;    // a tab to bring forward next frame
    std::uint64_t tweaksGeneration = 0; // tweaksGeneration() the highlights were built for
    std::map<std::string, std::map<std::string, std::string>> help; // table -> column -> description
    bool helpLoaded = false;
    std::filesystem::file_time_type helpWritten{}; // the help file's time when read: read again when it moves
    int helpCheckedFrame = -1;
};

State& state() {
    static State s;
    return s;
}

DataTableSource& source() {
    static DataTableSource s;
    return s;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

bool parseNumber(std::string_view s, double& v) {
    while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == ' ') s.remove_suffix(1);
    if (!s.empty() && s.front() == '+') s.remove_prefix(1);
    if (s.empty()) return false;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    return ec == std::errc() && end == s.data() + s.size();
}

std::string readFile(const std::filesystem::path& path, bool& ok) {
    std::ifstream f(path, std::ios::binary);
    ok = static_cast<bool>(f);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Column descriptions from assets/data/README.md: under a heading that names a table
// ("## weapons.csv", "## Weapons"), a table row "| `damage` | text |" or a list item
// "- `damage`: text" describes one column.
void loadHelp(State& st) {
    st.helpLoaded = true;
    st.help.clear();
    const std::filesystem::path path = source().helpFile ? source().helpFile() : std::filesystem::path();
    std::error_code ec;
    st.helpWritten = std::filesystem::last_write_time(path, ec);
    bool ok = false;
    const std::string text = readFile(path, ok);
    if (!ok) return;
    std::string table;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.starts_with("#")) {
            // The heading's first word is the table: "## Weapons.csv", "## visuals: an archetype's look".
            const std::string l = lower(line);
            const std::size_t from = l.find_first_not_of("# ");
            std::string word = from == std::string::npos ? std::string() : l.substr(from, l.find_first_of(" :(", from) - from);
            if (word.ends_with(".csv")) word.resize(word.size() - 4);
            table = word;
            continue;
        }
        if (table.empty()) continue;
        const std::size_t a = line.find('`');
        const std::size_t b = a == std::string::npos ? a : line.find('`', a + 1);
        if (b == std::string::npos) continue;
        const std::string_view head = std::string_view(line).substr(0, a);
        if (head.find_first_not_of(" |-*") != std::string_view::npos) continue; // the name starts the row
        std::string rest = line.substr(b + 1);
        const std::size_t start = rest.find_first_not_of(" |:-");
        if (start == std::string::npos) continue;
        rest = rest.substr(start);
        while (!rest.empty() && (rest.back() == '|' || rest.back() == ' ')) rest.pop_back();
        for (std::size_t bar; (bar = rest.find(" | ")) != std::string::npos;) rest.replace(bar, 3, ". "); // more cells
        st.help[table][line.substr(a + 1, b - a - 1)] = rest;
    }
}

const std::string& columnHelp(const std::string& table, const std::string& column) {
    static const std::string none;
    State& st = state();
    if (!st.helpLoaded) loadHelp(st);
    if (const int frame = ImGui::GetFrameCount(); frame != st.helpCheckedFrame) { // once a frame: the file edited? read it again
        st.helpCheckedFrame = frame;
        std::error_code ec;
        const auto written = std::filesystem::last_write_time(source().helpFile ? source().helpFile() : std::filesystem::path(), ec);
        if (!ec && written != st.helpWritten) loadHelp(st);
    }
    if (const auto t = st.help.find(table); t != st.help.end())
        if (const auto c = t->second.find(column); c != t->second.end()) return c->second;
    const std::size_t dot = column.rfind('.'); // a prefab table's "Health.max" (prefab_files.h): what the component is
    if (dot == std::string::npos) return none;
    static std::map<std::string, std::string> texts;
    const auto [it, isNew] = texts.try_emplace(column);
    if (isNew) {
        const std::string component = column.substr(0, dot), about = entitytab::componentHelp(component.substr(component.rfind(':') + 1));
        it->second = std::format("{} of the component {}.{}{}\nBlank: it lacks that component, or keeps the starting value.", column.substr(dot + 1), component,
                                 about.empty() ? "" : " ", about);
    }
    return it->second;
}

DataTable* tableOf(const Sheet& s) { return source().table ? source().table(s.name) : nullptr; }

// Kinds, formats and drag speeds from the cells (column 0, the id, is text).
void buildColumns(Sheet& s) {
    const DataTable& t = *tableOf(s);
    s.typedBy = tableType(s.name);
    s.columns.assign(static_cast<std::size_t>(t.columnCount()), Column{});
    for (int c = 1; c < t.columnCount(); ++c) {
        Column& col = s.columns[static_cast<std::size_t>(c)];
        bool words = true, numbers = true, bits = true;
        int filled = 0, decimals = 0;
        double maxAbs = 0.0;
        std::string firstWord;
        for (int r = 0; r < t.rowCount(); ++r) {
            const std::string& v = t.cell(r, c);
            if (v.empty()) continue;
            ++filled;
            const std::string l = lower(v);
            if (l == "true" || l == "false" || l == "yes" || l == "no") {
                if (firstWord.empty()) firstWord = l;
            } else {
                words = false;
            }
            if (l != "0" && l != "1") bits = false;
            double d = 0.0;
            if (parseNumber(v, d)) {
                maxAbs = std::max(maxAbs, std::abs(d));
                if (const std::size_t dot = v.find('.'); dot != std::string::npos)
                    decimals = std::max(decimals, static_cast<int>(v.size() - dot - 1));
            } else {
                numbers = false;
            }
        }
        // A 0 / 1 column whose description reads like a switch is a checkbox too.
        const std::string help = lower(columnHelp(s.name, t.columnName(c)));
        const bool switchy = help.find("1 =") != std::string::npos || help.find("0/1") != std::string::npos ||
                             help.find("1/0") != std::string::npos || help.find("yes/no") != std::string::npos ||
                             help.find("true/false") != std::string::npos;
        // A reflected table (tableType): the field's type decides, the cells only the format.
        const TypeInfo* type = tableType(s.name);
        const FieldInfo* field = type ? type->field(t.columnName(c)) : nullptr;
        if (field) {
            switch (field->type) {
            case FieldType::Bool:
                col.kind = Kind::Bool;
                if (words && (firstWord == "true" || firstWord == "false")) col.yes = "true", col.no = "false";
                else if (words) col.yes = "yes", col.no = "no";
                continue;
            case FieldType::Int:
                col.kind = Kind::Int;
                col.speed = field->max > field->min ? std::max(0.05f, (field->max - field->min) / 200.0f) : static_cast<float>(std::max(0.05, maxAbs / 200.0));
                col.format = "%d";
                continue;
            case FieldType::Float:
                col.kind = Kind::Float;
                col.decimals = std::clamp(std::max(decimals, 2), 1, 4);
                col.speed = field->max > field->min ? (field->max - field->min) / 300.0f
                                                    : static_cast<float>(std::max(std::pow(10.0, -col.decimals), maxAbs / 300.0));
                col.format = std::format("%.{}f", col.decimals);
                continue;
            case FieldType::String: col.kind = Kind::Text; continue;
            default: break; // vectors: as the cells read
            }
        }
        if (filled == 0) {
            col.kind = Kind::Text;
        } else if (words) {
            col.kind = Kind::Bool;
            if (firstWord == "true" || firstWord == "false") col.yes = "true", col.no = "false";
            else col.yes = "yes", col.no = "no";
        } else if (bits && switchy) {
            col.kind = Kind::Bool;
        } else if (numbers && decimals == 0) {
            col.kind = Kind::Int;
            col.speed = static_cast<float>(std::max(0.05, maxAbs / 200.0));
            col.format = "%d";
        } else if (numbers) {
            col.kind = Kind::Float;
            col.decimals = std::clamp(decimals, 1, 4);
            col.speed = static_cast<float>(std::max(std::pow(10.0, -col.decimals), maxAbs / 300.0));
            col.format = std::format("%.{}f", col.decimals);
        }
    }
}

void setSaved(Sheet& s, const std::string& text) {
    std::string error;
    s.saved.parse(text, error);
    s.savedText = s.saved.serialize();
    s.savedRows.clear();
    for (int r = s.saved.rowCount() - 1; r >= 0; --r) s.savedRows[s.saved.id(r)] = r; // the first of a repeated id
}

// The table matches its file again (loaded, reloaded or saved by the window).
void resetSaved(Sheet& s) {
    DataTable* t = tableOf(s);
    if (!t) return;
    // The file's values: the table less its cell tweaks (each knows the value it replaced), so a
    // tweaked cell stays highlighted, and unsaved, across restarts.
    DataTable file = *t;
    for (const Tweak& tw : tweaks()) {
        if (tw.scope != Tweak::Scope::Cell || tw.table != s.name || !tw.was.is_string()) continue;
        const int r = file.findRow(tw.row), c = file.findColumn(tw.column);
        if (r >= 0 && c >= 0) file.setCell(r, c, tw.was.get<std::string>());
    }
    setSaved(s, file.serialize());
    const std::string text = t->serialize();
    s.dirty = text != s.savedText;
    s.mine = s.dirty ? text : std::string();
    s.diskChanged = false;
    s.known = t->version();
    s.resort = true;
    buildColumns(s);
}

// Catches changes made elsewhere: a reload from disk (by the game) or a console
// `data_set`. Called before the window or a command looks at the table.
void sync(Sheet& s) {
    DataTable* t = tableOf(s);
    if (!t || t->version() == s.known) return;
    std::string text = t->serialize();
    bool fromDisk = false;
    if (text != s.savedText && text != s.mine) {
        bool ok = false;
        std::string disk;
        if (source().fileText) ok = source().fileText(s.name, disk);
        else disk = readFile(source().path(s.name), ok);
        DataTable file;
        std::string error;
        fromDisk = ok && file.parse(disk, error) && file.serialize() == text;
    }
    if (fromDisk) {
        setSaved(s, text);
        if (s.dirty && !s.mine.empty()) { // under unsaved edits: keep them, and say so
            std::string error;
            t->parse(s.mine, error);
            text = s.mine;
            s.diskChanged = true;
            s.status = s.name + ".csv changed on disk";
        } else {
            s.status = "Reloaded " + s.name + ".csv (changed on disk)";
        }
    }
    s.dirty = text != s.savedText;
    s.mine = s.dirty ? text : std::string();
    if (!s.dirty) s.diskChanged = false;
    s.known = t->version();
    s.resort = true;
    buildColumns(s);
}

void flushTweaks(Sheet& s);

std::vector<Sheet>& sheets() {
    State& st = state();
    // The source registers with the studio's shell or level (editor_host.cpp); a panel may draw a frame
    // before that (the studio reopened on the Tables tab): no tables yet, not a call to an empty source.
    if (st.sheets.empty() && source().names) {
        for (const std::string& name : source().names()) {
            if (!source().table || !source().table(name)) continue;
            Sheet& s = st.sheets.emplace_back();
            s.name = name;
            resetSaved(s);
        }
    }
    if (st.tweaksGeneration != tweaksGeneration()) { // the other process (game or studio) changed the tweaks
        st.tweaksGeneration = tweaksGeneration();
        for (Sheet& s : st.sheets) s.tweaksStale = false, resetSaved(s);
    }
    for (Sheet& s : st.sheets) {
        sync(s);
        // A type registered after the sheet was built (the game reads its tables lazily): the columns
        // again, from the fields. Guessed from the cells, a column of whole numbers took no fractions.
        if (tableType(s.name) != s.typedBy) buildColumns(s);
        if (s.tweaksStale && !ImGui::IsAnyItemActive()) flushTweaks(s);
    }
    return st.sheets;
}

Sheet* findSheet(std::string_view name) {
    for (Sheet& s : sheets()) {
        if (s.name == name) return &s;
    }
    return nullptr;
}

// ---- Edits: the window and the console both come through here ----

void record(Sheet& s) {
    s.undo.push_back(tableOf(s)->serialize());
    if (s.undo.size() > 200) s.undo.erase(s.undo.begin());
}

// After an edit by the window: the dirty state, and the text to keep over a reload.
void edited(Sheet& s, bool structure = false) {
    DataTable* t = tableOf(s);
    const std::string text = t->serialize();
    s.dirty = text != s.savedText;
    s.mine = s.dirty ? text : std::string();
    if (!s.dirty) s.diskChanged = false;
    s.known = t->version();
    if (structure) {
        s.resort = true;
        buildColumns(s);
    }
    s.tweaksStale = true;
    if (!ImGui::IsAnyItemActive()) flushTweaks(s); // not mid-drag: once the control is let go
}

// Every cell that differs from the file, in a row and a column the file has, is a cell tweak
// (tweaks.h): kept across restarts until Save bakes it into the CSV or Revert drops it. New rows,
// deleted rows and renames are not tweaks: they stay unsaved edits of this run.
void flushTweaks(Sheet& s) {
    s.tweaksStale = false;
    const DataTable* t = tableOf(s);
    if (!t || !kTweaksEnabled) return;
    std::vector<Tweak> cells;
    for (int r = 0; r < t->rowCount(); ++r) {
        const auto it = s.savedRows.find(t->id(r));
        if (it == s.savedRows.end()) continue;
        for (int c = 1; c < t->columnCount(); ++c) {
            const int sc = s.saved.findColumn(t->columnName(c));
            if (sc < 0 || s.saved.cell(it->second, sc) == t->cell(r, c)) continue;
            Tweak tw;
            tw.scope = Tweak::Scope::Cell, tw.row = t->id(r), tw.column = t->columnName(c);
            tw.value = t->cell(r, c), tw.was = s.saved.cell(it->second, sc);
            cells.push_back(std::move(tw));
        }
    }
    setTableTweaks(s.name, std::move(cells));
}

void setCell(Sheet& s, int row, int column, const std::string& value, bool recordUndo = true) {
    DataTable* t = tableOf(s);
    if (t->cell(row, column) == value) return;
    if (recordUndo) record(s);
    t->setCell(row, column, value);
    edited(s, column == 0);
}

std::string uniqueId(const DataTable& t, const std::string& base) {
    if (t.findRow(base) < 0) return base;
    for (int n = 2;; ++n) {
        const std::string id = base + "_" + std::to_string(n);
        if (t.findRow(id) < 0) return id;
    }
}

int addRow(Sheet& s, const std::string& id) {
    DataTable* t = tableOf(s);
    record(s);
    const int row = t->addRow(uniqueId(*t, id.empty() ? "new" : id));
    edited(s, true);
    s.selected = s.scrollTo = row;
    return row;
}

int duplicateRow(Sheet& s, int row, const std::string& newId = {}) {
    DataTable* t = tableOf(s);
    if (row < 0 || row >= t->rowCount()) return -1;
    record(s);
    const int copy = t->duplicateRow(row, uniqueId(*t, newId.empty() ? t->id(row) + "_copy" : newId));
    edited(s, true);
    s.selected = s.scrollTo = copy;
    return copy;
}

bool deleteRow(Sheet& s, int row) {
    DataTable* t = tableOf(s);
    if (row < 0 || row >= t->rowCount()) return false;
    record(s);
    t->removeRow(row);
    edited(s, true);
    s.selected = std::min(row, t->rowCount() - 1);
    return true;
}

bool undo(Sheet& s) {
    if (s.undo.empty()) return false;
    std::string error;
    tableOf(s)->parse(s.undo.back(), error);
    s.undo.pop_back();
    edited(s, true);
    s.status = "Undone";
    return true;
}

// Save bakes: the CSV takes the table as it is, its cell tweaks go.
bool save(Sheet& s) {
    std::string message;
    if (s.tweaksStale) flushTweaks(s);
    const bool ok = source().save(s.name, message);
    if (ok) clearTableTweaks(s.name, false), resetSaved(s);
    s.status = message;
    return ok;
}

// Saves one row: the file as it was, but for that row's cells as they are now. The row's cell tweaks
// are baked; the table's other edits stay as they are.
bool saveRow(Sheet& s, const std::string& id) {
    if (s.tweaksStale) flushTweaks(s);
    DataTable* t = tableOf(s);
    const int r = t ? t->findRow(id) : -1;
    const auto it = s.savedRows.find(id);
    if (r < 0 || it == s.savedRows.end()) return s.status = std::format("{} has no row {} yet: Save the table", s.name, id), false;
    if (!source().write) return s.status = "this game's tables save whole: Save the table", false;
    DataTable file = s.saved;
    for (int c = 1; c < t->columnCount(); ++c)
        if (const int fc = file.findColumn(t->columnName(c)); fc >= 0) file.setCell(it->second, fc, t->cell(r, c));
    std::string message;
    if (!source().write(s.name, file, message)) return s.status = message, false;
    std::vector<std::string> keys;
    for (const Tweak& tw : tweaks())
        if (tw.scope == Tweak::Scope::Cell && tw.table == s.name && tw.row == id) keys.push_back(tw.key());
    for (const std::string& k : keys) dropTweak(k);
    setSaved(s, file.serialize());
    const std::string text = t->serialize();
    s.dirty = text != s.savedText;
    s.mine = s.dirty ? text : std::string();
    s.status = std::format("saved row {} of {}", id, s.name);
    return true;
}

// Revert drops the edits and the table's cell tweaks (the linked fields get their old values).
bool revert(Sheet& s) {
    std::string message;
    clearTableTweaks(s.name, true);
    s.tweaksStale = false;
    const bool ok = source().reload(s.name, message);
    resetSaved(s);
    s.undo.clear();
    s.status = message;
    return ok;
}

// The cell differs from the file (or its row or column is new).
bool cellChanged(const Sheet& s, const DataTable& t, int row, int column) {
    const auto it = s.savedRows.find(t.id(row));
    if (it == s.savedRows.end()) return true;
    const int c = column == 0 ? 0 : s.saved.findColumn(t.columnName(column));
    return c < 0 || s.saved.cell(it->second, c) != t.cell(row, column);
}

// How a cell differs from the file, for its colour: a tweak (a cell the file has, another value), a
// new row's, or another unsaved edit (a renamed id, a new column).
enum class Mark { None, Tweak, NewRow, Edit };

Mark cellMark(const Sheet& s, const DataTable& t, int row, int column, std::string* was = nullptr) {
    const auto it = s.savedRows.find(t.id(row));
    if (it == s.savedRows.end()) return Mark::NewRow;
    const int c = column == 0 ? 0 : s.saved.findColumn(t.columnName(column));
    if (c < 0) return Mark::Edit;
    const std::string& old = s.saved.cell(it->second, c);
    if (old == t.cell(row, column)) return Mark::None;
    if (was) *was = old;
    return column == 0 ? Mark::Edit : Mark::Tweak;
}

constexpr ImU32 kTweakBg = IM_COL32(190, 125, 0, 130), kNewRowBg = IM_COL32(40, 130, 60, 110), kEditBg = IM_COL32(60, 95, 170, 110);

// The cell's background by its mark (call before its widget); the value it replaced, for wasTooltip.
Mark markCell(const Sheet& s, const DataTable& t, int row, int column, std::string& was) {
    was.clear();
    const Mark m = cellMark(s, t, row, column, &was);
    if (m != Mark::None) ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, m == Mark::Tweak ? kTweakBg : m == Mark::NewRow ? kNewRowBg : kEditBg);
    return m;
}

// After the cell's widget: what it was, on hover.
void wasTooltip(Mark m, const std::string& was) {
    if (m == Mark::None || !ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort | ImGuiHoveredFlags_AllowWhenDisabled)) return;
    if (m == Mark::Tweak) ImGui::SetTooltip("Tweaked: was %s\nSave the row in the studio's Tweaks panel; Revert drops it", was.empty() ? "(empty)" : was.c_str());
    else if (m == Mark::NewRow) ImGui::SetTooltip("A new row, not saved: Save the table");
    else ImGui::SetTooltip("Not saved%s%s: Save the table", was.empty() ? "" : ", was ", was.c_str());
}

int changedCells(const Sheet& s) {
    const DataTable& t = *tableOf(s);
    int n = 0;
    for (int r = 0; r < t.rowCount(); ++r) {
        for (int c = 0; c < t.columnCount(); ++c) n += cellChanged(s, t, r, c) ? 1 : 0;
    }
    return n;
}

// ---- Pinned rows (Quick Edit's Quick tables), kept in editor_settings.json ("pinned_rows") ----

std::map<std::string, std::vector<std::string>>& pins() {
    static std::map<std::string, std::vector<std::string>> p = [] {
        std::map<std::string, std::vector<std::string>> out;
        const nlohmann::json j = editorSettingsEntry("pinned_rows");
        if (j.is_object())
            for (const auto& [table, ids] : j.items())
                if (ids.is_array())
                    for (const auto& id : ids)
                        if (id.is_string()) out[table].push_back(id.get<std::string>());
        return out;
    }();
    return p;
}

bool pinned(const std::string& table, const std::string& id) {
    const auto it = pins().find(table);
    return it != pins().end() && std::find(it->second.begin(), it->second.end(), id) != it->second.end();
}

void setPinned(const std::string& table, const std::string& id, bool on) {
    std::vector<std::string>& ids = pins()[table];
    std::erase(ids, id);
    if (on) ids.push_back(id);
    if (ids.empty()) pins().erase(table);
    nlohmann::json j = nlohmann::json::object();
    for (const auto& [t, list] : pins()) j[t] = list;
    setEditorSettingsEntry("pinned_rows", j);
}

int pinnedCount() {
    int n = 0;
    for (const auto& [t, list] : pins()) n += static_cast<int>(list.size());
    return n;
}

// ---- The window ----

void sortRows(Sheet& s, const ImGuiTableSortSpecs* specs) {
    const DataTable& t = *tableOf(s);
    s.order.resize(static_cast<std::size_t>(t.rowCount()));
    for (int r = 0; r < t.rowCount(); ++r) s.order[static_cast<std::size_t>(r)] = r;
    s.orderRows = t.rowCount();
    if (!specs || specs->SpecsCount == 0) return; // file order
    std::stable_sort(s.order.begin(), s.order.end(), [&](int a, int b) {
        for (int i = 0; i < specs->SpecsCount; ++i) {
            const ImGuiTableColumnSortSpecs& spec = specs->Specs[i];
            const int column = static_cast<int>(spec.ColumnUserID) - 1; // the table's column (user id 0: the pin)
            if (column < 0) continue;
            const std::string &x = t.cell(a, column), &y = t.cell(b, column);
            double dx = 0.0, dy = 0.0;
            int cmp = 0;
            if (parseNumber(x, dx) && parseNumber(y, dy)) cmp = dx < dy ? -1 : dx > dy ? 1 : 0;
            else cmp = lower(x).compare(lower(y));
            if (cmp != 0) return spec.SortDirection == ImGuiSortDirection_Ascending ? cmp < 0 : cmp > 0;
        }
        return false;
    });
}

bool matches(const DataTable& t, int row, const std::string& filter) {
    if (filter.empty()) return true;
    for (int c = 0; c < t.columnCount(); ++c) {
        if (lower(t.cell(row, c)).find(filter) != std::string::npos) return true;
    }
    return false;
}

const char* kindName(Kind k) {
    switch (k) {
    case Kind::Int: return "whole number";
    case Kind::Float: return "number";
    case Kind::Bool: return "on / off";
    default: return "text";
    }
}


// One cell's editor. Returns nothing: edits go straight to the table.
void cellUi(Sheet& s, DataTable& t, int row, int c) {
    const Column& col = s.columns[static_cast<std::size_t>(c)];
    const std::string& text = t.cell(row, c);
    ImGui::SetNextItemWidth(-FLT_MIN);
    // A column holding an asset's path (setTableColumnAsset): the resource picker, named
    // "<table>.<row id>.<column>" (ed_pick addresses it by that).
    if (const std::string kinds = tableColumnAsset(s.name, t.columnName(c)); !kinds.empty()) {
        std::string value = text;
        if (assetField(std::format("{}.{}.{}", s.name, t.id(row), t.columnName(c)).c_str(), value, assetKindsFromText(kinds))) setCell(s, row, c, value);
        return;
    }
    // A column the game offers choices for (the sandbox: a weapon's attack clips).
    static const std::vector<std::string> kNoChoices;
    const std::vector<std::string>& choices = source().choices ? source().choices(s.name, t.columnName(c)) : kNoChoices;
    if (!choices.empty()) {
        if (ImGui::BeginCombo("##v", text.empty() ? "(none)" : text.c_str())) {
            if (ImGui::Selectable("(none)", text.empty())) setCell(s, row, c, "");
            for (const std::string& n : choices) {
                if (ImGui::Selectable(n.c_str(), n == text)) setCell(s, row, c, n);
            }
            ImGui::EndCombo();
        }
        return;
    }
    switch (col.kind) {
    case Kind::Bool: {
        const std::string l = lower(text);
        bool on = l == "1" || l == "true" || l == "yes" || l == "on";
        if (ImGui::Checkbox("##v", &on)) setCell(s, row, c, on ? col.yes : col.no);
        break;
    }
    case Kind::Int: {
        double d = 0.0;
        const bool number = parseNumber(text, d);
        int v = static_cast<int>(std::lround(d));
        const bool changed = ImGui::DragInt("##v", &v, col.speed, 0, 0, number || !text.empty() ? "%d" : "");
        if (ImGui::IsItemActivated()) record(s);
        if (changed) setCell(s, row, c, std::to_string(v), false);
        break;
    }
    case Kind::Float: {
        double d = 0.0;
        const bool number = parseNumber(text, d);
        float v = static_cast<float>(d);
        const bool changed = ImGui::DragFloat("##v", &v, col.speed, 0.0f, 0.0f, number || !text.empty() ? col.format.c_str() : "");
        if (ImGui::IsItemActivated()) record(s);
        if (changed) setCell(s, row, c, DataTable::formatFloat(v), false);
        break;
    }
    case Kind::Text: {
        std::string v = text;
        const bool changed = ImGui::InputText("##v", &v);
        if (ImGui::IsItemActivated()) record(s);
        if (changed) setCell(s, row, c, v, false);
        break;
    }
    }
    // An undo snapshot that changed nothing (clicked, not edited) is dropped.
    if (ImGui::IsItemDeactivated() && !s.undo.empty() && s.undo.back() == t.serialize()) s.undo.pop_back();
}

// The id cell: selects the row; right-click for rename, duplicate, delete.
void idCellUi(Sheet& s, DataTable& t, int row) {
    if (ImGui::Selectable(t.id(row).c_str(), s.selected == row,
                          ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap))
        s.selected = row;
    if (ImGui::BeginPopupContextItem("##row")) {
        s.selected = row;
        if (ImGui::IsWindowAppearing()) s.rename = t.id(row);
        ImGui::TextDisabled("Row %s", t.id(row).c_str());
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12.0f);
        if (ImGui::InputText("Id", &s.rename, ImGuiInputTextFlags_EnterReturnsTrue)) {
            const int other = t.findRow(s.rename);
            if (!s.rename.empty() && (other < 0 || other == row)) {
                setCell(s, row, 0, s.rename);
                ImGui::CloseCurrentPopup();
            }
        }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Enter renames the row (ids are unique)");
        if (ImGui::MenuItem("Duplicate", "Ctrl+D")) duplicateRow(s, row);
        if (ImGui::MenuItem("Delete", "Del")) deleteRow(s, row);
        ImGui::EndPopup();
    }
}

void sheetUi(Sheet& s) {
    DataTable& t = *tableOf(s);
    const float em = ImGui::GetFontSize();
    const ImGuiIO& io = ImGui::GetIO();
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    const bool typing = ImGui::GetIO().WantTextInput;

    // Toolbar.
    ImGui::BeginDisabled(!s.dirty);
    if (ImGui::Button("Save")) save(s);
    ImGui::SetItemTooltip("Ctrl+S: write %s.csv to the source tree and next to the game", s.name.c_str());
    ImGui::SameLine();
    if (ImGui::Button("Revert")) revert(s);
    ImGui::SetItemTooltip("Read %s.csv again, dropping the edits", s.name.c_str());
    ImGui::EndDisabled();
    ImGui::SameLine(0.0f, em);
    if (ImGui::Button("Add row")) addRow(s, "new");
    ImGui::SameLine();
    ImGui::BeginDisabled(s.selected < 0 || s.selected >= t.rowCount());
    if (ImGui::Button("Duplicate")) duplicateRow(s, s.selected);
    ImGui::SameLine();
    if (ImGui::Button("Delete")) deleteRow(s, s.selected);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(s.undo.empty());
    if (ImGui::Button("Undo")) undo(s);
    ImGui::SetItemTooltip("Ctrl+Z");
    ImGui::EndDisabled();
    ImGui::SameLine(0.0f, em);
    ImGui::SetNextItemWidth(std::max(em * 8.0f, ImGui::GetContentRegionAvail().x));
    ImGui::InputTextWithHint("##filter", "Filter rows", &s.filter);

    // Keys while the window has focus (not while typing in a cell).
    if (focused && io.KeyCtrl) {
        if (ImGui::IsKeyPressed(ImGuiKey_S, false) && s.dirty) save(s);
        if (!typing && ImGui::IsKeyPressed(ImGuiKey_Z, false)) undo(s);
        if (!typing && ImGui::IsKeyPressed(ImGuiKey_D, false)) duplicateRow(s, s.selected);
    }
    if (focused && !typing && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) deleteRow(s, s.selected);

    if (s.diskChanged) {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 0.75f, 0.3f, 1.0f));
        ImGui::TextWrapped("%s.csv was changed outside the editor. Your unsaved edits are still here.", s.name.c_str());
        ImGui::PopStyleColor();
        if (ImGui::Button("Reload from disk")) revert(s);
        ImGui::SetItemTooltip("Take the file's version (your edits are dropped)");
        ImGui::SameLine();
        if (ImGui::Button("Keep mine")) s.diskChanged = false;
        ImGui::SetItemTooltip("Keep editing; Save overwrites the file");
    }

    // The grid.
    const int columns = t.columnCount();
    if (columns <= 0 || columns > 512) {
        ImGui::TextDisabled("%s has no columns", s.name.c_str());
        return;
    }
    const float footer = ImGui::GetFrameHeightWithSpacing();
    const ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_BordersOuter |
                                  ImGuiTableFlags_Sortable | ImGuiTableFlags_SortTristate | ImGuiTableFlags_SizingFixedFit |
                                  ImGuiTableFlags_Hideable;
    if (ImGui::BeginTable("##grid", columns + 1, flags, ImVec2(0.0f, -footer))) { // the pin, then the table's columns
        ImGui::TableSetupScrollFreeze(2, 1);
        ImGui::TableSetupColumn("##pin", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoSort | ImGuiTableColumnFlags_NoHide |
                                             ImGuiTableColumnFlags_NoResize, ImGui::GetFrameHeight(), 0);
        for (int c = 0; c < columns; ++c) {
            const std::string& name = t.columnName(c);
            const float width = std::max(ImGui::CalcTextSize(name.c_str()).x + em * 1.5f, em * (c == 0 ? 8.0f : 5.0f));
            ImGui::TableSetupColumn(name.c_str(), ImGuiTableColumnFlags_WidthFixed | (c == 0 ? ImGuiTableColumnFlags_NoHide : 0), width,
                                    static_cast<ImGuiID>(c + 1));
        }
        if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs(); specs && (specs->SpecsDirty || s.resort || s.orderRows != t.rowCount())) {
            sortRows(s, specs);
            specs->SpecsDirty = false;
            s.resort = false;
        }
        // Header row, with each column's description as its tooltip.
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        if (ImGui::TableSetColumnIndex(0)) {
            ImGui::TableHeader("##pin");
            ImGui::SetItemTooltip("Pin a row: it shows in Quick Edit's Quick tables panel");
        }
        for (int c = 0; c < columns; ++c) {
            if (!ImGui::TableSetColumnIndex(c + 1)) continue;
            ImGui::TableHeader(t.columnName(c).c_str());
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort) && ImGui::BeginTooltip()) {
                ImGui::TextUnformatted(t.columnName(c).c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("(%s)", c == 0 ? "row id, unique" : kindName(s.columns[static_cast<std::size_t>(c)].kind));
                if (const std::string& help = columnHelp(s.name, t.columnName(c)); !help.empty()) {
                    ImGui::PushTextWrapPos(em * 24.0f);
                    ImGui::TextUnformatted(help.c_str());
                    ImGui::PopTextWrapPos();
                }
                ImGui::TextDisabled("Click to sort");
                ImGui::EndTooltip();
            }
        }

        std::vector<int> rows;
        const std::string filter = lower(s.filter);
        for (const int r : s.order) {
            if (r < t.rowCount() && matches(t, r, filter)) rows.push_back(r);
        }
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(rows.size()));
        if (s.scrollTo >= 0) {
            const auto at = std::find(rows.begin(), rows.end(), s.scrollTo);
            if (at != rows.end()) clipper.IncludeItemByIndex(static_cast<int>(at - rows.begin()));
        }
        while (clipper.Step()) {
            for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                const int r = rows[static_cast<std::size_t>(i)];
                ImGui::TableNextRow();
                ImGui::PushID(r);
                if (ImGui::TableSetColumnIndex(0)) {
                    bool pin = pinned(s.name, t.id(r));
                    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(1.0f, 1.0f));
                    if (ImGui::Checkbox("##pin", &pin)) setPinned(s.name, t.id(r), pin);
                    ImGui::PopStyleVar();
                }
                for (int c = 0; c < columns; ++c) {
                    if (!ImGui::TableSetColumnIndex(c + 1)) continue;
                    ImGui::PushID(c);
                    std::string was;
                    const Mark mark = markCell(s, t, r, c, was);
                    if (c == 0) {
                        idCellUi(s, t, r);
                        if (r < t.rowCount()) wasTooltip(mark, was);
                        if (r == s.scrollTo) {
                            ImGui::SetScrollHereY();
                            s.scrollTo = -1;
                        }
                    } else {
                        cellUi(s, t, r, c);
                        wasTooltip(mark, was);
                    }
                    ImGui::PopID();
                    if (r >= t.rowCount()) break; // deleted from its menu
                }
                ImGui::PopID();
                if (r >= t.rowCount()) break;
            }
        }
        ImGui::EndTable();
    }

    // Footer.
    const std::string where = source().path(s.name).filename().string();
    ImGui::TextDisabled("%s   %d rows   %d columns", where.c_str(), t.rowCount(), columns);
    ImGui::SameLine();
    if (s.dirty) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "  tweaked, not saved (%d cells)", changedCells(s));
    else ImGui::TextDisabled("  saved");
    if (!s.status.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("   %s", s.status.c_str());
    }
}

std::string listing() {
    std::string out;
    for (Sheet& s : sheets()) {
        const DataTable& t = *tableOf(s);
        out += std::format("{:<10} {:>3} rows {:>3} columns  {}{}{}\n", s.name, t.rowCount(), t.columnCount(),
                           s.dirty ? std::format("tweaked, not saved ({} cells)", changedCells(s)) : "saved",
                           s.diskChanged ? "  changed on disk" : "", s.undo.empty() ? "" : std::format("  undo {}", s.undo.size()));
    }
    return out;
}

} // namespace

static bool g_registered = false;

void registerDataTablesCommands() {
    DataTableSource src;
    src.names = [] () -> const std::vector<std::string>& {
        static std::vector<std::string> names = dataTableNames();
        return names;
    };
    src.table = [](std::string_view name) { return dataTable(name); };
    src.path = [](std::string_view name) { return dataTablePath(name); };
    src.save = [](std::string_view name, std::string& message) { return saveDataTable(name, message); };
    src.reload = [](std::string_view name, std::string& message) { return reloadDataTable(name, message); };
    src.write = [](std::string_view name, const DataTable& table, std::string& message) { return writeDataTable(name, table, message); };
    src.helpFile = [] { return dataTablePath("README").replace_extension(".md"); };
    src.fileText = [](std::string_view name, std::string& out) { return dataTableFileText(name, out); };
    // A column set to pick from a choice list (setTableColumnChoices): the list as it is now.
    src.choices = [](std::string_view table, std::string_view column) -> const std::vector<std::string>& {
        static std::vector<std::string> shown;
        const std::string list = tableColumnChoices(table, column);
        shown = list.empty() ? std::vector<std::string>{} : paramChoices(list);
        const TypeInfo* type = list.empty() ? tableType(table) : nullptr;
        if (const FieldInfo* f = type ? type->field(column) : nullptr) shown = f->choices; // an enum's names (reflect.h)
        return shown;
    };
    registerDataTablesCommands(std::move(src));
}

bool dataTablesRegistered() { return g_registered; }

void registerDataTablesCommands(DataTableSource tables) {
    g_registered = true;
    source() = std::move(tables);
    auto& c = console();
    c.addCommand("ed_tables", "ed_tables [open|close|<table>]: the Data tables window (a table: its tab brought forward); lists the tables (rows, tweaked cells)",
                 [](const Console::Args& a, std::string& out) {
                     if (a.size() > 1 && a[1] == "open") state().open = true;
                     if (a.size() > 1 && a[1] == "close") state().open = false;
                     for (std::size_t i = 0; a.size() > 1 && i < sheets().size(); ++i)
                         if (sheets()[i].name == a[1]) state().selectTab = static_cast<int>(i);
                     out += listing();
                 });
    const auto sheetArg = [](const Console::Args& a, std::size_t i, std::string& out) -> Sheet* {
        Sheet* s = a.size() > i ? findSheet(a[i]) : nullptr;
        if (!s) {
            out += "unknown table; one of:";
            for (const std::string& n : source().names()) out += " " + n;
            out += "\n";
        }
        return s;
    };
    c.addCommand("table_set", "table_set <table> <id> <column> <value>: edit a cell as the Data tables window does (live, unsaved)",
                 [sheetArg](const Console::Args& a, std::string& out) {
                     Sheet* s = sheetArg(a, 1, out);
                     if (!s) return;
                     if (a.size() < 5) {
                         out += "table_set <table> <id> <column> <value>\n";
                         return;
                     }
                     DataTable& t = *tableOf(*s);
                     const int row = t.findRow(a[2]), column = t.findColumn(a[3]);
                     if (row < 0 || column < 0) {
                         out += row < 0 ? "no row " + a[2] + "\n" : "no column " + a[3] + "\n";
                         return;
                     }
                     std::string value = a[4];
                     for (std::size_t i = 5; i < a.size(); ++i) value += " " + a[i];
                     setCell(*s, row, column, value);
                     out += std::format("{} {} {} = {}\n", s->name, t.id(row), a[3], t.cell(row, column));
                 });
    c.addCommand("table_row", "table_row add|dup|del <table> <id> [new id]: add, duplicate or delete a row (unsaved)",
                 [sheetArg](const Console::Args& a, std::string& out) {
                     Sheet* s = sheetArg(a, 2, out);
                     if (!s || a.size() < 4) return;
                     DataTable& t = *tableOf(*s);
                     int row = -1;
                     if (a[1] == "add") row = addRow(*s, a[3]);
                     else if (a[1] == "dup") row = duplicateRow(*s, t.findRow(a[3]), a.size() > 4 ? a[4] : std::string());
                     else if (a[1] == "del") out += deleteRow(*s, t.findRow(a[3])) ? "deleted\n" : "no row " + a[3] + "\n";
                     if (row >= 0) out += "row " + t.id(row) + "\n";
                 });
    c.addCommand("table_save", "table_save <table|all>: write the table(s) (source tree and next to the game)",
                 [](const Console::Args& a, std::string& out) {
                     for (Sheet& s : sheets()) {
                         if (a.size() > 1 && a[1] != "all" && a[1] != s.name) continue;
                         save(s);
                         out += s.status + "\n";
                     }
                 });
    c.addCommand("table_revert", "table_revert <table|all>: read the table(s) from disk again, dropping edits",
                 [](const Console::Args& a, std::string& out) {
                     for (Sheet& s : sheets()) {
                         if (a.size() > 1 && a[1] != "all" && a[1] != s.name) continue;
                         revert(s);
                         out += s.status + "\n";
                     }
                 });
    c.addCommand("table_undo", "table_undo <table>: undo the table's last edit in the Data tables window",
                 [sheetArg](const Console::Args& a, std::string& out) {
                     if (Sheet* s = sheetArg(a, 1, out)) out += undo(*s) ? "undone\n" : "nothing to undo\n";
                 });
    c.addCommand("table_pin", "table_pin [<table> <id> [0|1]]: pin a row for Quick Edit's Quick tables (lists the pins)",
                 [](const Console::Args& a, std::string& out) {
                     if (a.size() > 2) setPinned(a[1], a[2], a.size() < 4 || a[3] != "0");
                     for (const auto& [t, ids] : pins())
                         for (const std::string& id : ids) out += t + " " + id + "\n";
                     if (out.empty()) out = "no pinned rows\n";
                 });
    watch("ed_pinned", [] { return static_cast<double>(pinnedCount()); }, "data table rows pinned for Quick Edit's Quick tables");
    watch("ed_tables_open", [] { return state().open ? 1.0 : 0.0; }, "1 while the Data tables window is open");
    watch("ed_tables_dirty", [] {
        double n = 0.0;
        for (const Sheet& s : sheets()) n += s.dirty ? 1.0 : 0.0;
        return n;
    }, "data tables with unsaved edits");
}

bool dataTablesSave(std::string_view table, std::string& message) {
    Sheet* s = findSheet(table);
    if (!s) return message = std::format("no table {}", table), false;
    const bool ok = save(*s);
    message = s->status;
    return ok;
}

bool dataTablesRevert(std::string_view table, std::string& message) {
    Sheet* s = findSheet(table);
    if (!s) return message = std::format("no table {}", table), false;
    const bool ok = revert(*s);
    message = s->status;
    return ok;
}

bool dataTablesSaveRow(std::string_view table, std::string_view row, std::string& message) {
    Sheet* s = findSheet(table);
    if (!s) return message = std::format("no table {}", table), false;
    const bool ok = saveRow(*s, std::string(row));
    message = s->status;
    return ok;
}

namespace {
bool& inPlayFlag() {
    static bool on = [] {
        const nlohmann::json j = editorSettingsEntry("quick_tables_in_play");
        return j.is_boolean() && j.get<bool>();
    }();
    return on;
}
} // namespace

bool quickTablesInPlay() { return inPlayFlag(); }
void setQuickTablesInPlay(bool on) {
    inPlayFlag() = on;
    setEditorSettingsEntry("quick_tables_in_play", on);
}

bool dataTablesOpen() { return state().open; }
void setDataTablesOpen(bool open) { state().open = open; }

void dataTablesMenuItem() { ImGui::MenuItem("Data tables", nullptr, &state().open); }

void dataTablesWindow() {
    State& st = state();
    if (!st.open) {
        st.focused = false;
        return;
    }
    const float em = ImGui::GetFontSize();
    const ImVec2 screen = ImGui::GetMainViewport()->WorkSize; // never wider or taller than the window
    ImGui::SetNextWindowSize(ImVec2(std::min(em * 60.0f, screen.x * 0.9f), std::min(em * 26.0f, screen.y * 0.8f)), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    std::vector<Sheet>& list = sheets();
    bool anyDirty = false;
    for (const Sheet& s : list) anyDirty = anyDirty || s.dirty;
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse | (anyDirty ? ImGuiWindowFlags_UnsavedDocument : 0);
    if (!ImGui::Begin("Data tables###datatables", &st.open, flags)) {
        st.focused = false;
        ImGui::End();
        return;
    }
    dataTablesContents();
    ImGui::End();
}

void dataTablesContents() {
    State& st = state();
    if (st.focused) ImGui::SetNextFrameWantCaptureKeyboard(true); // the keyboard is the tables' (Ctrl+S saves the table, not the level)
    std::vector<Sheet>& list = sheets();
    st.focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
    if (list.empty()) ImGui::TextDisabled("No data tables loaded");
    if (ImGui::BeginTabBar("##tables")) {
        for (int i = 0; i < static_cast<int>(list.size()); ++i) {
            Sheet& s = list[static_cast<std::size_t>(i)];
            ImGuiTabItemFlags tf = s.dirty ? ImGuiTabItemFlags_UnsavedDocument : 0;
            if (st.selectTab == i) tf |= ImGuiTabItemFlags_SetSelected;
            if (ImGui::BeginTabItem(s.name.c_str(), nullptr, tf)) {
                st.current = i;
                sheetUi(s);
                ImGui::EndTabItem();
            }
        }
        st.selectTab = -1;
        ImGui::EndTabBar();
    }
}

void dataTablesQuickPanel() {
    bool inPlay = quickTablesInPlay();
    if (ImGui::Checkbox("Show in play", &inPlay)) setQuickTablesInPlay(inPlay);
    ImGui::SetItemTooltip("Keep this panel over the game after Quick Edit closes (Tab)");
    bool any = false;
    for (Sheet& s : sheets()) {
        DataTable& t = *tableOf(s);
        std::vector<int> rows;
        for (int r = 0; r < t.rowCount(); ++r)
            if (pinned(s.name, t.id(r))) rows.push_back(r);
        if (rows.empty()) continue;
        any = true;
        ImGui::PushID(s.name.c_str());
        if (ImGui::CollapsingHeader(s.name.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::BeginDisabled(!s.dirty);
            if (ImGui::SmallButton("Revert")) revert(s);
            ImGui::SetItemTooltip("Drop %s's tweaks: back to %s.csv. Saving is the studio's (Tweaks panel, a row at a time)", s.name.c_str(), s.name.c_str());
            ImGui::EndDisabled();
            const int columns = t.columnCount();
            const float em = ImGui::GetFontSize();
            if (columns > 0 && ImGui::BeginTable("##quick", columns, ImGuiTableFlags_ScrollX | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                                                         ImGuiTableFlags_SizingFixedFit, ImVec2(0.0f, 0.0f))) {
                ImGui::TableSetupScrollFreeze(1, 1);
                for (int c = 0; c < columns; ++c)
                    ImGui::TableSetupColumn(t.columnName(c).c_str(), ImGuiTableColumnFlags_WidthFixed,
                                            std::max(ImGui::CalcTextSize(t.columnName(c).c_str()).x + em, em * (c == 0 ? 6.0f : 4.5f)));
                ImGui::TableHeadersRow();
                for (const int r : rows) {
                    ImGui::TableNextRow();
                    ImGui::PushID(r);
                    for (int c = 0; c < columns; ++c) {
                        if (!ImGui::TableSetColumnIndex(c)) continue;
                        ImGui::PushID(c);
                        std::string was;
                        const Mark mark = markCell(s, t, r, c, was);
                        if (c == 0) {
                            bool pin = true;
                            if (ImGui::Checkbox("##unpin", &pin)) setPinned(s.name, t.id(r), false);
                            ImGui::SetItemTooltip("Unpin");
                            ImGui::SameLine();
                            ImGui::TextUnformatted(t.id(r).c_str());
                            wasTooltip(mark, was);
                        } else {
                            cellUi(s, t, r, c);
                            wasTooltip(mark, was);
                        }
                        ImGui::PopID();
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
        }
        ImGui::PopID();
    }
    if (!any) ImGui::TextDisabled("No pinned rows. Pin rows with the tick in the studio's Tables tab.");
}

namespace {
// A row of `s` as a form under its table's Save / Revert / Undo (the side panel, an inspector's).
void rowForm(Sheet& s, int row, const char* pickNote, std::string_view columns = {}) {
    DataTable& t = *tableOf(s);
    const float em = ImGui::GetFontSize();
    ImGui::Text("%s", s.name.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("%d rows, %d columns", t.rowCount(), t.columnCount());
    ImGui::BeginDisabled(!s.dirty);
    if (ImGui::Button("Save")) save(s);
    ImGui::SetItemTooltip("Write %s.csv to the source tree and next to the game", s.name.c_str());
    ImGui::SameLine();
    if (ImGui::Button("Revert")) revert(s);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(s.undo.empty());
    if (ImGui::Button("Undo")) undo(s);
    ImGui::EndDisabled();
    if (s.dirty) ImGui::TextColored(ImVec4(1.0f, 0.75f, 0.3f, 1.0f), "tweaked, not saved (%d cells)", changedCells(s));
    else ImGui::TextDisabled("saved");
    if (!s.status.empty()) ImGui::TextDisabled("%s", s.status.c_str());
    ImGui::Separator();
    if (row < 0 || row >= t.rowCount()) return ImGui::TextDisabled("%s", pickNote);
    ImGui::Text("Row  %s", t.id(row).c_str());
    if (!ImGui::BeginTable("##row", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) return;
    ImGui::TableSetupColumn("column", ImGuiTableColumnFlags_WidthFixed, em * 9.0f);
    ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
    const auto cellOf = [&](std::string_view column) {
        const int c = t.findColumn(column);
        return c < 0 ? std::string() : t.cell(row, c);
    };
    for (int c = 1; c < t.columnCount(); ++c) {
        if (!t.columnName(c).starts_with(columns)) continue;
        if (!tableColumnShown(s.name, t.columnName(c), cellOf)) continue; // not a field of the choice made
        const std::string locked = tableColumnLocked(s.name, t.columnName(c));
        ImGui::TableNextRow();
        ImGui::PushID(c);
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(t.columnName(c).c_str() + columns.size());
        if (const std::string& help = columnHelp(s.name, t.columnName(c)); !help.empty()) ImGui::SetItemTooltip("%s", help.c_str());
        ImGui::TableSetColumnIndex(1);
        std::string was;
        const Mark mark = markCell(s, t, row, c, was);
        ImGui::BeginDisabled(!locked.empty());
        cellUi(s, t, row, c);
        ImGui::EndDisabled();
        if (!locked.empty()) ImGui::SetItemTooltip("%s", locked.c_str());
        wasTooltip(mark, was);
        ImGui::PopID();
    }
    ImGui::EndTable();
}
} // namespace

void dataTablesRowPanel() {
    State& st = state();
    std::vector<Sheet>& list = sheets();
    if (list.empty() || st.current < 0 || st.current >= static_cast<int>(list.size())) return ImGui::TextDisabled("No data tables loaded");
    Sheet& s = list[static_cast<std::size_t>(st.current)];
    rowForm(s, s.selected, "Click a row's id to edit it here.");
}

void dataTablesRowForm(std::string_view table, std::string_view row, std::string_view columns) {
    if (!dataTablesRegistered()) return ImGui::TextDisabled("No data tables");
    Sheet* s = findSheet(table);
    if (!s || !tableOf(*s)) return ImGui::TextDisabled("No table %.*s", static_cast<int>(table.size()), table.data());
    ImGui::PushID(s->name.c_str());
    rowForm(*s, tableOf(*s)->findRow(row), std::format("{} has no row '{}'", s->name, row).c_str(), columns);
    ImGui::PopID();
}

} // namespace dangine
