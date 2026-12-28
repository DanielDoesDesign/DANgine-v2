#include "devtools/script.h"

#include "core/input_impl.h"
#include "devtools/tools.h"
#include "devtools/watch.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/log.h>

#include <cmath>
#include <format>
#include <limits>
#include <fstream>
#include <sstream>

namespace dangine {

using mcp::json;

namespace {

constexpr std::size_t kMaxTextInLog = 20000; // room for a map_view or an entity list

std::string clip(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back();
    if (s.size() > kMaxTextInLog) s = s.substr(0, kMaxTextInLog) + "...";
    return s;
}

std::optional<double> readValue(const std::string& name) {
    if (auto v = watches::read(name)) return v;
    if (const CVar* c = cvars().find(name)) return static_cast<double>(c->asFloat());
    return std::nullopt;
}

// Evaluates {"<key>": name, "eq"|"ne"|"near"|"lt"|"le"|"gt"|"ge": value, "tol": t}.
// Returns ok + a human readable description.
bool evaluate(const json& cond, const char* key, std::string& description) {
    const std::string name = cond.value(key, "");
    const auto actual = readValue(name);
    if (!actual) {
        description = std::format("{}: unknown watch/cvar", name);
        return false;
    }
    const double a = *actual;
    struct Op {
        const char* name;
        bool (*test)(double, double, double);
    };
    static constexpr Op kOps[] = {
        {"eq", [](double x, double y, double) { return std::abs(x - y) <= 1e-6; }},
        {"ne", [](double x, double y, double) { return std::abs(x - y) > 1e-6; }},
        {"near", [](double x, double y, double tol) { return std::abs(x - y) <= tol; }},
        {"lt", [](double x, double y, double) { return x < y; }},
        {"le", [](double x, double y, double) { return x <= y; }},
        {"gt", [](double x, double y, double) { return x > y; }},
        {"ge", [](double x, double y, double) { return x >= y; }},
    };
    for (const Op& op : kOps) {
        if (!cond.contains(op.name)) continue;
        const double expected = cond[op.name].get<double>();
        const double tol = cond.value("tol", 1e-3);
        const bool ok = op.test(a, expected, tol);
        description = std::string(op.name) == "near"
                          ? std::format("{} = {:.4f} near {} (tol {})", name, a, expected, tol)
                          : std::format("{} = {:.4f} {} {}", name, a, op.name, expected);
        return ok;
    }
    description = std::format("{}: no comparison (use eq/near/lt/le/gt/ge)", name);
    return false;
}

} // namespace

bool evaluateWatchCondition(const json& cond, std::string& description) { return evaluate(cond, "watch", description); }

bool ScriptRunner::loadFile(const std::string& path, json& out, std::string& error) {
    std::ifstream file(path);
    if (!file) {
        error = "cannot open script file: " + path;
        return false;
    }
    std::stringstream text;
    text << file.rdbuf();
    out = json::parse(text.str(), nullptr, false);
    if (out.is_discarded()) {
        error = "invalid JSON in " + path;
        return false;
    }
    return true;
}

bool ScriptRunner::start(EngineState& e, const json& scriptIn, Reply reply, std::string& error) {
    if (running_) {
        error = "a script is already running";
        return false;
    }
    json script = scriptIn;
    if (script.contains("file")) {
        json loaded;
        if (!loadFile(script["file"].get<std::string>(), loaded, error)) return false;
        if (!loaded.contains("name")) loaded["name"] = script["file"];
        script = std::move(loaded);
    }
    if (!script.contains("steps") || !script["steps"].is_array()) {
        error = "script needs a \"steps\" array";
        return false;
    }
    running_ = true;
    name_ = script.value("name", "inline");
    steps_ = script["steps"];
    index_ = 0;
    reply_ = std::move(reply);
    wasPaused_ = e.paused;
    e.paused = true; // scripts advance the game only through fixed steps
    e.stepFrames = 0;
    wait_ = Wait::None;
    recordNames_.clear();
    updates_ = 0;
    log_ = json::array();
    failures_ = json::array();
    recordings_ = json::array();
    log::info("SCRIPT '{}' started ({} steps)", name_, steps_.size());
    logMark_ = log::lastSeq();
    return true;
}

void ScriptRunner::fail(const std::string& message) {
    failures_.push_back(std::format("step {}: {}", index_ + 1, message));
    log_.push_back("FAIL " + message);
}

void ScriptRunner::beginRecording(const json& step) {
    recordNames_.clear();
    if (!step.contains("record")) return;
    for (const auto& n : step["record"]) recordNames_.push_back(n.get<std::string>());
    recordEvery_ = std::max(1, step.value("every", 1));
    recordCounter_ = 0;
    recording_ = {{"step", index_ + 1}, {"every", recordEvery_}, {"series", json::object()}};
    for (const auto& n : recordNames_) recording_["series"][n] = json::array();
}

bool ScriptRunner::runStep(EngineState& e, const json& step) {
    if (step.contains("exec")) {
        const std::string cmd = step["exec"].get<std::string>();
        log_.push_back("exec " + cmd + " -> " + clip(console().exec(cmd)));
    } else if (step.contains("tool")) {
        const std::string tool = step["tool"].get<std::string>();
        json result = runEngineTool(e, tool, step.value("args", json::object()));
        std::string text;
        for (const auto& c : result["content"]) {
            if (c.value("type", "") == "text") text += c.value("text", "");
        }
        if (result.value("isError", false)) {
            fail(tool + ": " + clip(text));
        } else {
            log_.push_back(tool + " -> " + clip(text));
        }
    } else if (step.contains("hold")) {
        std::vector<std::string> keys = step["hold"].get<std::vector<std::string>>();
        glm::vec2 mouse(0.0f);
        if (step.contains("mouse")) mouse = {step["mouse"][0].get<float>(), step["mouse"][1].get<float>()};
        const int frames = std::max(1, step.value("frames", 1));
        auto unknown = inputImpl().inject(keys, frames, mouse);
        if (!unknown.empty()) fail("unknown key " + unknown.front());
    } else if (step.contains("step")) {
        const int frames = std::max(1, step["step"].get<int>());
        beginRecording(step);
        e.stepFrames = frames;
        wait_ = Wait::Step;
        return false;
    } else if (step.contains("until")) {
        beginRecording(step);
        untilCondition_ = step["until"];
        untilMax_ = std::max(1, step.value("max", 600));
        untilCount_ = 0;
        wait_ = Wait::Until;
        return false;
    } else if (step.contains("expect")) {
        std::string description;
        if (evaluate(step, "expect", description)) {
            log_.push_back("ok   " + description);
        } else {
            fail(description);
        }
    } else if (step.contains("log_mark")) {
        logMark_ = log::lastSeq();
        log_.push_back("log mark");
    } else if (step.contains("expect_log")) {
        // {"expect_log": {"level": "warning", "category": "level", "filter": "text", "entity": 24,
        //  "none": true | "min": 1, "max": n}}: the lines since the start (or the last log_mark) that match.
        const json& c = step["expect_log"];
        log::Level min = log::Level::Debug;
        if (c.contains("level") && !log::parseLevel(c.value("level", ""), min)) {
            fail("expect_log: level is debug, info, warning or error");
            return true;
        }
        const std::string category = c.value("category", ""), filter = c.value("filter", "");
        const std::uint64_t entity = c.value("entity", std::uint64_t{0});
        int count = 0;
        std::string first;
        for (const log::Entry& e : log::entries(logMark_)) {
            if (e.level < min || (!category.empty() && e.category != category) || (entity && e.entity != entity) || e.category == "log_break") continue;
            const std::string line = log::format(e);
            if (!filter.empty() && line.find(filter) == std::string::npos) continue;
            count += e.repeats;
            if (first.empty()) first = line;
        }
        const int lo = c.value("none", false) ? 0 : c.value("min", 1);
        const int hi = c.value("none", false) ? 0 : c.value("max", std::numeric_limits<int>::max());
        const std::string what = std::format("expect_log {}: {} matching line(s){}", c.dump(), count, first.empty() ? "" : ", first: " + clip(first));
        if (count >= lo && count <= hi) log_.push_back("ok   " + what);
        else fail(what);
    } else if (step.contains("capture")) {
        json result = runEngineTool(e, "capture_frame", {{"scale", 2}, {"save", true}});
        const std::string text = result["content"].back().value("text", "");
        log_.push_back("capture " + step["capture"].get<std::string>() + ": " + clip(text));
    } else if (step.contains("note")) { // last: other steps may carry a "note" too
        log_.push_back("# " + step["note"].get<std::string>());
    } else {
        fail("unknown step " + step.dump());
    }
    return true;
}

void ScriptRunner::update(EngineState& e) {
    if (!running_) return;
    e.control.lastActivity = e.realTime; // a running script keeps control alive

    while (running_) {
        if (wait_ == Wait::Step) {
            if (e.stepFrames > 0) return;
            wait_ = Wait::None;
            if (!recordNames_.empty()) recordings_.push_back(recording_);
            recordNames_.clear();
            ++index_;
            continue;
        }
        if (wait_ == Wait::Until) {
            if (e.stepFrames > 0) return;
            std::string description;
            if (evaluate(untilCondition_, "watch", description)) {
                log_.push_back(std::format("until {} after {} update(s)", description, untilCount_));
            } else if (untilCount_ >= untilMax_) {
                fail(std::format("until timed out after {} update(s): {}", untilCount_, description));
            } else {
                ++untilCount_;
                e.stepFrames = 1;
                return;
            }
            wait_ = Wait::None;
            if (!recordNames_.empty()) recordings_.push_back(recording_);
            recordNames_.clear();
            ++index_;
            continue;
        }
        if (index_ >= steps_.size()) {
            finish(e);
            return;
        }
        if (runStep(e, steps_[index_])) {
            ++index_;
        }
        // else: waiting; loop re-checks (Step: stepFrames > 0 returns; Until: evaluates now)
    }
}

void ScriptRunner::afterUpdate(EngineState&) {
    if (!running_) return;
    ++updates_;
    if (recordNames_.empty()) return;
    if (recordCounter_++ % recordEvery_ != 0) return;
    for (const auto& n : recordNames_) {
        auto v = readValue(n);
        recording_["series"][n].push_back(v ? json(std::round(*v * 10000.0) / 10000.0) : json(nullptr));
    }
}

void ScriptRunner::finish(EngineState& e) {
    running_ = false;
    e.paused = wasPaused_;
    e.stepFrames = 0;
    const bool passed = failures_.empty();
    json result = {{"name", name_},   {"passed", passed},  {"updates", updates_},
                   {"failures", failures_}, {"log", log_}, {"recordings", recordings_}};
    log::info("SCRIPT '{}' {} ({} updates, {} failure(s))", name_, passed ? "PASSED" : "FAILED", updates_,
              failures_.size());
    for (const auto& f : failures_) log::warn("SCRIPT   {}", f.get<std::string>());
    Reply reply = std::move(reply_);
    reply_ = nullptr;
    if (reply) reply(result);
}

void ScriptRunner::abort(const std::string& reason) {
    if (!running_) return;
    running_ = false;
    Reply reply = std::move(reply_);
    reply_ = nullptr;
    if (reply) reply({{"name", name_}, {"passed", false}, {"failures", {"aborted: " + reason}}, {"log", log_}});
}

} // namespace dangine
