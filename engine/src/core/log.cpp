#include <dangine/log.h>

#include <chrono>
#include <cstdio>
#include <deque>
#include <mutex>

namespace dangine::log {
namespace {

constexpr std::size_t kMaxLines = 4000;

struct State {
    std::mutex mutex;
    std::deque<std::string> lines;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};

State& state() {
    static State s;
    return s;
}

const char* levelName(Level level) {
    switch (level) {
    case Level::Debug: return "DEBUG";
    case Level::Info: return "INFO ";
    case Level::Warn: return "WARN ";
    case Level::Error: return "ERROR";
    }
    return "?";
}

} // namespace

void write(Level level, std::string_view message) {
    State& s = state();
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - s.start).count();
    std::string line = std::format("[{:9.3f}] {} {}", t, levelName(level), message);

    std::lock_guard lock(s.mutex);
    std::FILE* out = level >= Level::Warn ? stderr : stdout;
    std::fprintf(out, "%s\n", line.c_str());
    std::fflush(out); // a crash must not swallow the lines that lead up to it
    s.lines.push_back(std::move(line));
    if (s.lines.size() > kMaxLines) {
        s.lines.pop_front();
    }
}

std::vector<std::string> tail(std::size_t count, std::string_view filter) {
    State& s = state();
    std::lock_guard lock(s.mutex);
    std::vector<std::string> out;
    for (auto it = s.lines.rbegin(); it != s.lines.rend() && out.size() < count; ++it) {
        if (filter.empty() || it->find(filter) != std::string::npos) {
            out.push_back(*it);
        }
    }
    return {out.rbegin(), out.rend()};
}

} // namespace dangine::log
