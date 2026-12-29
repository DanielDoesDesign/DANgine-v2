#pragma once
// The engine log (docs/engine/log.md), after Squadfare's G_Logger: every line has a level and a
// category; a category has a minimum level for every output, and each output (the console window,
// stdout, a file, the HUD) has its own minimum level and categories on or off. Thread-safe; the
// lines stay in a ring buffer (the console window, MCP's engine_log). Stdout and the file go
// through spdlog.
#include <cstddef>
#include <array>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine::log {

// Severity of a log line.
enum class Level { Debug, Info, Warn, Error };

// Where lines go. Console: the drop-down console window; Hud: a few lines over the game.
enum class Output { Console, Stdout, File, Hud };
inline constexpr int kOutputCount = 4;

// One line, as kept in the ring buffer.
struct Entry {
    std::uint64_t seq = 0; // 1, 2, ... in the order written
    double time = 0.0;     // seconds since the engine started
    Level level = Level::Info;
    std::string category;  // "general" when none was given
    std::string text;
    int repeats = 1;       // the same line again soon after: folded into this one (moved to the end, a new seq)
    std::uint64_t entity = 0; // the entity the line is about (Channel::at), 0: none
    std::uint32_t clock = 0;  // the local time of day it was written, in seconds since midnight (a HUD's [HH:MM:SS])
};

// Writes a line: the ring buffer and every output whose filters pass it. Prefer the helpers below.
void write(Level level, std::string_view message); // category "general"
void write(Level level, std::string_view category, std::string_view message, std::uint64_t entity = 0);

// "[    1.234] INFO  [LEVEL #24] text" (no tag for "general" without an entity; " (x3)" when folded).
std::string format(const Entry& e);

// The most recent `count` lines (formatted), oldest first; lines not containing `filter` are skipped.
std::vector<std::string> tail(std::size_t count, std::string_view filter = {});
// The kept lines after `afterSeq`, oldest first (at most the newest `max`).
std::vector<Entry> entries(std::uint64_t afterSeq = 0, std::size_t max = 4000);
// The newest line's seq (0 before any): a cursor for entries(afterSeq).
std::uint64_t lastSeq();
// Lines written at each level since start (repeats included), indexed by Level.
std::array<std::uint64_t, 4> counts();
// The HUD output's newest lines (64 at most), until clearHud: data for the game, which draws them on
// its HUD (Squadfare's log panel shows `log_hud_lines` of them). A folded repeat is not a new line.
std::vector<Entry> hudEntries();
// The newest HUD line's seq (0 when there is none): read hudEntries again only when it changes.
std::uint64_t hudSeq();
void clearHud();

// A line's time, measured over a scope: logged when it ends ("<what>: 12.3 ms"), unless under
// `minMs` or cancelled. From Channel::timed.
class Timed {
public:
    Timed(std::string_view category, std::string what, double minMs, std::uint64_t entity = 0);
    ~Timed();
    Timed(const Timed&) = delete;
    Timed& operator=(const Timed&) = delete;
    double ms() const;          // so far
    void cancel() { what_.clear(); }

private:
    std::string_view category_;
    std::string what_;
    double minMs_ = 0.0, start_ = 0.0;
    std::uint64_t entity_ = 0;
};

// A category's lines about one entity: kCombatLog.at(e).info("hit for {}", n) -> [COMBAT #24].
struct About {
    std::string_view name;
    std::uint64_t entity = 0;
    template <class... Args> void debug(std::format_string<Args...> fmt, Args&&... args) const {
        write(Level::Debug, name, std::format(fmt, std::forward<Args>(args)...), entity);
    }
    template <class... Args> void info(std::format_string<Args...> fmt, Args&&... args) const {
        write(Level::Info, name, std::format(fmt, std::forward<Args>(args)...), entity);
    }
    template <class... Args> void warn(std::format_string<Args...> fmt, Args&&... args) const {
        write(Level::Warn, name, std::format(fmt, std::forward<Args>(args)...), entity);
    }
    template <class... Args> void error(std::format_string<Args...> fmt, Args&&... args) const {
        write(Level::Error, name, std::format(fmt, std::forward<Args>(args)...), entity);
    }
};

