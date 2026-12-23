#include "devtools/mcp_protocol.h"
#include "devtools/tools.h"

#include <doctest/doctest.h>

using namespace dangine::mcp;

namespace {
Protocol makeProtocol() {
    std::vector<ToolDef> tools = {{"echo", "echo back", json{{"type", "object"}}}};
    return Protocol(tools,
                    [](const std::string& name, const json& args) {
                        if (args.value("fail", false)) throw std::runtime_error("boom");
                        return Protocol::textResult(name + ":" + args.value("text", ""));
                    },
                    "test", "1.0");
}
json request(int id, const std::string& method, json params = json::object()) {
    return json{{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}};
}
} // namespace

TEST_CASE("mcp initialize echoes protocol version and advertises tools") {
    auto p = makeProtocol();
    auto r = p.handle(request(1, "initialize", {{"protocolVersion", "2025-03-26"}}));
    REQUIRE(r);
    CHECK((*r)["id"] == 1);
    CHECK((*r)["result"]["protocolVersion"] == "2025-03-26");
    CHECK((*r)["result"]["capabilities"].contains("tools"));
    CHECK((*r)["result"]["serverInfo"]["name"] == "test");
}

TEST_CASE("mcp notifications get no response") {
    auto p = makeProtocol();
    CHECK_FALSE(p.handle(json{{"jsonrpc", "2.0"}, {"method", "notifications/initialized"}}));
}

TEST_CASE("mcp tools/list and tools/call") {
    auto p = makeProtocol();
    auto list = p.handle(request(2, "tools/list"));
    REQUIRE(list);
    CHECK((*list)["result"]["tools"][0]["name"] == "echo");

    auto call = p.handle(request(3, "tools/call", {{"name", "echo"}, {"arguments", {{"text", "hi"}}}}));
    REQUIRE(call);
    CHECK((*call)["result"]["content"][0]["text"] == "echo:hi");
    CHECK((*call)["result"]["isError"] == false);

    auto failed = p.handle(request(4, "tools/call", {{"name", "echo"}, {"arguments", {{"fail", true}}}}));
    CHECK((*failed)["result"]["isError"] == true);

    auto unknown = p.handle(request(5, "tools/call", {{"name", "nope"}}));
    CHECK((*unknown)["error"]["code"] == kInvalidParams);
}

TEST_CASE("mcp errors for bad requests") {
    auto p = makeProtocol();
    CHECK((*p.handle(request(6, "bogus")))["error"]["code"] == kMethodNotFound);
    CHECK((*p.handle(json{{"id", 1}}))["error"]["code"] == kInvalidRequest);
}

TEST_CASE("engine tool definitions are well formed") {
    auto defs = dangine::engineToolDefinitions();
    CHECK(defs.size() >= 8);
    for (const auto& d : defs) {
        CHECK_FALSE(d.name.empty());
        CHECK(d.inputSchema["type"] == "object");
    }
}

TEST_CASE("base64 encoding") {
    const std::uint8_t data[] = {'M', 'a', 'n', 'y'};
    CHECK(dangine::base64Encode(data, 0) == "");
    CHECK(dangine::base64Encode(data, 1) == "TQ==");
    CHECK(dangine::base64Encode(data, 2) == "TWE=");
    CHECK(dangine::base64Encode(data, 3) == "TWFu");
    CHECK(dangine::base64Encode(data, 4) == "TWFueQ==");
}
