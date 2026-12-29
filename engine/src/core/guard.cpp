#include <dangine/guard.h>

#include <dangine/log.h>

#include <cstdlib>
#include <string_view>

namespace dangine::guard {

namespace {

constexpr log::Channel kGuardLog{"guard"};

std::atomic<std::uint64_t> g_trips{0};
#ifdef NDEBUG
std::atomic<bool> g_assertStops{false};
#else
std::atomic<bool> g_assertStops{true};
#endif

// "render/stages.cpp" from a full path: the file and its folder are enough to find the site.
std::string_view shortPath(std::string_view file) {
    const std::size_t last = file.find_last_of("/\\");
    if (last == std::string_view::npos || last == 0) return file;
    const std::size_t prev = file.find_last_of("/\\", last - 1);
    return prev == std::string_view::npos ? file : file.substr(prev + 1);
}

} // namespace

void trip(Kind kind, bool first, const char* file, int line, const std::string& message) {
    g_trips.fetch_add(1, std::memory_order_relaxed);
    const bool stop = kind == Kind::Assert && assertStops();
    if (!first && !stop) return; // logged already: once per call site
    const std::string_view where = shortPath(file ? file : "?");
    if (kind == Kind::Warn) kGuardLog.warn("{}:{}: {}", where, line, message);
    else kGuardLog.error("{}:{}: {}", where, line, message);
    if (stop) std::abort(); // the log flushes every line; abort prints and stops (reportRuntimeAssertsToStderr)
}

std::uint64_t trips() { return g_trips.load(std::memory_order_relaxed); }

void setAssertStops(bool on) { g_assertStops.store(on); }
bool assertStops() { return g_assertStops.load(); }

} // namespace dangine::guard
