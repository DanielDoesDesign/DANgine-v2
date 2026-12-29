// The MCP server as the loop sees it (mcp_bridge.h).
#include "core/mcp_bridge.h"

#include "core/engine_state.h"
#include "devtools/script.h"
#include "devtools/tools.h"

#include <dangine/console.h>
#include <dangine/log.h>

#include <algorithm>
#include <format>

namespace dangine {

void McpBridge::start(int port) {
    e_.mcpPort = port;
    e_.mcpRunning = server_.start(port, engineToolDefinitions());
}

void McpBridge::stop() { server_.stop(); }

void McpBridge::pump() {
    if (!e_.mcpRunning) return;
    server_.pump([this](const std::string& name, const mcp::json& args, mcp::Server::Reply reply) { invoke(name, args, std::move(reply)); });
}

void McpBridge::invoke(const std::string& name, const mcp::json& args, mcp::Server::Reply reply) {
    applyToolControl(e_, name, args);
    if (name == "capture_frame" && args.value("window", false)) { // answered after the next frame
        windowCaptures_.push_back({args, std::move(reply)});
        e_.renderer->requestWindowCapture();
        return;
    }
    if (name == "console_exec" && (args.contains("frames") || args.contains("until") || args.contains("then"))) {
        execLater(args, std::move(reply));
        return;
    }
    if (name == "run_script") {
        std::string error;
        const bool started = scripts_.start(e_, args, [reply](const mcp::json& result) {
            reply(mcp::Protocol::textResult(result.dump(2), !result.value("passed", false)));
        }, error);
        if (!started) reply(mcp::Protocol::textResult(error, true));
        return;
    }
    reply(runEngineTool(e_, name, args));
}

// console_exec with frames / until / then: the command runs now; the reply waits for drawn frames.
void McpBridge::execLater(const mcp::json& args, mcp::Server::Reply reply) {
    PendingExec p;
    const std::string command = args.value("command", "");
    log::info("] {}", command);
    p.out = console().exec(command);
    p.then = args.value("then", "");
    p.until = args.value("until", mcp::json());
    p.frames = std::clamp(args.value("frames", p.then.empty() || !p.until.is_null() ? 0 : 1), 0, 100000);
    p.maxFrames = std::clamp(args.value("max_frames", 600), 1, 100000);
    p.reply = std::move(reply);
    pendingExecs_.push_back(std::move(p));
}

void McpBridge::afterPresent() {
    CapturedImage shot;
    if (windowCaptures_.empty() || !e_.renderer->takeWindowCapture(shot)) return;
    for (auto& [args, reply] : windowCaptures_) reply(captureResult(e_, shot, args, true));
    windowCaptures_.clear();
}

void McpBridge::afterFrame() {
    std::erase_if(pendingExecs_, [this](PendingExec& p) { return answer(p); });
}

bool McpBridge::answer(PendingExec& p) {
    ++p.waited;
    std::string held;
    const bool waitedEnough = p.waited >= p.frames;
    const bool holds = p.until.is_null() || evaluateWatchCondition(p.until, held);
    const bool gaveUp = !p.until.is_null() && p.waited >= p.frames + p.maxFrames;
    if (!(waitedEnough && holds) && !gaveUp) return false;

    std::string out = p.out.empty() ? std::string("(ok)\n") : p.out;
    out += std::format("--- after {} frame(s){}\n", p.waited, held.empty() ? "" : ": " + held);
    if (gaveUp && !holds) {
        p.reply(mcp::Protocol::textResult(out + "until did not hold: gave up (max_frames)", true));
        return true;
    }
    if (!p.then.empty()) {
        log::info("] {}", p.then);
        const std::string more = console().exec(p.then);
        out += more.empty() ? "(ok)\n" : more;
    }
    p.reply(mcp::Protocol::textResult(out));
    return true;
}

} // namespace dangine
