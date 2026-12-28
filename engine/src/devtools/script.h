#pragma once
// Runs test scenarios in the live engine across frames: input injection, fixed-step
// updates, waits, assertions and recordings. Driven by MCP run_script or --script.
#include "core/engine_state.h"
#include "devtools/mcp_protocol.h"

#include <functional>
#include <string>

namespace dangine {

// {"watch": name, "eq"|"ne"|"near"|"lt"|"le"|"gt"|"ge": value, "tol": t} on a watch (or cvar): true
// when it holds; `description` says what was read ("pl_y = 1.2000 gt 1").
bool evaluateWatchCondition(const nlohmann::json& cond, std::string& description);

class ScriptRunner {
public:
    using Reply = std::function<void(const mcp::json& result)>;

    // `script` is {"name": ..., "steps": [...]} or {"file": path}. Calls `reply` once when done.
    bool start(EngineState& e, const mcp::json& script, Reply reply, std::string& error);
    bool running() const { return running_; }

    void update(EngineState& e);      // once per frame, before the game update decision
    void afterUpdate(EngineState& e); // after each game update
    void abort(const std::string& reason);

    static bool loadFile(const std::string& path, mcp::json& out, std::string& error);

private:
    enum class Wait { None, Step, Until };

    bool runStep(EngineState& e, const mcp::json& step); // false = waiting for frames
    void finish(EngineState& e);
    void fail(const std::string& message);
    void beginRecording(const mcp::json& step);

    bool running_ = false;
    std::string name_;
    mcp::json steps_;
    std::size_t index_ = 0;
    Reply reply_;
    bool wasPaused_ = false;

    Wait wait_ = Wait::None;
    mcp::json untilCondition_;
    int untilMax_ = 0;
    int untilCount_ = 0;

    std::vector<std::string> recordNames_;
    int recordEvery_ = 1;
    int recordCounter_ = 0;
    mcp::json recording_;

    int updates_ = 0;
    std::uint64_t logMark_ = 0; // expect_log looks at the lines after it (the start, or the last log_mark)
    mcp::json log_;
    mcp::json failures_;
    mcp::json recordings_;
};

} // namespace dangine
