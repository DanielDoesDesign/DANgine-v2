#pragma once
// Developer hooks for games: expose live values and MCP tools without touching engine code.
//
// Watches: named live values, readable over MCP (`watch_get`) and by test scripts
// (`expect`, `until`, `record` steps), e.g. player position or velocity.
//
// Tools: game-specific MCP tools (e.g. "player_goto"). Arguments arrive as JSON text;
// handlers run on the main thread between frames. Register them in App::onInit.
#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include <nlohmann/json_fwd.hpp>

namespace dangine {

// Publishes a live value under `name`; the getter runs on the main thread when read.
void watch(std::string_view name, std::function<double()> getter, std::string_view description = {});
// Removes a watch (call before whatever the getter reads goes away).
void unwatch(std::string_view name);
// A watch's value now; none when no watch has that name.
std::optional<double> readWatch(std::string_view name);

// What a tool handler returns: text for the MCP client, and whether it counts as an error.
struct ToolReply {
    std::string text;
    bool isError = false;
};

// A game-defined MCP tool: name, description for the client, JSON schema of its arguments, handler.
struct ToolSpec {
    std::string name;
    std::string description;
    std::string inputSchemaJson = R"({"type":"object","properties":{}})";
    bool changesState = true; // state-changing tools put the engine in "Claude in control" mode
    std::function<ToolReply(std::string_view argumentsJson)> handler;
};

// Registers a tool (once, in App::onInit).
void addTool(ToolSpec spec);

// A section of `status` (the MCP tool and the console command): one call that says where things
// stand. `fn` returns a JSON object, read when asked (main thread). The engine adds engine, scene and
// log; a game adds its own (Squadfare: match). Registered inside a scene state's enter, it goes with
// the state (RegistrationScope).
void addStatus(std::string_view section, std::function<nlohmann::json()> fn);
void removeStatus(std::string_view section);

} // namespace dangine
