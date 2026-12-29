#pragma once
// The MCP server as the loop sees it (docs/DEVTOOLS.md): tool calls run between frames; some replies wait.
// - capture_frame with window: true is answered after the next present (the whole window, read back);
// - console_exec with frames / until / then runs its command now and answers once enough frames were
//   drawn, or a watch holds (then runs `then` and appends its output);
// - run_script starts the script runner, which answers when the script ends.
#include "devtools/mcp_server.h"

#include <string>
#include <utility>
#include <vector>

namespace dangine {

struct EngineState;
class ScriptRunner;

class McpBridge {
public:
    McpBridge(EngineState& e, ScriptRunner& scripts) : e_(e), scripts_(scripts) {}

    void start(int port); // sets EngineState's mcpRunning and mcpPort
    void stop();
    void pump();          // the tool calls waiting, between frames
    void afterPresent();  // the window captures asked for (after endFrame)
    void afterFrame();    // console_exec replies whose frames or watch came

private:
    struct PendingExec {
        std::string out, then;
        mcp::json until;
        int frames = 0, maxFrames = 600, waited = 0;
        mcp::Server::Reply reply;
    };

    void invoke(const std::string& name, const mcp::json& args, mcp::Server::Reply reply);
    void execLater(const mcp::json& args, mcp::Server::Reply reply);
    bool answer(PendingExec& p); // true once answered

    EngineState& e_;
    ScriptRunner& scripts_;
    mcp::Server server_;
    std::vector<std::pair<mcp::json, mcp::Server::Reply>> windowCaptures_;
    std::vector<PendingExec> pendingExecs_;
};

} // namespace dangine
