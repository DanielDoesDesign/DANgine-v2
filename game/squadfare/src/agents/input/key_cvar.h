#pragma once
// A key a cvar names (as the bind_ cvars: SDL key names, "Mouse 1/2/3"), parsed again only when the
// cvar's text changes.
#include <dangine/cvar.h>
#include <dangine/input.h>

#include <optional>
#include <string>

namespace squadfare {

struct KeyCvar {
    const char* name;
    std::string text{};
    std::optional<dangine::Key> key{};
    std::optional<dangine::Key> get() {
        const dangine::CVar* v = dangine::cvars().find(name);
        if (!v) return std::nullopt;
        if (v->value != text) {
            text = v->value;
            key = dangine::keyFromName(text);
        }
        return key;
    }
};

} // namespace squadfare
