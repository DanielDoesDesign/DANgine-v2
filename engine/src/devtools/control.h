#pragma once
// Control hand-over between the human and an MCP client. Pure logic (unit tested);
// the engine reacts to the returned transitions (log, window title, indicator).
#include "core/engine_state.h"

#include <string>

namespace dangine::control {

enum class Change { None, Acquired, Released };

// A state-changing MCP call: takes control (if not held) and refreshes activity.
Change acquire(ControlState& c, double now, const std::string& reason);
// A read-only MCP call: shows the "observing" blip, keeps existing control alive.
void observe(ControlState& c, double now);
Change release(ControlState& c, double now, const std::string& reason);
// Releases control after `timeoutSeconds` without mutating activity (<= 0 disables).
Change update(ControlState& c, double now, double timeoutSeconds);

// True for MCP tools that change engine state (and therefore take control).
bool isMutatingTool(const std::string& toolName);

} // namespace dangine::control
