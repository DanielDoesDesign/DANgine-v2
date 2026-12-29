#include <dangine/profiler.h>

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <format>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>

namespace dangine::prof {

namespace {

std::int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct State {
    const CVar* on = nullptr;
    std::thread::id mainThread;
    std::array<Frame, kFrames> ring;
    int head = 0, size = 0; // the next slot, and how many are kept
    Frame current;
    bool open = false; // between beginFrame and endFrame
    std::atomic<std::int64_t> frameStart{0};
    std::vector<int> stack; // the main thread's open zones
    std::mutex workerMutex;
    std::vector<Zone> workerZones; // closed this frame on workers
    std::atomic<int> workerCount{0};
};

State& state() {
    static State s;
    return s;
}

thread_local int t_workerDepth = 0;
thread_local std::uint8_t t_workerId = 0;

float msBetween(std::int64_t a, std::int64_t b) { return static_cast<float>(b - a) / 1e6f; }

// A game's code: any file not under engine/ (as cvars tell theirs apart).
bool gameSource(const char* file) {
    for (const char* p = file; *p; ++p)
        if ((*p == '/' || *p == '\\') && std::strncmp(p + 1, "engine", 6) == 0 && (p[7] == '/' || p[7] == '\\')) return false;
    return true;
}

} // namespace

bool on() {
    const CVar* v = state().on;
    return v && v->asBool();
}

void beginFrame(std::uint64_t index) {
    State& s = state();
    s.open = on();
    if (!s.open) return;
    s.current.index = index;
    s.current.ms = 0.0f;
    s.current.zones.clear();
    s.stack.clear();
    s.frameStart = nowNs();
}

void endFrame() {
    State& s = state();
    if (!s.open) return;
    s.open = false;
    s.current.ms = msBetween(s.frameStart, nowNs());
    {
        std::lock_guard lock(s.workerMutex);
        for (Zone& z : s.workerZones) s.current.zones.push_back(z);
        s.workerZones.clear();
    }
    std::swap(s.ring[static_cast<std::size_t>(s.head)], s.current);
    s.head = (s.head + 1) % kFrames;
    s.size = std::min(s.size + 1, kFrames);
}

int count() { return state().size; }

const Frame& frame(int i) {
    const State& s = state();
    return s.ring[static_cast<std::size_t>((s.head - s.size + i + kFrames) % kFrames)];
}

void reset() {
    State& s = state();
    s.size = 0;
}

int worstFrame(int frames) {
    const int n = count(), first = std::max(0, n - frames);
    int worst = -1;
    for (int i = first; i < n; ++i)
        if (worst < 0 || frame(i).ms > frame(worst).ms) worst = i;
    return worst;
}

std::vector<Stat> stats(int frames) {
    const int n = count(), first = std::max(0, n - frames), used = n - first;
    std::vector<Stat> out;
    if (used <= 0) return out;
    std::unordered_map<std::string, std::size_t> at;
    std::vector<std::string> paths;
    for (int i = first; i < n; ++i) {
        const Frame& f = frame(i);
        paths.assign(f.zones.size(), {});
        std::vector<float> thisFrame(out.size(), 0.0f);
        std::vector<float> calls(out.size(), 0.0f);
        for (std::size_t k = 0; k < f.zones.size(); ++k) {
            const Zone& z = f.zones[k];
            paths[k] = z.parent >= 0 ? paths[static_cast<std::size_t>(z.parent)] + "/" + z.name
                                     : (z.thread ? std::format("worker {}/{}", z.thread, z.name) : std::string(z.name));
            auto [it, fresh] = at.try_emplace(paths[k], out.size());
            if (fresh) {
                out.push_back({paths[k], z.name, z.depth, z.thread, z.game, z.wait});
                thisFrame.push_back(0.0f);
                calls.push_back(0.0f);
            }
            thisFrame[it->second] += z.ms;
            calls[it->second] += 1.0f;
        }
        for (std::size_t j = 0; j < out.size(); ++j) {
            out[j].avgMs += thisFrame[j];
            out[j].maxMs = std::max(out[j].maxMs, thisFrame[j]);
            out[j].calls += calls[j];
            if (i == n - 1) out[j].lastMs = thisFrame[j];
        }
    }
    for (Stat& st : out) st.avgMs /= static_cast<float>(used), st.calls /= static_cast<float>(used);
    // Tree order: a child right after its parent (workers last).
    std::stable_sort(out.begin(), out.end(), [](const Stat& a, const Stat& b) {
        if ((a.thread != 0) != (b.thread != 0)) return a.thread == 0;
        return false;
    });
    std::vector<Stat> ordered;
    ordered.reserve(out.size());
    const auto addChildren = [&](auto&& self, const std::string& parent, int depth) -> void {
        for (const Stat& st : out) {
            if (st.depth != depth) continue;
            const std::size_t cut = st.path.rfind('/');
            const std::string up = depth == 0 ? std::string() : st.path.substr(0, cut);
            if (depth > 0 && up != parent) continue;
            ordered.push_back(st);
            self(self, st.path, depth + 1);
        }
    };
    addChildren(addChildren, "", 0);
    return ordered;
}

std::vector<Total> totals(int frames) {
    std::vector<Total> out;
    std::unordered_map<std::string, int> paths; // name -> the paths it runs under
    for (const Stat& st : stats(frames)) ++paths[st.name];
    std::unordered_map<std::string, std::size_t> at;
    for (const auto& [name, n] : paths)
        if (n >= 2) at.emplace(name, out.size()), out.push_back({name, false, 0.0f, 0.0f, 0.0f, n});
    const int n = count(), first = std::max(0, n - frames), used = n - first;
    if (out.empty() || used <= 0) return {};
    std::vector<float> ms(out.size()), calls(out.size());
    for (int i = first; i < n; ++i) {
        const Frame& f = frame(i);
        std::fill(ms.begin(), ms.end(), 0.0f);
        std::fill(calls.begin(), calls.end(), 0.0f);
        for (const Zone& z : f.zones) {
            const auto it = at.find(z.name);
            if (it == at.end()) continue;
            bool inside = false; // under a zone of the same name: already counted there
            for (int p = z.parent; p >= 0 && !inside; p = f.zones[static_cast<std::size_t>(p)].parent)
                inside = std::strcmp(f.zones[static_cast<std::size_t>(p)].name, z.name) == 0;
            if (inside) continue;
            ms[it->second] += z.ms, calls[it->second] += 1.0f;
            out[it->second].game = out[it->second].game || z.game;
        }
        for (std::size_t j = 0; j < out.size(); ++j) {
            out[j].avgMs += ms[j];
            out[j].maxMs = std::max(out[j].maxMs, ms[j]);
            out[j].calls += calls[j];
        }
    }
    for (Total& t : out) t.avgMs /= static_cast<float>(used), t.calls /= static_cast<float>(used);
    std::sort(out.begin(), out.end(), [](const Total& a, const Total& b) { return a.avgMs > b.avgMs; });
    return out;
}

Scope::Scope(const char* name, Kind kind, std::source_location where) {
    if (!on()) return;
    State& s = state();
    game_ = gameSource(where.file_name());
    wait_ = kind == Kind::Wait;
    if (std::this_thread::get_id() == s.mainThread) {
        if (!s.open) return;
        Zone z{name};
        z.game = game_;
        z.wait = wait_;
        z.parent = s.stack.empty() ? -1 : s.stack.back();
        z.depth = static_cast<std::uint8_t>(std::min<std::size_t>(s.stack.size(), 255));
        start_ = nowNs();
        z.startMs = msBetween(s.frameStart, start_);
        index_ = static_cast<int>(s.current.zones.size());
        s.current.zones.push_back(z);
        s.stack.push_back(index_);
        return;
    }
    if (t_workerDepth++ == 0) { // a worker's outermost zone (nested ones only count the depth)
        if (t_workerId == 0) t_workerId = static_cast<std::uint8_t>(std::min(++s.workerCount, 255));
        start_ = nowNs();
        index_ = -3; // marks a worker zone to close
        nameForWorker_ = name;
    } else {
        index_ = -4; // nested on a worker: only the depth
    }
}

void Scope::end() {
    if (index_ == -1) return;
    const int index = std::exchange(index_, -1);
    State& s = state();
    const std::int64_t end = nowNs();
    if (index == -4) return void(--t_workerDepth);
    if (index == -3) {
        --t_workerDepth;
        Zone z{nameForWorker_};
        z.game = game_;
        z.wait = wait_;
        z.thread = t_workerId;
        z.startMs = msBetween(s.frameStart, start_);
        z.ms = msBetween(start_, end);
        std::lock_guard lock(s.workerMutex);
        s.workerZones.push_back(z);
        return;
    }
    if (index < static_cast<int>(s.current.zones.size())) s.current.zones[static_cast<std::size_t>(index)].ms = msBetween(start_, end);
    if (!s.stack.empty()) s.stack.pop_back();
}

void registerProfiler() {
    State& s = state();
    s.mainThread = std::this_thread::get_id();
    s.on = cvars().add("prof_on", "0", "profiler: time the frame's zones (DANGINE_ZONE); the Profiler window (prof_window) turns it on");
    watch("prof_frame_ms", [] { return count() ? static_cast<double>(frame(count() - 1).ms) : 0.0; }, "profiler: the last kept frame's work (ms)");
    watch("prof_frame_max_ms", [] {
        const int w = worstFrame(kFrames);
        return w >= 0 ? static_cast<double>(frame(w).ms) : 0.0;
    }, "profiler: the longest kept frame (ms; the last 300)");
    watch("prof_frames", [] { return static_cast<double>(count()); }, "profiler: frames kept");
    console().addCommand("prof_reset", "prof_reset: forget the profiler's kept frames", [](const Console::Args&, std::string& out) {
        reset();
        out += "profiler: reset\n";
    });
    console().addCommand("prof_dump", "prof_dump [frames]: each zone's average and longest ms over the last frames (300)",
                         [](const Console::Args& a, std::string& out) {
                             const int frames = a.size() > 1 ? std::max(1, std::atoi(a[1].c_str())) : kFrames;
                             if (!on() && count() == 0) return void(out += "profiler off (prof_on 1, or open the Profiler window)\n");
                             out += std::format("{:<48} {:>8} {:>8} {:>6}\n", "zone", "avg ms", "max ms", "calls");
                             for (const Stat& st : stats(frames))
                                 out += std::format("{:<48} {:>8.3f} {:>8.3f} {:>6.1f}\n", std::string(static_cast<std::size_t>(st.depth) * 2, ' ') + st.path.substr(st.path.rfind('/') + 1),
                                                    st.avgMs, st.maxMs, st.calls);
                             const std::vector<Total> sums = totals(frames);
                             if (!sums.empty()) out += "summed by name (not more zones: all the rows above of that name, added up)\n";
                             for (const Total& t : sums)
                                 out += std::format("{:<48} {:>8.3f} {:>8.3f} {:>6.1f}\n", std::format("  all {} (in {} places)", t.name, t.paths), t.avgMs, t.maxMs, t.calls);
                         });
    addTool(ToolSpec{
        "profile",
        "The profiler: each zone's average and longest ms over the last frames, the frame times, the worst "
        "frame's zones, and totals: a zone name that runs under several paths (\"raycast\"), summed. {\"on\": true} starts it (prof_on), {\"reset\": true} forgets the kept frames first, "
        "\"frames\" how many to read (300 at most). Performance runs: a visible window, on request.",
        R"json({"type":"object","properties":{"on":{"type":"boolean"},"reset":{"type":"boolean"},"frames":{"type":"integer"}}})json",
        false,
        [](std::string_view text) {
            const nlohmann::json a = nlohmann::json::parse(text.empty() ? "{}" : text, nullptr, false);
            if (a.is_object() && a.contains("on")) cvars().set("prof_on", a["on"].get<bool>() ? "1" : "0");
            if (a.is_object() && a.value("reset", false)) reset();
            const int frames = std::clamp(a.is_object() ? a.value("frames", kFrames) : kFrames, 1, kFrames);
            const int n = count(), first = std::max(0, n - frames);
            std::vector<float> ms;
            for (int i = first; i < n; ++i) ms.push_back(frame(i).ms);
            nlohmann::json out = {{"on", on()}, {"frames", ms.size()}};
            const auto r = [](float v) { return std::round(v * 1000.0f) / 1000.0f; };
            if (!ms.empty()) {
                std::vector<float> sorted = ms;
                std::sort(sorted.begin(), sorted.end());
                float sum = 0.0f;
                for (float v : ms) sum += v;
                out["frame_ms"] = {{"avg", r(sum / static_cast<float>(ms.size()))},
                                   {"p95", r(sorted[static_cast<std::size_t>(std::min<double>(sorted.size() - 1, std::floor(sorted.size() * 0.95)))])},
                                   {"max", r(sorted.back())}};
            }
            nlohmann::json zones = nlohmann::json::array();
            for (const Stat& st : stats(frames)) zones.push_back({{"zone", st.path}, {"side", st.game ? "game" : "engine"}, {"wait", st.wait}, {"avg_ms", r(st.avgMs)}, {"max_ms", r(st.maxMs)}, {"calls", r(st.calls)}});
            out["zones"] = zones;
            nlohmann::json sums = nlohmann::json::array();
            for (const Total& t : totals(frames)) sums.push_back({{"zone", t.name}, {"side", t.game ? "game" : "engine"}, {"paths", t.paths}, {"avg_ms", r(t.avgMs)}, {"max_ms", r(t.maxMs)}, {"calls", r(t.calls)}});
            out["totals"] = sums;
            if (const int w = worstFrame(frames); w >= 0) {
                const Frame& f = frame(w);
                nlohmann::json wz = nlohmann::json::array();
                for (const Zone& z : f.zones)
                    if (z.ms >= 0.1f) wz.push_back({{"zone", z.name}, {"side", z.game ? "game" : "engine"}, {"wait", z.wait}, {"depth", z.depth}, {"thread", z.thread}, {"ms", r(z.ms)}});
                out["worst"] = {{"frame", f.index}, {"ms", r(f.ms)}, {"zones", wz}};
            }
            return ToolReply{out.dump()};
        }});
}

} // namespace dangine::prof
