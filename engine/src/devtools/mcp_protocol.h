#pragma once
// Model Context Protocol (JSON-RPC 2.0) message handling, independent of transport.
// Pure logic so it can be unit tested without sockets or a window.
#include <nlohmann/json.hpp>

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace dangine::mcp {

using json = nlohmann::json;

struct ToolDef {
    std::string name;
    std::string description;
    json inputSchema;
};

// Runs a tool and returns an MCP CallToolResult ({"content": [...], "isError": bool}).
using ToolInvoker = std::function<json(const std::string& name, const json& arguments)>;

class Protocol {
public:
    Protocol(std::vector<ToolDef> tools, ToolInvoker invoker, std::string serverName, std::string serverVersion);

    // Returns the response to send, or nullopt for notifications / client responses.
    std::optional<json> handle(const json& message) const;

    static json textResult(const std::string& text, bool isError = false);

private:
    static json makeError(const json& id, int code, const std::string& message);

    std::vector<ToolDef> tools_;
    ToolInvoker invoker_;
    std::string name_;
    std::string version_;
};

// JSON-RPC error codes
constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;

} // namespace dangine::mcp
