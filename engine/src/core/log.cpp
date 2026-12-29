// The engine log (log.h, docs/engine/log.md): levels, categories and outputs after Squadfare's
// G_Logger; stdout and the file go through spdlog.
#include <dangine/log.h>

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/files.h>

#include <nlohmann/json.hpp>
#include <spdlog/logger.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>

namespace dangine::log {
namespace {

constexpr std::size_t kMaxLines = 4000;
constexpr std::string_view kGeneral = "general";

// The local time of day, in seconds since midnight (G_Logger stamps its lines with the system clock).
std::uint32_t clockNow() {
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    return static_cast<std::uint32_t>(local.tm_hour * 3600 + local.tm_min * 60 + local.tm_sec);
}

struct OutputState {
    bool enabled = true;
    Level min = Level::Debug;
    std::map<std::string, bool, std::less<>> categories; // set ones only
};

// The defaults of each output (G_Logger: the HUD starts at info and with every category off).
OutputState defaults(Output o) {
    OutputState s;
    if (o == Output::File) s.enabled = false; // `log toggle_output file`
    if (o == Output::Hud) s.min = Level::Info;
    return s;
}

struct State {
    std::mutex mutex;
    std::deque<Entry> lines, hud;
    std::uint64_t seq = 0;
    std::array<std::uint64_t, 4> counts{};
    std::string breakPattern;
    std::optional<std::string> breakHit;
    int breakHits = 0;
    std::uint64_t focus = 0;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    std::array<OutputState, kOutputCount> outputs{defaults(Output::Console), defaults(Output::Stdout), defaults(Output::File),
                                                  defaults(Output::Hud)};
    std::map<std::string, Level, std::less<>> categoryMin; // set ones only
    std::map<std::string, bool, std::less<>> seen;          // every category written
    std::shared_ptr<spdlog::logger> out, err, file;
    std::string filePath = "logs/game.log";
};

State& state() {
    static State s;
    return s;
}

spdlog::level::level_enum spdLevel(Level l) {
    switch (l) {
    case Level::Debug: return spdlog::level::debug;
    case Level::Info: return spdlog::level::info;
    case Level::Warn: return spdlog::level::warn;
    case Level::Error: return spdlog::level::err;
    }
    return spdlog::level::info;
}

std::shared_ptr<spdlog::logger> makeLogger(const char* name, spdlog::sink_ptr sink) {
    auto l = std::make_shared<spdlog::logger>(name, std::move(sink));
    l->set_pattern("%^%v%$"); // the line is formatted already; the level colours all of it
    l->set_level(spdlog::level::trace);
    l->flush_on(spdlog::level::trace); // a crash must not swallow the lines that lead up to it
    return l;
}

std::filesystem::path resolved(const std::string& path) {
    const std::filesystem::path p(path);
    return p.is_absolute() ? p : std::filesystem::path(executableDir()) / p;
}

// With the lock held.
bool passesLocked(const State& s, Output o, Level level, std::string_view category) {
    const OutputState& out = s.outputs[static_cast<std::size_t>(o)];
    if (!out.enabled || level < out.min) return false;
    if (const auto c = out.categories.find(category); c != out.categories.end()) return c->second;
    return o != Output::Hud;
}
bool keptLocked(const State& s, Level level, std::string_view category) {
    const auto m = s.categoryMin.find(category);
    return m == s.categoryMin.end() || level >= m->second;
}

const char* tagName(Level level) {
    switch (level) {
    case Level::Debug: return "DEBUG";
    case Level::Info: return "INFO ";
    case Level::Warn: return "WARN ";
    case Level::Error: return "ERROR";
    }
    return "?";
}

} // namespace

std::string format(const Entry& e) {
    const std::string times = e.repeats > 1 ? std::format(" (x{})", e.repeats) : std::string();
    const std::string about = e.entity ? std::format("#{}", e.entity) : std::string();
    if (e.category == kGeneral && !e.entity) return std::format("[{:9.3f}] {} {}{}", e.time, tagName(e.level), e.text, times);
    std::string tag = e.category == kGeneral ? std::string() : e.category;
    std::transform(tag.begin(), tag.end(), tag.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (!about.empty()) tag += (tag.empty() ? "" : " ") + about;
    return std::format("[{:9.3f}] {} [{}] {}{}", e.time, tagName(e.level), tag, e.text, times);
}

static double secondsNow() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - state().start).count(); }

