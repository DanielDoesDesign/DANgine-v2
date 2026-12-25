#include "game_data.h"

#include <dangine/bbmodel.h>
#include <dangine/dangine.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <memory>
#include <system_error>

namespace fs = std::filesystem;

namespace {

struct Entry {
    std::string name;
    dangine::DataTable table;
    dangine::FileWatcher watcher;
};

const std::vector<std::string> kNames = {"weapons", "enemies", "npcs"};

fs::path exeDataDir() { return fs::path(dangine::executableDir()) / "assets" / "data"; }

fs::path sourceDataDir() {
#ifdef SANDBOX_SOURCE_ASSETS
    std::error_code ec;
    const fs::path dir = fs::path(SANDBOX_SOURCE_ASSETS) / "data";
    if (fs::is_directory(dir, ec)) return dir;
#endif
    return {};
}

// Loads in place: on failure the table keeps what it had (and its version, which only moves forward).
bool loadEntry(Entry& e, std::string* message = nullptr) {
    const fs::path path = gameTablePath(e.name);
    std::string error;
    const bool ok = e.table.load(path.string(), error);
    if (ok) {
        dangine::log::info("data: {} ({} rows) from {}", e.name, e.table.rowCount(), path.string());
        if (message) *message = std::format("{}: {} rows", e.name, e.table.rowCount());
    } else {
        dangine::log::warn("data: {}", error);
        if (message) *message = error;
    }
    e.watcher.watch(path);
    return ok;
}

std::vector<std::unique_ptr<Entry>>& entries() {
    static std::vector<std::unique_ptr<Entry>> all = [] {
        std::vector<std::unique_ptr<Entry>> v;
        for (const std::string& n : kNames) {
            auto e = std::make_unique<Entry>();
            e->name = n;
            loadEntry(*e);
            v.push_back(std::move(e));
        }
        return v;
    }();
    return all;
}

Entry* find(std::string_view name) {
    for (auto& e : entries()) {
        if (e->name == name) return e.get();
    }
    return nullptr;
}

} // namespace

const std::vector<std::string>& gameTableNames() { return kNames; }

dangine::DataTable* gameTable(std::string_view name) {
    Entry* e = find(name);
    return e ? &e->table : nullptr;
}

fs::path gameDataDir() {
    const fs::path source = sourceDataDir();
    return source.empty() ? exeDataDir() : source;
}

fs::path gameTablePath(std::string_view name) { return gameDataDir() / (std::string(name) + ".csv"); }

std::uint64_t gameDataVersion() {
    std::uint64_t v = 0;
    for (auto& e : entries()) v += e->table.version();
    return v;
}

bool reloadGameTable(std::string_view name, std::string& message) {
    Entry* e = find(name);
    if (!e) {
        message = std::format("no table '{}'", name);
        return false;
    }
    const bool ok = loadEntry(*e, &message);
    return ok;
}

int reloadGameData() {
    int n = 0;
    for (const std::string& name : kNames) {
        std::string message;
        n += reloadGameTable(name, message) ? 1 : 0;
    }
    return n;
}

bool saveGameTable(std::string_view name, std::string& message) {
    Entry* e = find(name);
    if (!e) {
        message = std::format("no table '{}'", name);
        return false;
    }
    std::vector<fs::path> targets;
    if (const fs::path source = sourceDataDir(); !source.empty()) targets.push_back(source / (std::string(name) + ".csv"));
    targets.push_back(exeDataDir() / (std::string(name) + ".csv"));
    std::error_code ec;
    for (const fs::path& p : targets) {
        fs::create_directories(p.parent_path(), ec);
        std::string error;
        if (!e->table.save(p.string(), error)) {
            message = error;
            dangine::log::warn("data: save failed: {}", error);
            return false;
        }
    }
    e->watcher.markSeen(); // our own write is not a change to reload
    message = std::format("saved {} ({} rows)", name, e->table.rowCount());
    dangine::log::info("data: {}", message);
    return true;
}

