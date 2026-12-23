#include "devtools/control.h"

#include <array>
#include <string_view>

namespace dangine::control {

Change acquire(ControlState& c, double now, const std::string& reason) {
    c.lastActivity = now;
    c.lastObserved = now;
    if (c.controlled) {
        return Change::None;
    }
    c.controlled = true;
    c.reason = reason;
    c.acquiredAt = now;
    return Change::Acquired;
}

void observe(ControlState& c, double now) {
    c.lastObserved = now;
    if (c.controlled) {
        c.lastActivity = now; // still actively engaged
    }
}

Change release(ControlState& c, double now, const std::string& reason) {
    if (!c.controlled) {
        return Change::None;
    }
    c.controlled = false;
    c.releasedAt = now;
    c.releaseReason = reason;
    return Change::Released;
}

Change update(ControlState& c, double now, double timeoutSeconds) {
    if (c.controlled && timeoutSeconds > 0.0 && now - c.lastActivity > timeoutSeconds) {
        return release(c, now, "timed out (no MCP activity)");
    }
    return Change::None;
}

bool isMutatingTool(const std::string& toolName) {
    static constexpr std::array<std::string_view, 7> kMutating = {
        "console_exec", "cvar_set",     "engine_pause", "engine_step",
        "control_acquire", "input_inject", "run_script"};
    for (std::string_view name : kMutating) {
        if (toolName == name) {
            return true;
        }
    }
    return false;
}

} // namespace dangine::control
