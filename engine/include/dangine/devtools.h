#pragma once
// Developer hooks for games: expose live values and MCP tools without touching engine code.
//
// Watches: named live values, readable over MCP (`watch_get`) and by test scripts
// (`expect`, `until`, `record` steps), e.g. player position or velocity.
//
// Tools: game-specific MCP tools (e.g. "player_goto"). Arguments arrive as JSON text;
// handlers run on the main thread between frames. Register them in App::onInit.
#include <functional>
#include <string>
#include <string_view>

namespace dangine {

void watch(std::string_view name, std::function<double()> getter, std::string_view description = {});
void unwatch(std::string_view name);

struct ToolReply {
    std::string text;
    bool isError = false;
};

struct ToolSpec {
    std::string name;
    std::string description;
    std::string inputSchemaJson = R"({"type":"object","properties":{}})";
    bool changesState = true; // state-changing tools put the engine in "Claude in control" mode
    std::function<ToolReply(std::string_view argumentsJson)> handler;
};

void addTool(ToolSpec spec);

} // namespace dangine
