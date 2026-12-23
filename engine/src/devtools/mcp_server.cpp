#include "devtools/mcp_server.h"

#include <dangine/log.h>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <httplib.h>

#include <chrono>

namespace dangine::mcp {

namespace {
constexpr auto kToolTimeout = std::chrono::seconds(10);

// DNS-rebinding protection recommended by the MCP spec: only local origins.
bool originAllowed(const httplib::Request& req) {
    if (!req.has_header("Origin")) {
        return true;
    }
    const std::string origin = req.get_header_value("Origin");
    return origin.starts_with("http://127.0.0.1") || origin.starts_with("http://localhost") ||
           origin.starts_with("https://127.0.0.1") || origin.starts_with("https://localhost");
}
} // namespace

Server::Server() = default;

Server::~Server() { stop(); }

bool Server::start(int port, std::vector<ToolDef> tools) {
    protocol_ = std::make_unique<Protocol>(
        std::move(tools), [this](const std::string& name, const json& args) { return enqueue(name, args); },
        "dangine", "0.1.0");

    http_ = std::make_unique<httplib::Server>();
    http_->Post("/mcp", [this](const httplib::Request& req, httplib::Response& res) {
        if (!originAllowed(req)) {
            res.status = 403;
            return;
        }
        json message;
        try {
            message = json::parse(req.body);
        } catch (const json::parse_error& e) {
            res.set_content(json{{"jsonrpc", "2.0"},
                                 {"id", nullptr},
                                 {"error", {{"code", kParseError}, {"message", e.what()}}}}
                                .dump(),
                            "application/json");
            res.status = 400;
            return;
        }
        std::optional<json> reply = protocol_->handle(message);
        if (!reply) {
            res.status = 202; // notification accepted
            return;
        }
        res.set_content(reply->dump(), "application/json");
    });
    // No server-initiated stream: GET/DELETE are not supported.
    http_->Get("/mcp", [](const httplib::Request&, httplib::Response& res) { res.status = 405; });
    http_->Delete("/mcp", [](const httplib::Request&, httplib::Response& res) { res.status = 405; });

    if (!http_->bind_to_port("127.0.0.1", port)) {
        log::error("MCP: could not bind 127.0.0.1:{} (already in use?)", port);
        http_.reset();
        return false;
    }
    running_ = true;
    thread_ = std::thread([this] { http_->listen_after_bind(); });
    log::info("MCP server listening on http://127.0.0.1:{}/mcp", port);
    return true;
}

void Server::stop() {
    if (!running_) {
        return;
    }
    http_->stop();
    if (thread_.joinable()) {
        thread_.join();
    }
    running_ = false;
    // Fail anything still queued so no HTTP handler waits forever.
    std::lock_guard lock(mutex_);
    for (auto& job : jobs_) {
        job->result.set_value(Protocol::textResult("engine shutting down", true));
    }
    jobs_.clear();
}

json Server::enqueue(const std::string& name, const json& arguments) {
    auto job = std::make_shared<Job>();
    job->name = name;
    job->arguments = arguments;
    std::future<json> future = job->result.get_future();
    {
        std::lock_guard lock(mutex_);
        jobs_.push_back(job);
    }
    if (future.wait_for(kToolTimeout) != std::future_status::ready) {
        return Protocol::textResult("timed out waiting for the engine main thread", true);
    }
    return future.get();
}

void Server::pump(const ToolInvoker& executor) {
    std::deque<std::shared_ptr<Job>> batch;
    {
        std::lock_guard lock(mutex_);
        batch.swap(jobs_);
    }
    for (auto& job : batch) {
        try {
            job->result.set_value(executor(job->name, job->arguments));
        } catch (const std::exception& e) {
            job->result.set_value(Protocol::textResult(std::string("tool failed: ") + e.what(), true));
        }
    }
}

} // namespace dangine::mcp
