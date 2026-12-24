#pragma once
// Console variables: named, string-backed settings that can be changed at runtime
// (console, command line "+name value", MCP).
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// Behaviour flags for a cvar.
enum CVarFlags : std::uint32_t {
    CVAR_NONE = 0,
    CVAR_LATCHED = 1 << 0,  // read at startup only; changes take effect on restart
    CVAR_READONLY = 1 << 1, // engine-reported value, cannot be set by the user
};

// One variable. Values are strings; the as*() helpers parse them. modificationCount lets code
// poll for changes (see how engine.cpp applies r_vsync).
struct CVar {
    std::string name;
    std::string value;
    std::string defaultValue;
    std::string description;
    std::uint32_t flags = CVAR_NONE;
    std::uint64_t modificationCount = 0;

    int asInt() const;
    float asFloat() const;
    bool asBool() const;
};

// All cvars by name. Games register their own with add() (prefix them, e.g. sb_, ed_).
class CVarRegistry {
public:
    // Registers a variable (or returns the existing one). The pointer stays valid.
    CVar* add(std::string_view name, std::string_view defaultValue, std::string_view description,
              std::uint32_t flags = CVAR_NONE);
    CVar* find(std::string_view name);
    const CVar* find(std::string_view name) const;

    // Ok, no such cvar, or refused as read-only.
    enum class SetResult { Ok, Unknown, ReadOnly };
    // `force` bypasses CVAR_READONLY (used by the engine itself).
    SetResult set(std::string_view name, std::string_view value, bool force = false);

    std::vector<const CVar*> list() const; // sorted by name

private:
    std::map<std::string, std::unique_ptr<CVar>, std::less<>> vars_;
};

// The global registry.
CVarRegistry& cvars(); // global registry

} // namespace dangine
