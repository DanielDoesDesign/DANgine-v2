#pragma once
// Guardrails in the code (docs/design/RENDER_PIPELINE.md, "Guardrails"): a rule that is broken says so in
// the log (the console window, stdout, the log file, MCP's engine_log) while you work, instead of waiting
// for a test to catch it.
//
//   DANGINE_GUARD(cond, "fmt", args...)   when cond is false: a warning in the "guard" category, once per
//                                         call site, naming the file and line; the program keeps going.
//   DANGINE_ASSERT(cond, "fmt", args...)  the same line as an error; debug builds then stop (abort),
//                                         release builds keep going (a player's game never stops for it).
//
// A guard starts as DANGINE_GUARD; once the code it guards is finished it may become a DANGINE_ASSERT.
// Say in the message what to do instead. Never silence a guard to quiet the log: fix the cause, or ask.
// A guard that passes costs one branch; the message is formatted only the first time a site trips.
#include <atomic>
#include <cstdint>
#include <format>
#include <string>

namespace dangine::guard {

enum class Kind { Warn, Assert };

// Called by the macros when a guard trips: counts it, logs `message` the first time the site trips
// (`first`), and for an Assert stops the program when assertStops().
void trip(Kind kind, bool first, const char* file, int line, const std::string& message);

// Guards tripped since start: every time, not once per site.
std::uint64_t trips();

// Whether DANGINE_ASSERT stops the program: on in debug builds (NDEBUG not defined), off in release.
// Tests that trip an assert on purpose turn it off.
void setAssertStops(bool on);
bool assertStops();

} // namespace dangine::guard

#define DANGINE_GUARD_TRIP(kind, cond, ...)                                                                  \
    do {                                                                                                     \
        if (!(cond)) [[unlikely]] {                                                                          \
            static std::atomic_flag dangineGuardSeen_;                                                       \
            const bool dangineGuardFirst_ = !dangineGuardSeen_.test_and_set();                               \
            ::dangine::guard::trip(kind, dangineGuardFirst_, __FILE__, __LINE__,                             \
                                   dangineGuardFirst_ ? std::format(__VA_ARGS__) : std::string());           \
        }                                                                                                    \
    } while (0)

#define DANGINE_GUARD(cond, ...) DANGINE_GUARD_TRIP(::dangine::guard::Kind::Warn, cond, __VA_ARGS__)
#define DANGINE_ASSERT(cond, ...) DANGINE_GUARD_TRIP(::dangine::guard::Kind::Assert, cond, __VA_ARGS__)
