#pragma once
// The profiler: where a frame's time goes. A zone times a block of code (DANGINE_ZONE("name") at the
// top of it); zones nest, so a frame reads as a tree. Worker threads' zones (jobs) are kept too, with
// their thread, at the top of their own tree. The last kFrames frames are kept.
//
// Off by default (cvar prof_on): a zone then costs one check. The Profiler window (the editor's,
// prof_window) turns it on. For tests and MCP: the `profile` tool, the console's prof_dump and
// prof_reset, watches prof_frame_ms and prof_frame_max_ms. Performance runs are made in a visible
// window, on request (docs/engine/profiler.md).
#include <cstdint>
#include <source_location>
#include <string>
#include <vector>

namespace dangine::prof {

inline constexpr int kFrames = 300; // about 5 s at 60 fps

struct Zone {
    const char* name;     // a string literal (kept by pointer)
    int parent = -1;      // index in Frame::zones; -1 at the top
    std::uint8_t depth = 0;
    std::uint8_t thread = 0; // 0 the main thread, 1.. a worker
    bool game = false;       // timed in a game's code (not under engine/): drawn in the game colour
    bool wait = false;       // waiting, not working (the swap's vsync wait): drawn grey
    float startMs = 0.0f, ms = 0.0f; // from the frame's start
};

struct Frame {
    std::uint64_t index = 0;
    float ms = 0.0f; // the frame's work, beginFrame to endFrame
    std::vector<Zone> zones; // in the order they began (a parent before its children)
};

// A zone's figures over some frames: per frame, its time summed (a zone may run several times a frame).
struct Stat {
    std::string path; // "update/tick/agents"
    const char* name;
    int depth = 0;
    std::uint8_t thread = 0;
    bool game = false;
    bool wait = false; // a wait zone (Zone::wait)
    float avgMs = 0.0f, maxMs = 0.0f, lastMs = 0.0f;
    float calls = 0.0f; // per frame, on average
};

// One zone name's figures summed over every place it runs (a "raycast" under the hover pick, the hint
// line and the tile pick, together): per frame, its time and calls. A zone inside one of the same
// name is part of it, not counted again.
struct Total {
    std::string name;
    bool game = false;
    float avgMs = 0.0f, maxMs = 0.0f;
    float calls = 0.0f; // per frame, on average
    int paths = 0;      // the places (zone paths) it runs under
};

bool on();
// The engine loop's frame: begin at its top, end at its bottom (only while on()).
void beginFrame(std::uint64_t index);
void endFrame();

// Kept frames, oldest first (count() of them).
int count();
const Frame& frame(int i);
// Each zone's figures over the last `frames` frames, in tree order.
std::vector<Stat> stats(int frames);
// The names that run under two or more paths, summed (Total), slowest first.
std::vector<Total> totals(int frames);
// The frame with the longest time among the last `frames`, or -1.
int worstFrame(int frames);
void reset(); // forget the kept frames

// Work (the default) or a wait: time spent blocked (the swap waiting for the display), not processing.
enum class Kind { Work, Wait };

class Scope {
public:
    // `where` says whose code it is (a file under engine/ is the engine's, any other a game's).
    explicit Scope(const char* name, std::source_location where = std::source_location::current()) : Scope(name, Kind::Work, where) {}
    Scope(const char* name, Kind kind, std::source_location where = std::source_location::current());
    ~Scope() { end(); }
    void end(); // closes it before the block ends (once)
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    int index_ = -1;        // the main thread's zone; -1 not timed, -3 a worker's outermost zone, -4 nested on a worker
    std::int64_t start_ = 0;
    const char* nameForWorker_ = nullptr;
    bool game_ = false;
    bool wait_ = false;
};

// The prof_* cvar, watches, commands and the `profile` MCP tool. Once, at start.
void registerProfiler();

} // namespace dangine::prof

#define DANGINE_ZONE_CAT2(a, b) a##b
#define DANGINE_ZONE_CAT(a, b) DANGINE_ZONE_CAT2(a, b)
// Times the rest of the enclosing block as a zone named `name` (a string literal).
#define DANGINE_ZONE(name) ::dangine::prof::Scope DANGINE_ZONE_CAT(dangineZone_, __LINE__)(name)
// The same for time spent waiting (blocked, not processing): shown grey, under its parent.
#define DANGINE_WAIT_ZONE(name) ::dangine::prof::Scope DANGINE_ZONE_CAT(dangineZone_, __LINE__)(name, ::dangine::prof::Kind::Wait)
