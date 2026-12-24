#include "devtools/perf_watch.h"

#include <algorithm>
#include <chrono>
#include <format>

namespace dangine {

bool PerfWatch::frame(double now, float frameMs, bool counts, const Settings& s,
                      const std::function<void(const Window&)>& report) {
    if (!counts || now < s.grace) {
        open_ = false;
        return false;
    }
    if (!open_) {
        w_ = {now - frameMs / 1000.0, now, 0, 0.0f, 0.0f, 0.0f};
        open_ = true;
    }
    ++w_.frames;
    w_.end = now;
    w_.avgMs += frameMs; // a sum until the window closes
    w_.maxMs = std::max(w_.maxMs, frameMs);
    if (w_.end - w_.start < s.window) return false;

    open_ = false;
    const double span = w_.end - w_.start;
    w_.fps = static_cast<float>(w_.frames / span);
    w_.avgMs /= static_cast<float>(w_.frames);
    if (w_.fps >= s.minFps) {
        armed_ = true;
        return false;
    }
    if (!armed_ || now - lastReport_ < s.interval) return false;
    armed_ = false;
    lastReport_ = now;
    ++reports_;
    report(w_);
    return true;
}

std::string localTimestamp() {
    const auto now = std::chrono::zoned_time{std::chrono::current_zone(), std::chrono::system_clock::now()};
    return std::format("{:%Y-%m-%d %H:%M:%S}", std::chrono::floor<std::chrono::seconds>(now.get_local_time()));
}

} // namespace dangine