void pollGameData() {
    using clock = std::chrono::steady_clock;
    static clock::time_point next{};
    const clock::time_point now = clock::now();
    if (now < next) return;
    next = now + std::chrono::milliseconds(500);
    for (auto& e : entries()) {
        if (!e->watcher.changed()) continue;
        dangine::log::info("data: {} changed on disk, reloading", e->name);
        loadEntry(*e);
    }
}

void registerGameDataCommands() {
    using dangine::Console;
    Console& c = dangine::console();
    c.addCommand("data_tables", "list the data tables (assets/data/*.csv): rows, columns, file",
                 [](const Console::Args&, std::string& out) {
                     for (const std::string& n : kNames) {
                         const dangine::DataTable& t = *gameTable(n);
                         out += std::format("{}: {} rows, {} columns, {}\n", n, t.rowCount(), t.columnCount(),
                                            gameTablePath(n).string());
                     }
                 });
    c.addCommand("data_reload", "data_reload [table]: read the data tables from disk again (all, or one)",
                 [](const Console::Args& a, std::string& out) {
                     if (a.size() > 1) {
                         std::string message;
                         reloadGameTable(a[1], message);
                         out += message + "\n";
                         return;
                     }
                     out += std::format("reloaded {} of {} tables\n", reloadGameData(), kNames.size());
                 });
    c.addCommand("data_get", "data_get <table> <id> [column]: a row of a data table, or one cell",
                 [](const Console::Args& a, std::string& out) {
                     const dangine::DataTable* t = a.size() > 1 ? gameTable(a[1]) : nullptr;
                     if (!t || a.size() < 3) {
                         out += "usage: data_get <weapons|enemies|npcs> <id> [column]\n";
                         return;
                     }
                     const int row = t->findRow(a[2]);
                     if (row < 0) {
                         out += std::format("no row '{}' in {}\n", a[2], a[1]);
                         return;
                     }
                     if (a.size() > 3) {
                         out += t->getString(row, a[3]) + "\n";
                         return;
                     }
                     for (int col = 0; col < t->columnCount(); ++col) out += std::format("{} = {}\n", t->columnName(col), t->cell(row, col));
                 });
    c.addCommand("data_set", "data_set <table> <id> <column> <value>: change a cell in memory (live; data_save writes it)",
                 [](const Console::Args& a, std::string& out) {
                     dangine::DataTable* t = a.size() > 1 ? gameTable(a[1]) : nullptr;
                     if (!t || a.size() < 5) {
                         out += "usage: data_set <weapons|enemies|npcs> <id> <column> <value>\n";
                         return;
                     }
                     const int row = t->findRow(a[2]);
                     if (row < 0) {
                         out += std::format("no row '{}' in {}\n", a[2], a[1]);
                         return;
                     }
                     t->setString(row, a[3], a[4]);
                     out += std::format("{}.{}.{} = {}\n", a[1], a[2], a[3], a[4]);
                 });
    c.addCommand("data_save", "data_save <table>: write a data table to the source tree and next to the game",
                 [](const Console::Args& a, std::string& out) {
                     std::string message;
                     saveGameTable(a.size() > 1 ? a[1] : "", message);
                     out += message + "\n";
                 });
}

dangine::DataTableSource gameDataSource() {
    dangine::DataTableSource src;
    src.names = gameTableNames;
    src.table = gameTable;
    src.path = gameTablePath;
    src.save = saveGameTable;
    src.reload = reloadGameTable;
    src.helpFile = [] { return gameDataDir() / "README.md"; };
    // Weapons: "attack" / "attack2" choose a clip of the attack library (the held weapon plays it).
    src.choices = [](std::string_view table, std::string_view column) -> const std::vector<std::string>& {
        static const std::vector<std::string> none;
        static const std::vector<std::string> clips = [] {
            std::vector<std::string> out;
            dangine::ClipLibrary lib;
            std::string error;
            if (dangine::loadBbmodelClips("assets/anims/weapon_attacks.bbmodel", lib, error)) {
                for (const dangine::Clip& c : lib.clips) out.push_back(c.name);
                std::sort(out.begin(), out.end());
            }
            return out;
        }();
        return table == "weapons" && (column == "attack" || column == "attack2") ? clips : none;
    };
    return src;
}
