#pragma once
// The engine's MCP tools: definitions and main-thread execution.
#include "core/engine_state.h"
#include "devtools/mcp_protocol.h"

#include <cstdint>
#include <string>
#include <vector>

namespace dangine {

std::vector<mcp::ToolDef> engineToolDefinitions();
// Updates the control state for a call (state-changing tools take control), then runs it.
mcp::json executeEngineTool(EngineState& engine, const std::string& name, const mcp::json& args);
void applyToolControl(EngineState& engine, const std::string& name, const mcp::json& args);
mcp::json runEngineTool(EngineState& engine, const std::string& name, const mcp::json& args); // no control change

// Logs a control hand-over and updates the window title. Call after any control:: change.
void notifyControlChange(EngineState& engine, int change /* control::Change */);

struct CapturedImage;
// An image as a capture_frame result (PNG inline, optionally saved): args scale, save.
mcp::json captureResult(EngineState& engine, const CapturedImage& image, const mcp::json& args, bool window);

// Exposed for tests.
std::string base64Encode(const std::uint8_t* data, std::size_t size);

} // namespace dangine
