#pragma once
// Level file management for the editor: the level list (assets/maps/<name><the game's extension> next to
// the game), recent files, and the studio's Open level, New level and Level info dialogs, which go by the
// game's level format (levels.h LevelFiles: its kind and size words, its metadata fields). The editor
// calls these and does the loading / saving itself.
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace dangine {

struct LevelInfo {
    std::string name;      // file stem: what `level <name>` takes
    std::string title;     // its metadata's title (readLevelMeta)
    std::string kind;      // the game's word for it (levelKindOf: "level" by default; "?" unreadable)
    std::string dims;      // the game's size for it (levelSizeOf; "" by default)
    std::uintmax_t bytes = 0;
    std::filesystem::file_time_type modified{};
    bool inSource = false; // also in the source tree (dangine::sourceAssets()/maps)
};

std::filesystem::path levelsDir(); // <exe dir>/assets/maps
std::vector<LevelInfo> listLevels(); // sorted by name
bool validLevelName(const std::string& name); // [a-z0-9_]+
bool levelExists(const std::string& name);    // next to the game

// The sandbox's level templates (parked with it; its level format moves to game/sandbox/src/levels/
// when it comes back): a walled dungeon room with an 'S' spawn and an exit, or a small, gently rolling
// outdoor terrain with a "start". Not offered by the studio's New level.
struct NewLevelOptions {
    enum class Kind { Dungeon, Outdoor } kind = Kind::Dungeon;
    std::string title;     // the "name" key; empty: "New Level"
    int width = 16, height = 12; // dungeon grid tiles (min 5 x 5)
    int terrainSize = 40;        // outdoor terrain cells per side (cellSize 2 m; min 16)
};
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
// New: the file name ([a-z0-9_], an existing file needs confirming) and the game's metadata fields;
// returns true on Create, with `name` and `meta` filled in (the caller builds newLevelDocument).
bool newLevelDialog(bool& open, std::string& name, nlohmann::ordered_json& meta);
// Level info: the open level's metadata fields, edited in `doc` (the level's document); true when OK
// changed them.
bool levelInfoDialog(bool& open, nlohmann::ordered_json& doc);

} // namespace dangine
