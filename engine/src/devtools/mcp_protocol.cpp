#include "devtools/mcp_protocol.h"

#include <algorithm>

namespace dangine::mcp {

namespace {
constexpr const char* kDefaultProtocolVersion = "2025-06-18";
}

Protocol::Protocol(std::vector<ToolDef> tools, ToolInvoker invoker, std::string serverName,
                   std::string serverVersion)
    : tools_(std::move(tools)), invoker_(std::move(invoker)), name_(std::move(serverName)),
      version_(std::move(serverVersion)) {}

json Protocol::textResult(const std::string& text, bool isError) {
    return json{{"content", json::array({json{{"type", "text"}, {"text", text}}})}, {"isError", isError}};
}

json Protocol::makeError(const json& id, int code, const std::string& message) {
    return json{{"jsonrpc", "2.0"}, {"id", id}, {"error", {{"code", code}, {"message", message}}}};
}

std::optional<json> Protocol::handle(const json& message) const {
    if (!message.is_object() || message.value("jsonrpc", "") != "2.0") {
        return makeError(nullptr, kInvalidRequest, "expected a JSON-RPC 2.0 object");
    }
    if (!message.contains("method")) {
        return std::nullopt; // a response from the client; we never send requests
    }
    if (!message.contains("id")) {
        return std::nullopt; // notification, e.g. notifications/initialized
    }

    const json& id = message["id"];
    const std::string method = message.value("method", "");
    const json params = message.value("params", json::object());

    if (method == "initialize") {
        std::string version = params.value("protocolVersion", kDefaultProtocolVersion);
        json result = {
            {"protocolVersion", version},
            {"capabilities", {{"tools", json::object()}}},
            {"serverInfo", {{"name", name_}, {"version", version_}}},
            {"instructions", "Live DANgine engine. Query status/logs, run console commands, change cvars, "
                             "pause/step frames and capture the low-res frame."},
        };
        return json{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
    }
    if (method == "ping") {
        return json{{"jsonrpc", "2.0"}, {"id", id}, {"result", json::object()}};
    }
    if (method == "tools/list") {
        json list = json::array();
        for (const ToolDef& tool : tools_) {
            list.push_back({{"name", tool.name}, {"description", tool.description},
                            {"inputSchema", tool.inputSchema}});
        }
        return json{{"jsonrpc", "2.0"}, {"id", id}, {"result", {{"tools", list}}}};
    }
    if (method == "tools/call") {
        const std::string name = params.value("name", "");
        const bool known = std::any_of(tools_.begin(), tools_.end(),
                                       [&](const ToolDef& t) { return t.name == name; });
        if (!known) {
            return makeError(id, kInvalidParams, "unknown tool: " + name);
        }
        json args = params.value("arguments", json::object());
        json result;
        try {
            result = invoker_(name, args);
        } catch (const std::exception& e) {
            result = textResult(std::string("tool failed: ") + e.what(), true);
        }
        return json{{"jsonrpc", "2.0"}, {"id", id}, {"result", result}};
    }
    return makeError(id, kMethodNotFound, "method not found: " + method);
}

} // namespace dangine::mcp