Timed::Timed(std::string_view category, std::string what, double minMs, std::uint64_t entity)
    : category_(category), what_(std::move(what)), minMs_(minMs), start_(secondsNow()), entity_(entity) {}
Timed::~Timed() {
    const double t = ms();
    if (!what_.empty() && t >= minMs_) write(Level::Info, category_, std::format("{}: {:.1f} ms", what_, t), entity_);
}
double Timed::ms() const { return (secondsNow() - start_) * 1000.0; }

void setBreak(std::string pattern) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.breakPattern = std::move(pattern);
    s.breakHit.reset();
    s.breakHits = 0;
}
std::string breakPattern() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return s.breakPattern;
}
int breakHits() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return s.breakHits;
}
std::optional<std::string> takeBreakHit() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::optional<std::string> hit = std::move(s.breakHit);
    s.breakHit.reset();
    return hit;
}
void setFocus(std::uint64_t entity) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.focus = entity;
}
std::uint64_t focus() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return s.focus;
}

std::uint64_t lastSeq() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return s.seq;
}

std::array<std::uint64_t, 4> counts() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return s.counts;
}

void write(Level level, std::string_view message) { write(level, kGeneral, message); }

void write(Level level, std::string_view category, std::string_view message, std::uint64_t entity) {
    State& s = state();
    if (category.empty()) category = kGeneral;
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - s.start).count();
    std::lock_guard lock(s.mutex);
    if (const auto it = s.seen.find(category); it == s.seen.end()) s.seen.emplace(std::string(category), true);
    if (!keptLocked(s, level, category)) return;
    ++s.counts[static_cast<std::size_t>(level)];
    Entry e{++s.seq, t, level, std::string(category), std::string(message), 1, entity, clockNow()};
    // The same line among the last few: folded into it, moved to the end with a new seq (a reader's
    // `since` cursor still sees it). Stdout and the file print the first, then x10, x100, ...
    bool folded = false;
    const std::size_t look = std::min<std::size_t>(s.lines.size(), 8);
    for (std::size_t k = 0; k < look; ++k) {
        auto it = s.lines.end() - 1 - static_cast<std::ptrdiff_t>(k);
        if (it->level != level || it->text != message || it->category != category || it->entity != entity) continue;
        e.repeats = it->repeats + 1;
        s.lines.erase(it);
        folded = true;
        break;
    }
    bool print = !folded;
    for (int p = 10; folded && p <= e.repeats; p *= 10) print = print || e.repeats == p;
    const bool toStdout = print && passesLocked(s, Output::Stdout, level, category), toFile = print && passesLocked(s, Output::File, level, category);
    if (toStdout || toFile) {
        const std::string line = format(e);
        if (toStdout) {
            auto& sink = level >= Level::Warn ? s.err : s.out;
            if (!sink) sink = level >= Level::Warn ? makeLogger("stderr", std::make_shared<spdlog::sinks::stderr_color_sink_mt>())
                                                   : makeLogger("stdout", std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
            sink->log(spdLevel(level), line);
        }
        if (toFile) {
            if (!s.file) {
                try {
                    s.file = makeLogger("file", std::make_shared<spdlog::sinks::rotating_file_sink_mt>(resolved(s.filePath).string(), 5u << 20, 3));
                } catch (const spdlog::spdlog_ex&) {
                    s.outputs[static_cast<std::size_t>(Output::File)].enabled = false; // cannot open it: off, not every line failing
                }
            }
            if (s.file) s.file->log(spdLevel(level), line);
        }
    }
    if (!folded && passesLocked(s, Output::Hud, level, category)) {
        s.hud.push_back(e);
        while (s.hud.size() > 64) s.hud.pop_front(); // the view shows the newest log_hud_lines
    }
    // log break: the first match since it was set (its own notice, category log_break, never matches).
    if (!s.breakPattern.empty() && !s.breakHit && category != "log_break") {
        std::string line = format(e);
        if (line.find(s.breakPattern) != std::string::npos) s.breakHit = std::move(line), ++s.breakHits;
    }
    s.lines.push_back(std::move(e));
    if (s.lines.size() > kMaxLines) s.lines.pop_front();
}