// A category's helpers: constexpr log::Channel kLevelLog{"level"}; kLevelLog.info("{} tiles", n).
struct Channel {
    std::string_view name;
    // Lines about an entity (log about <id>, log focus <id>).
    About at(std::uint64_t entity) const { return {name, entity}; }
    // auto t = kLevelLog.timed("command models"); logs "command models: 812.4 ms" at the scope's end
    // (info; nothing when under minMs).
    Timed timed(std::string what, double minMs = 0.0) const { return Timed(name, std::move(what), minMs); }
    template <class... Args> void debug(std::format_string<Args...> fmt, Args&&... args) const {
        write(Level::Debug, name, std::format(fmt, std::forward<Args>(args)...));
    }
    template <class... Args> void info(std::format_string<Args...> fmt, Args&&... args) const {
        write(Level::Info, name, std::format(fmt, std::forward<Args>(args)...));
    }
    template <class... Args> void warn(std::format_string<Args...> fmt, Args&&... args) const {
        write(Level::Warn, name, std::format(fmt, std::forward<Args>(args)...));
    }
    template <class... Args> void error(std::format_string<Args...> fmt, Args&&... args) const {
        write(Level::Error, name, std::format(fmt, std::forward<Args>(args)...));
    }
};

// std::format style helpers in the "general" category, e.g. log::info("loaded {} meshes", n).
template <class... Args> void debug(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Debug, std::format(fmt, std::forward<Args>(args)...));
}
template <class... Args> void info(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Info, std::format(fmt, std::forward<Args>(args)...));
}
template <class... Args> void warn(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Warn, std::format(fmt, std::forward<Args>(args)...));
}
template <class... Args> void error(std::format_string<Args...> fmt, Args&&... args) {
    write(Level::Error, std::format(fmt, std::forward<Args>(args)...));
}

// ---- Filters ----
// A category's minimum level, across every output (G_Logger's CATEGORY_MIN_LEVELS); a line below
// it is not even kept. Categories without one pass at every level.
void setCategoryLevel(std::string_view category, Level min);
// The categories met so far or given a level: name, its minimum level (Debug when none).
std::vector<std::pair<std::string, Level>> categories();

void setOutputEnabled(Output o, bool on);
bool outputEnabled(Output o);
void setOutputLevel(Output o, Level min);
Level outputLevel(Output o);
// A category on or off for one output. A category not set is on, except on the HUD (off).
void setOutputCategory(Output o, std::string_view category, bool on);
bool outputCategory(Output o, std::string_view category);
// The output's default level, and every category back to its default.
void resetOutput(Output o);
// True when a line of this level and category reaches the output (its category's minimum, the
// output's level and its category switch).
bool passes(Output o, Level level, std::string_view category);

// The file output's path (relative paths are from the executable's folder; default logs/game.log).
void setFilePath(std::string path);
const std::string& filePath();
void clearFile(); // empties it

const char* levelName(Level level);          // "debug", "info", "warning", "error"
bool parseLevel(std::string_view s, Level& out);
const char* outputName(Output o);            // "console", "stdout", "file", "hud"
bool parseOutput(std::string_view s, Output& out);

// ---- Breaks and focus ----
// `log break <text>`: the first line containing `pattern` (as format() writes it) after it is set
// becomes the hit; the engine pauses the game after the tick that wrote it. Empty: off.
void setBreak(std::string pattern);
std::string breakPattern();
int breakHits();
// The line that hit, once (the engine takes it each tick).
std::optional<std::string> takeBreakHit();
// `log focus <entity>`: the console window shows only lines about it (0: all).
void setFocus(std::uint64_t entity);
std::uint64_t focus();

// The `log` console command and the cvar log_hud_lines; the engine calls it at start.
void registerLogCommands();

} // namespace dangine::log
