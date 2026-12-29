#pragma once
// The engine's console built-ins (help, commands, alias, exec, set, quit, pause, step...), its status
// section (status / the MCP tool status), r_layers, and the loop's watches (eng_*, r_* last frame).
namespace dangine {

struct EngineState;

void registerEngineCommands(EngineState& e);
void registerEngineWatches(EngineState& e);

} // namespace dangine