std::vector<std::string> tail(std::size_t count, std::string_view filter) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::vector<std::string> out;
    for (auto it = s.lines.rbegin(); it != s.lines.rend() && out.size() < count; ++it) {
        std::string line = format(*it);
        if (filter.empty() || line.find(filter) != std::string::npos) out.push_back(std::move(line));
    }
    return {out.rbegin(), out.rend()};
}

std::vector<Entry> entries(std::uint64_t afterSeq, std::size_t max) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::vector<Entry> out;
    for (auto it = s.lines.rbegin(); it != s.lines.rend() && out.size() < max && it->seq > afterSeq; ++it) out.push_back(*it);
    return {out.rbegin(), out.rend()};
}

std::vector<Entry> hudEntries() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return {s.hud.begin(), s.hud.end()};
}

std::uint64_t hudSeq() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return s.hud.empty() ? 0 : s.hud.back().seq;
}

void clearHud() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.hud.clear();
}

void setCategoryLevel(std::string_view category, Level min) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.categoryMin.insert_or_assign(std::string(category), min);
}

std::vector<std::pair<std::string, Level>> categories() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::map<std::string, Level, std::less<>> all;
    for (const auto& [name, on] : s.seen) all.emplace(name, Level::Debug);
    for (const auto& [name, min] : s.categoryMin) all.insert_or_assign(name, min);
    return {all.begin(), all.end()};
}

void setOutputEnabled(Output o, bool on) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.outputs[static_cast<std::size_t>(o)].enabled = on;
}
bool outputEnabled(Output o) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return s.outputs[static_cast<std::size_t>(o)].enabled;
}
void setOutputLevel(Output o, Level min) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.outputs[static_cast<std::size_t>(o)].min = min;
}
Level outputLevel(Output o) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return s.outputs[static_cast<std::size_t>(o)].min;
}
void setOutputCategory(Output o, std::string_view category, bool on) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.outputs[static_cast<std::size_t>(o)].categories.insert_or_assign(std::string(category), on);
}
bool outputCategory(Output o, std::string_view category) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    const OutputState& out = s.outputs[static_cast<std::size_t>(o)];
    if (const auto c = out.categories.find(category); c != out.categories.end()) return c->second;
    return o != Output::Hud;
}
void resetOutput(Output o) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    const bool enabled = s.outputs[static_cast<std::size_t>(o)].enabled;
    s.outputs[static_cast<std::size_t>(o)] = defaults(o);
    s.outputs[static_cast<std::size_t>(o)].enabled = enabled; // toggle_output's business
}
bool passes(Output o, Level level, std::string_view category) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    return keptLocked(s, level, category) && passesLocked(s, o, level, category);
}

void setFilePath(std::string path) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.file.reset(); // reopened at the next line
    s.filePath = std::move(path);
    std::error_code ec;
    std::filesystem::create_directories(resolved(s.filePath).parent_path(), ec);
}
const std::string& filePath() { return state().filePath; }
void clearFile() {
    State& s = state();
    std::lock_guard lock(s.mutex);
    s.file.reset();
    std::error_code ec;
    std::filesystem::resize_file(resolved(s.filePath), 0, ec);
}

const char* levelName(Level level) {
    switch (level) {
    case Level::Debug: return "debug";
    case Level::Info: return "info";
    case Level::Warn: return "warning";
    case Level::Error: return "error";
    }
    return "?";
}
bool parseLevel(std::string_view s, Level& out) {
    if (s == "debug") return out = Level::Debug, true;
    if (s == "info") return out = Level::Info, true;
    if (s == "warning" || s == "warn") return out = Level::Warn, true;
    if (s == "error") return out = Level::Error, true;
    return false;
}
const char* outputName(Output o) {
    constexpr const char* names[] = {"console", "stdout", "file", "hud"};
    return names[static_cast<int>(o)];
}
bool parseOutput(std::string_view s, Output& out) {
    for (int i = 0; i < kOutputCount; ++i)
        if (s == outputName(static_cast<Output>(i))) return out = static_cast<Output>(i), true;
    if (s == "limbo") return out = Output::Console, true; // the source's names
    if (s == "godot") return out = Output::Stdout, true;
    return false;
}

