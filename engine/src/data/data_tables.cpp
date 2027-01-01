// The engine's data table store (data_tables.h).
#include <dangine/data_tables.h>

#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/tweaks.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <format>
#include <fstream>
#include <map>
#include <memory>
#include <ranges>
#include <sstream>

namespace dangine {

namespace fs = std::filesystem;

namespace {

struct Entry {
    DataTable table;
    bool loaded = false, failed = false;
    bool inFiles = false;         // bindTableToFiles: a folder of files, a row each
    std::string folder, section;  // assets/<folder>/<id>.json, the object under `section` ("" the top)
    std::uint64_t seen = ~0ull; // the version the callbacks last ran for
    std::vector<std::function<void(const DataTable&)>> listeners;
};

std::map<std::string, std::unique_ptr<Entry>, std::less<>>& entries() {
    static std::map<std::string, std::unique_ptr<Entry>, std::less<>> m;
    return m;
}

fs::path exeDataDir() { return fs::path(executableDir()) / "assets" / "data"; }
fs::path sourceDataDir() { return sourceAssets().empty() ? fs::path() : sourceAssets() / "data"; }
fs::path dataDir() {
    const fs::path source = sourceDataDir();
    std::error_code ec;
    return !source.empty() && fs::is_directory(source, ec) ? source : exeDataDir();
}

Entry& entryOf(std::string_view name) {
    auto& m = entries();
    auto it = m.find(name);
    if (it == m.end()) it = m.emplace(std::string(name), std::make_unique<Entry>()).first;
    return *it->second;
}

using Json = nlohmann::ordered_json;

fs::path assetsDir(const fs::path& base, const std::string& folder) { return base / "assets" / folder; }
// The folder a bound table reads: the source tree's when the game set one and it is there.
fs::path filesDir(const Entry& e) {
    std::error_code ec;
    if (!sourceAssets().empty() && fs::is_directory(sourceAssets() / e.folder, ec)) return sourceAssets() / e.folder;
    return assetsDir(executableDir(), e.folder);
}

bool readJson(const fs::path& path, Json& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out = Json::parse(in, nullptr, false);
    return !out.is_discarded();
}

const Json* sectionOf(const Json& file, const std::string& section) {
    if (section.empty()) return file.is_object() ? &file : nullptr;
    const auto it = file.find(section);
    return it != file.end() && it->is_object() ? &*it : nullptr;
}

// A JSON value as a cell's text (numbers as JSON writes them: the shortest that reads back).
std::string cellText(const Json& v) {
    if (v.is_string()) return v.get<std::string>();
    if (v.is_boolean()) return v.get<bool>() ? "true" : "false";
    if (v.is_null()) return "";
    return v.dump();
}

// A cell's text as a JSON value: true/false, a number when it reads whole as one, else text.
Json cellValue(const std::string& text) {
    if (text == "true") return true;
    if (text == "false") return false;
    const char* end = text.data() + text.size();
    if (!text.empty() && text.find_first_of(".eE") == std::string::npos) {
        long long i = 0;
        if (const auto r = std::from_chars(text.data(), end, i); r.ec == std::errc() && r.ptr == end) return i;
    }
    double d = 0.0;
    if (!text.empty() && text.front() != '+') {
        if (const auto r = std::from_chars(text.data(), end, d); r.ec == std::errc() && r.ptr == end) return d;
    }
    return text;
}

// The rows of a bound table, read from its files, as a table (column order: as first met).
bool readFiles(const Entry& e, DataTable& out, std::string& error) {
    if (!out.parse("id\n", error)) return false;
    std::vector<fs::path> files;
    std::error_code ec;
    for (const fs::directory_entry& f : fs::directory_iterator(filesDir(e), ec))
        if (f.is_regular_file() && f.path().extension() == ".json") files.push_back(f.path());
    if (ec) return error = std::format("no folder assets/{}", e.folder), false;
    std::sort(files.begin(), files.end());
    for (const fs::path& p : files) {
        Json j;
        if (!readJson(p, j)) {
            log::warn("data: {} does not read as JSON", p.string());
            continue;
        }
        const Json* sec = sectionOf(j, e.section);
        if (!sec) continue; // a file of the folder without this table's section
        const int row = out.addRow(p.stem().string());
        for (const auto& [key, v] : sec->items()) {
            if (v.is_object() || v.is_array()) continue;
            out.setCell(row, out.addColumn(key), cellText(v));
        }
    }
    return true;
}

// Each row's section into its file in `dir`, the rest of the file as it was (in `dir`, else where the
// table reads); a file whose section did not change is not written.
bool writeFiles(const Entry& e, const DataTable& t, const fs::path& dir, std::string& error) {
    std::error_code ec;
    fs::create_directories(dir, ec);
    for (int row = 0; row < t.rowCount(); ++row) {
        const fs::path path = dir / (t.id(row) + ".json");
        Json file = Json::object();
        if (!readJson(path, file)) readJson(filesDir(e) / (t.id(row) + ".json"), file);
        if (!file.is_object()) file = Json::object();
        Json& sec = e.section.empty() ? file : file[e.section];
        if (!sec.is_object()) sec = Json::object();
        const Json before = sec;
        for (int c = 1; c < t.columnCount(); ++c) {
            const std::string& text = t.cell(row, c);
            if (text.empty()) sec.erase(t.columnName(c));
            else sec[t.columnName(c)] = cellValue(text);
        }
        if (sec == before && fs::exists(path, ec)) continue;
        std::ofstream out(path, std::ios::binary);
        if (!out) return error = std::format("can't write {}", path.string()), false;
        out << file.dump(2) << "\n";
    }
    return true;
}

bool load(std::string_view name, Entry& e, std::string* message) {
    std::string error;
    const fs::path path = dataTablePath(name);
    e.loaded = true;
    if (e.inFiles) {
        DataTable read;
        e.failed = !readFiles(e, read, error) || !e.table.parse(read.serialize(), error); // parse: the version moves on
    } else {
        e.failed = !e.table.load(path.string(), error);
    }
    if (e.failed) log::warn("data: {}", error);
    else applyCellTweaks(name, e.table); // the edits not baked yet (tweaks.h)
    if (message) *message = e.failed ? error : std::format("reloaded {}", e.inFiles ? "assets/" + e.folder : path.filename().string());
    return !e.failed;
}

} // namespace

std::vector<std::string> dataTableNames() {
    std::vector<std::string> out;
    std::error_code ec;
    for (const fs::directory_entry& f : fs::directory_iterator(dataDir(), ec))
        if (f.is_regular_file() && f.path().extension() == ".csv") out.push_back(f.path().stem().string());
    for (const auto& [name, e] : entries())
        if (e->inFiles && std::find(out.begin(), out.end(), name) == out.end()) out.push_back(name);
    std::sort(out.begin(), out.end());
    return out;
}

fs::path dataTablePath(std::string_view name) {
    if (const auto it = entries().find(name); it != entries().end() && it->second->inFiles) return filesDir(*it->second);
    return dataDir() / (std::string(name) + ".csv");
}

void bindTableToFiles(std::string_view name, std::string_view folder, std::string_view section) {
    Entry& e = entryOf(name);
    e.inFiles = true, e.folder = std::string(folder), e.section = std::string(section);
    if (e.loaded) load(name, e, nullptr); // read before the binding: from the files now (the listeners at the next poll)
}

bool dataTableInFiles(std::string_view name) {
    const auto it = entries().find(name);
    return it != entries().end() && it->second->inFiles;
}

bool dataTableFileText(std::string_view name, std::string& out) {
    const auto it = entries().find(name);
    std::string error;
    if (it != entries().end() && it->second->inFiles) {
        DataTable read;
        if (!readFiles(*it->second, read, error)) return false;
        out = read.serialize();
        return true;
    }
    std::ifstream in(dataTablePath(name), std::ios::binary);
    if (!in) return false;
    std::ostringstream text;
    text << in.rdbuf();
    out = text.str();
    return true;
}

DataTable* dataTable(std::string_view name) {
    Entry& e = entryOf(name);
    if (!e.loaded) load(name, e, nullptr);
    return e.failed ? nullptr : &e.table;
}

bool saveDataTable(std::string_view name, std::string& message) {
    DataTable* t = dataTable(name);
    if (!t) return message = std::format("no table '{}'", name), false;
    return writeDataTable(name, *t, message);
}

bool writeDataTable(std::string_view name, const DataTable& table, std::string& message) {
    if (const auto it = entries().find(name); it != entries().end() && it->second->inFiles) {
        const Entry& e = *it->second;
        std::string error;
        if (!sourceAssets().empty() && !writeFiles(e, table, sourceAssets() / e.folder, error)) return message = error, false;
        if (!writeFiles(e, table, assetsDir(executableDir(), e.folder), error)) return message = error, false;
        message = std::format("saved assets/{}/ ({} files)", e.folder, table.rowCount());
        return true;
    }
    const DataTable* t = &table;
    std::vector<fs::path> targets;
    if (const fs::path source = sourceDataDir(); !source.empty()) targets.push_back(source / (std::string(name) + ".csv"));
    targets.push_back(exeDataDir() / (std::string(name) + ".csv"));
    std::error_code ec;
    for (const fs::path& p : targets) {
        fs::create_directories(p.parent_path(), ec);
        std::string error;
        if (!t->save(p.string(), error)) return message = error, false;
    }
    message = std::format("saved {}.csv", name);
    return true;
}

bool reloadDataTable(std::string_view name, std::string& message) { return load(name, entryOf(name), &message); }

void onDataTableChanged(std::string_view name, std::function<void(const DataTable&)> fn) {
    Entry& e = entryOf(name);
    if (!e.loaded) load(name, e, nullptr);
    if (!e.failed) fn(e.table);
    e.listeners.push_back(std::move(fn));
    e.seen = e.table.version();
}

namespace {
std::map<std::string, const TypeInfo*, std::less<>>& tableTypes() {
    static std::map<std::string, const TypeInfo*, std::less<>> m;
    return m;
}
} // namespace

void reflectTable(std::string_view name, const TypeInfo& type) { tableTypes()[std::string(name)] = &type; }

namespace {
// "table/column" -> the choice list's name.
std::map<std::string, std::string, std::less<>>& columnChoices() {
    static std::map<std::string, std::string, std::less<>> m;
    return m;
}
} // namespace

void setTableColumnChoices(std::string_view table, std::string_view column, std::string_view list) {
    columnChoices()[std::format("{}/{}", table, column)] = std::string(list);
}

std::string tableColumnChoices(std::string_view table, std::string_view column) {
    const auto it = columnChoices().find(std::format("{}/{}", table, column));
    return it == columnChoices().end() ? std::string() : it->second;
}

namespace {
// "table/column" -> the asset kinds it takes ("sheet", "model,image").
std::map<std::string, std::string, std::less<>>& columnAssets() {
    static std::map<std::string, std::string, std::less<>> m;
    return m;
}
} // namespace

void setTableColumnAsset(std::string_view table, std::string_view column, std::string_view kinds) {
    columnAssets()[std::format("{}/{}", table, column)] = std::string(kinds);
}

std::string tableColumnAsset(std::string_view table, std::string_view column) {
    const auto it = columnAssets().find(std::format("{}/{}", table, column));
    return it == columnAssets().end() ? std::string() : it->second;
}

namespace {
struct ShownWhen {
    std::string column;
    std::vector<std::string> values;
};
std::map<std::string, ShownWhen, std::less<>>& columnShownWhen() {
    static std::map<std::string, ShownWhen, std::less<>> m;
    return m;
}
std::map<std::string, std::string, std::less<>>& columnLocked() {
    static std::map<std::string, std::string, std::less<>> m;
    return m;
}
} // namespace

void setTableColumnShownWhen(std::string_view table, std::string_view column, std::string_view whenColumn, std::string_view values) {
    ShownWhen w{std::string(whenColumn), {}};
    for (const auto part : std::views::split(values, ','))
        w.values.emplace_back(std::string_view(part.begin(), part.end()));
    columnShownWhen()[std::format("{}/{}", table, column)] = std::move(w);
}

bool tableColumnShown(std::string_view table, std::string_view column, const std::function<std::string(std::string_view)>& cell) {
    const auto it = columnShownWhen().find(std::format("{}/{}", table, column));
    if (it == columnShownWhen().end()) return true;
    return std::ranges::find(it->second.values, cell(it->second.column)) != it->second.values.end();
}

void setTableColumnLocked(std::string_view table, std::string_view column, std::string_view note) {
    columnLocked()[std::format("{}/{}", table, column)] = std::string(note);
}

std::string tableColumnLocked(std::string_view table, std::string_view column) {
    const auto it = columnLocked().find(std::format("{}/{}", table, column));
    return it == columnLocked().end() ? std::string() : it->second;
}

const TypeInfo* tableType(std::string_view name) {
    const auto it = tableTypes().find(name);
    return it == tableTypes().end() ? nullptr : it->second;
}

void pollDataTables() {
    for (auto& [name, e] : entries()) {
        if (!e->loaded || e->failed || e->table.version() == e->seen) continue;
        e->seen = e->table.version();
        for (const auto& fn : e->listeners) fn(e->table);
    }
}

} // namespace dangine
