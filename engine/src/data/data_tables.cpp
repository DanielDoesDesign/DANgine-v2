// The engine's data table store (data_tables.h).
#include <dangine/data_tables.h>

#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/tweaks.h>

#include <algorithm>
#include <format>
#include <map>
#include <memory>

namespace dangine {

namespace fs = std::filesystem;

namespace {

struct Entry {
    DataTable table;
    bool loaded = false, failed = false;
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

bool load(std::string_view name, Entry& e, std::string* message) {
    std::string error;
    const fs::path path = dataTablePath(name);
    e.loaded = true;
    e.failed = !e.table.load(path.string(), error);
    if (e.failed) log::warn("data: {}", error);
    else applyCellTweaks(name, e.table); // the edits not baked yet (tweaks.h)
    if (message) *message = e.failed ? error : std::format("reloaded {}", path.filename().string());
    return !e.failed;
}

} // namespace

std::vector<std::string> dataTableNames() {
    std::vector<std::string> out;
    std::error_code ec;
    for (const fs::directory_entry& f : fs::directory_iterator(dataDir(), ec))
        if (f.is_regular_file() && f.path().extension() == ".csv") out.push_back(f.path().stem().string());
    std::sort(out.begin(), out.end());
    return out;
}

fs::path dataTablePath(std::string_view name) { return dataDir() / (std::string(name) + ".csv"); }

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
