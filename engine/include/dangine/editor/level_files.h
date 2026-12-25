#pragma once
// Level file management for the editor: the level list (assets/maps/*.json next to the game),
// new-level templates, recent files, and the ImGui Open / New dialogs. Self-contained: the
// editor calls these and does the loading / saving itself.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace dangine {

enum class LevelKind { Dungeon, Generated, Outdoor, Gallery, Unknown }; // Unknown: unreadable JSON
const char* levelKindName(LevelKind kind); // "dungeon", "generated", "outdoor", "gallery", "?"

struct LevelInfo {
    std::string name;      // file stem: what `level <name>` takes
    std::string title;     // the "name" key
    LevelKind kind = LevelKind::Unknown;
    std::string dims;      // "16 x 12" grid tiles, "80 x 80" terrain cells, or "" (generated / gallery)
    std::uintmax_t bytes = 0;
    std::filesystem::file_time_type modified{};
    bool inSource = false; // also in the source tree (dangine::sourceAssets()/maps)
};

std::filesystem::path levelsDir(); // <exe dir>/assets/maps
std::vector<LevelInfo> listLevels(); // sorted by name
bool validLevelName(const std::string& name); // [a-z0-9_]+
bool levelExists(const std::string& name);    // next to the game

struct NewLevelOptions {
    enum class Kind { Dungeon, Outdoor } kind = Kind::Dungeon;
    std::string title;     // the "name" key; empty: "New Level"
    int width = 16, height = 12; // dungeon grid tiles (min 5 x 5)
    int terrainSize = 40;        // outdoor terrain cells per side (cellSize 2 m; min 16)
};
// A valid, loadable level: a walled dungeon room with an 'S' spawn and an exit, or a small, gently
// rolling outdoor terrain with a "start". Keys are in the hand-written files' order.
nlohmann::ordered_json newLevelTemplate(const NewLevelOptions& opts);

// Recently opened levels, most recent first, at most kMax, stored as editor_recent.json next to
// the game. add() saves at once.
class RecentLevels {
public:
    static constexpr std::size_t kMax = 8;
    explicit RecentLevels(std::filesystem::path file = defaultFile());
    static std::filesystem::path defaultFile();
    void load();
    bool save() const;
    void add(const std::string& name); // moves it to the front; saves
    void remove(const std::string& name); // e.g. the file has gone; saves
    const std::vector<std::string>& names() const { return names_; }

private:
    std::filesystem::path file_;
    std::vector<std::string> names_;
};

// ImGui dialogs (modal popups), drawn every frame while `open`. They clear `open` when closed.
// Open: a filterable table of levels; returns true (with `chosen`) on double-click or Open.
bool openLevelDialog(bool& open, std::string& chosen);
// New: name ([a-z0-9_], an existing file needs confirming), title, kind and size; returns true
// on Create, with `opts` and `name` filled in (the caller builds newLevelTemplate(opts)).
bool newLevelDialog(bool& open, NewLevelOptions& opts, std::string& name);

} // namespace dangine
