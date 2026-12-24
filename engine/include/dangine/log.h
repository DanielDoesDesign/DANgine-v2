#pragma once
// Thread-safe engine log with an in-memory ring buffer (readable over MCP).
#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace dangine::log {

// Severity of a log line.
enum class Level { Debug, Info, Warn, Error };

// Appends a line to the ring buffer and the console (stdout; stderr from Warn up). Prefer the typed helpers below.
void write(Level level, std::string_view message);

// Most recent `count` lines, oldest first. Lines not containing `filter` are skipped.
std::vector<std::string> tail(std::size_t count, std::string_view filter = {});

// std::format style helpers, e.g. log::info("loaded {} meshes", n).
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

} // namespace dangine::log
