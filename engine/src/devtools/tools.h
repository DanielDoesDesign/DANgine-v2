#pragma once
// The engine's MCP tools: definitions and main-thread execution.
#include "core/engine_state.h"
#include "devtools/mcp_protocol.h"

#include <cstdint>
#include <string>
#include <vector>

namespace dangine {

std::vector<mcp::ToolDef> engineToolDefinitions();
mcp::json executeEngineTool(EngineState& engine, const std::string& name, const mcp::json& args);

// Logs a control hand-over and updates the window title. Call after any control:: change.
void notifyControlChange(EngineState& engine, int change /* control::Change */);

// Exposed for tests.
std::string base64Encode(const std::uint8_t* data, std::size_t size);

} // namespace dangine