void registerLogCommands() {
    addStatus("log", [] {
        const std::array<std::uint64_t, 4> n = counts();
        nlohmann::json recent = nlohmann::json::array();
        const std::vector<Entry> all = entries(0, kMaxLines);
        for (auto it = all.rbegin(); it != all.rend() && recent.size() < 5; ++it)
            if (it->level >= Level::Warn) recent.insert(recent.begin(), format(*it));
        return nlohmann::json{{"warnings", n[2]}, {"errors", n[3]}, {"last_seq", lastSeq()}, {"recent_problems", recent}};
    });
    cvars().add("log_hud_lines", "5", "lines the HUD log shows (log.h)");
    const char* help =
        "log [n]: the last n lines (10). log about <entity> [n]: the lines about an entity; log focus <entity>|off: the console window shows only those; log break <text>|off: pause after the tick that writes a matching line. log toggle_output <console|stdout|file|hud>; log filter <output> level <debug|info|warning|error>; "
        "log filter <output> category <name> <enable|disable>; log show_filters <output>; log reset_filters <output>; "
        "log category <name> <level> (every output); log categories; log set_file_path <path>; log clear_file; "
        "log set_hud_lines <n>; log clear_hud; log write <level> <category> <text>. --json: lines, about, categories and show_filters answer in JSON";
    console().addCommand("log", help, [](const Console::Args& in, std::string& out) {
        bool asJson = false;
        const Console::Args a = Console::withoutFlag(in, "--json", asJson);
        const auto entryJson = [](const Entry& e) {
            nlohmann::json j{{"seq", e.seq}, {"time", std::round(e.time * 1000.0) / 1000.0}, {"level", levelName(e.level)}, {"category", e.category}, {"text", e.text}};
            if (e.repeats > 1) j["repeats"] = e.repeats;
            if (e.entity) j["entity"] = e.entity;
            return j;
        };
        const auto lines = [&](std::size_t n, std::uint64_t entity) { // the newest n (about one entity when given)
            const std::vector<Entry> all = entries(0, kMaxLines);
            std::vector<const Entry*> picked;
            for (auto it = all.rbegin(); it != all.rend() && picked.size() < n; ++it)
                if (!entity || it->entity == entity) picked.push_back(&*it);
            nlohmann::json arr = nlohmann::json::array();
            for (auto it = picked.rbegin(); it != picked.rend(); ++it) {
                if (asJson) arr.push_back(entryJson(**it));
                else out += format(**it) + "\n";
            }
            if (asJson) out += arr.dump(1) + "\n";
        };
        const auto output = [&](std::size_t i, Output& o) {
            if (a.size() > i && parseOutput(a[i], o)) return true;
            out += "use an output: console, stdout, file or hud\n";
            return false;
        };
        const auto level = [&](std::size_t i, Level& l) {
            if (a.size() > i && parseLevel(a[i], l)) return true;
            out += "use a level: debug, info, warning or error\n";
            return false;
        };
        const std::string sub = a.size() > 1 ? a[1] : "";
        Output o{};
        Level l{};
        if (sub.empty() || std::isdigit(static_cast<unsigned char>(sub[0]))) {
            lines(sub.empty() ? 10 : static_cast<std::size_t>(std::max(1, std::atoi(sub.c_str()))), 0);
        } else if (sub == "about") {
            const std::uint64_t entity = a.size() > 2 ? std::strtoull(a[2].c_str(), nullptr, 10) : 0;
            if (!entity) return void(out += "usage: log about <entity> [n]\n");
            lines(a.size() > 3 ? static_cast<std::size_t>(std::max(1, std::atoi(a[3].c_str()))) : 30, entity);
        } else if (sub == "focus") {
            const std::uint64_t entity = a.size() > 2 && a[2] != "off" ? std::strtoull(a[2].c_str(), nullptr, 10) : 0;
            setFocus(entity);
            out += entity ? std::format("the console window shows only lines about entity {} (log focus off)\n", entity) : "focus off\n";
        } else if (sub == "break") {
            if (a.size() < 3) {
                const std::string p = breakPattern();
                return void(out += p.empty() ? "no log break (log break <text>)\n" : std::format("log break on '{}', {} hit(s)\n", p, breakHits()));
            }
            std::string text;
            for (std::size_t i = 2; i < a.size(); ++i) text += (i > 2 ? " " : "") + a[i];
            if (text == "off") text.clear();
            setBreak(text);
            out += text.empty() ? "log break off\n" : std::format("the game pauses after the tick that writes a line containing '{}' (log break off)\n", text);
        } else if (sub == "toggle_output") {
            if (!output(2, o)) return;
            setOutputEnabled(o, !outputEnabled(o));
            out += std::format("{} output {}\n", outputName(o), outputEnabled(o) ? "enabled" : "disabled");
            if (o == Output::File && outputEnabled(o)) out += std::format("writing {}\n", resolved(filePath()).generic_string());
        } else if (sub == "filter") {
            if (!output(2, o)) return;
            const std::string kind = a.size() > 3 ? a[3] : "";
            if (kind == "level") {
                if (!level(4, l)) return;
                setOutputLevel(o, l);
                out += std::format("{} output minimum level set to {}\n", outputName(o), levelName(l));
            } else if (kind == "category" && a.size() > 5) {
                const bool on = a[5] == "enable";
                setOutputCategory(o, a[4], on);
                out += std::format("{} category {} {} for the output\n", outputName(o), a[4], on ? "enabled" : "disabled");
            } else out += "usage: log filter <output> level <level> | log filter <output> category <name> <enable|disable>\n";
        } else if (sub == "show_filters") {
            if (!output(2, o)) return;
            if (asJson) {
                nlohmann::json cats = nlohmann::json::object();
                for (const auto& [name, min] : categories()) cats[name] = outputCategory(o, name);
                return void(out += nlohmann::json{{"output", outputName(o)}, {"enabled", outputEnabled(o)}, {"min_level", levelName(outputLevel(o))}, {"categories", cats}}.dump(1) + "\n");
            }
            out += std::format("{} output: {}, minimum level {}\n", outputName(o), outputEnabled(o) ? "enabled" : "disabled", levelName(outputLevel(o)));
            for (const auto& [name, min] : categories())
                out += std::format("  {}: {}\n", name, outputCategory(o, name) ? "enabled" : "disabled");
        } else if (sub == "reset_filters") {
            if (!output(2, o)) return;
            resetOutput(o);
            out += std::format("filters reset to defaults for the {} output (a game's own settings come back on restart)\n", outputName(o));
        } else if (sub == "category") {
            if (a.size() < 3) return void(out += "usage: log category <name> <level>\n");
            if (!level(3, l)) return;
            setCategoryLevel(a[2], l);
            out += std::format("category {}: {} and up\n", a[2], levelName(l));
        } else if (sub == "categories") {
            if (asJson) {
                nlohmann::json cats = nlohmann::json::object();
                for (const auto& [name, min] : categories()) cats[name] = levelName(min);
                return void(out += cats.dump(1) + "\n");
            }
            for (const auto& [name, min] : categories()) out += std::format("{:16} {} and up\n", name, levelName(min));
        } else if (sub == "set_file_path") {
            if (a.size() < 3) return void(out += "usage: log set_file_path <path>\n");
            setFilePath(a[2]);
            out += std::format("log file: {}\n", resolved(filePath()).generic_string());
        } else if (sub == "clear_file") {
            clearFile();
            out += "log file cleared\n";
        } else if (sub == "set_hud_lines") {
            const int n = a.size() > 2 ? std::max(1, std::atoi(a[2].c_str())) : 5;
            cvars().set("log_hud_lines", std::to_string(n));
            out += std::format("HUD lines: {}\n", n);
        } else if (sub == "clear_hud") {
            clearHud();
            out += "HUD cleared\n";
        } else if (sub == "write") {
            if (!level(2, l) || a.size() < 4) return void(out += "usage: log write <level> <category> <text>\n");
            std::string text;
            for (std::size_t i = 4; i < a.size(); ++i) text += (i > 4 ? " " : "") + a[i];
            write(l, a[3], text);
        } else out += std::format("unknown: log {} (type `help` for its usage)\n", sub);
    });
}

} // namespace dangine::log
